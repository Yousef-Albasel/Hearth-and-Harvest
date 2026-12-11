#include "Vendor/Window.h"
#include "Renderer.h"
#include "scene/Scene.h"
#include "editor/EditorLayer.h"
#include "player/PlayerInput.h"
#include "ui/GameHUD.h"
#include "Vendor/imgui/imgui_impl_glfw.h"
#include "Vendor/imgui/imgui_impl_opengl3.h"
#include <algorithm>
#include <filesystem>
#include <string>

int main() {
    Window window(1440, 900, "Hearth and Harvest");
    if (!window.GetWindow()) return 1;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ImGui::GetIO().IniFilename = "hearth-editor.ini";
    EditorLayer::ApplyTheme();
    ui::InstallInput(window.GetWindow()); // the play HUD's keys; ImGui chains to these callbacks
    ImGui_ImplGlfw_InitForOpenGL(window.GetWindow(), true);
    ImGui_ImplOpenGL3_Init("#version 330");
    {
        // Loading the village takes a while (about a minute in Debug): keep answering the window meanwhile
        // so Windows doesn't mark it "Not Responding". Only while loading, never in the middle of a frame.
        vendor::Model::onLoadStep = [] { glfwPollEvents(); };
        Scene scene; scene.Init();
        Renderer renderer; renderer.Init();
        EditorLayer editor;
        Camera gameCamera({0, 2.3f, 6}, {0, 0, -1}, {0, 1, 0});
        PlayerInput playerInput;
        GameHUD hud; hud.Init(window.GetWindow());
        // Start from the editor's world file when there is one (Scene > Save World writes it).
        if (std::error_code ec; std::filesystem::exists(Scene::worldPath, ec)) {
            if (auto result = scene.LoadWorld(Scene::worldPath); !result)
                { scene.interactionMessage = "Could not load " + Scene::worldPath.string() + ": " + result.error; scene.messageTimer = 8; }
        }
        // Continue the saved game, if there is one (Esc > Save game writes it).
        if (std::string note; scene.LoadGame(note)) { scene.interactionMessage = note; scene.messageTimer = 5; }
        vendor::Model::onLoadStep = nullptr;
        float previous = static_cast<float>(glfwGetTime());
        while (!window.shouldClose()) {
            glfwPollEvents();
            const float now = static_cast<float>(glfwGetTime());
            const float dt = std::clamp(now - previous, 0.0f, .1f); previous = now;
            int width, height; glfwGetFramebufferSize(window.GetWindow(), &width, &height);
            if (width == 0 || height == 0) { glfwWaitEventsTimeout(.05); continue; }
            ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();
            editor.Draw(scene, renderer);
            auto& state = editor.State();
            const bool paused = !state.enabled && hud.MenuOpen(); // Esc menu: the world waits
            state.gamePaused = paused || (!state.enabled && hud.PromptDebugOpen()); // frees the mouse
            editor.ProcessInput(window.GetWindow(), dt);
            playerInput.Update(window.GetWindow(), scene, gameCamera, dt,
                !state.enabled && !paused && glfwGetWindowAttrib(window.GetWindow(), GLFW_FOCUSED));
            if (paused) {}
            else if (!state.enabled || state.running || state.step) scene.Update(state.step ? 1.f / 60 : dt, !state.enabled);
            else scene.UpdatePreview(dt);
            state.step = false;
            if (!state.enabled) gameCamera.setCameraPos(scene.player.GetEyePosition());
            renderer.Render(scene, state.enabled ? state.camera : gameCamera, width, height, state.enabled);
            if (state.enabled) { glViewport(0, 0, width, height); glClearColor(.04f,.05f,.06f,1); glClear(GL_COLOR_BUFFER_BIT); }
            hud.Draw(scene, renderer.Projection(width, height) * gameCamera.getViewMatrix(), width, height, !state.enabled);
            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            glfwSwapBuffers(window.GetWindow());
        }
    } // Release scene and viewport resources before destroying the GL context.
    ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext();
    return 0;
}
