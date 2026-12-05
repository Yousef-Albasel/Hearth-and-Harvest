#include <cstdlib> // TEMP
#include <cstdio> // TEMP
#include <vector> // TEMP
#include "Vendor/Window.h"
#include "Renderer.h"
#include "scene/Scene.h"
#include "editor/EditorLayer.h"
#include "player/PlayerInput.h"
#include "ui/GameHUD.h"
#include "Vendor/imgui/imgui_impl_glfw.h"
#include "Vendor/imgui/imgui_impl_opengl3.h"
#include <algorithm>

int main() {
    Window window(1440, 900, "Hearth and Harvest", std::getenv("HH_HIDDEN") == nullptr); // TEMP
    if (!window.GetWindow()) return 1;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ImGui::GetIO().IniFilename = "hearth-editor.ini";
    EditorLayer::ApplyTheme();
    ImGui_ImplGlfw_InitForOpenGL(window.GetWindow(), true);
    ImGui_ImplOpenGL3_Init("#version 330");
    {
        Scene scene; scene.Init();
        Renderer renderer; renderer.Init();
        EditorLayer editor;
        Camera gameCamera({0, 2.3f, 6}, {0, 0, -1}, {0, 1, 0});
        PlayerInput playerInput;
        float previous = static_cast<float>(glfwGetTime());
        while (!window.shouldClose()) {
            glfwPollEvents();
            const float now = static_cast<float>(glfwGetTime());
            const float dt = std::clamp(now - previous, 0.0f, .1f); previous = now;
            int width, height; glfwGetFramebufferSize(window.GetWindow(), &width, &height);
            if (width == 0 || height == 0) { glfwWaitEventsTimeout(.05); continue; }
            ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();
            editor.Draw(scene, renderer);
            editor.ProcessInput(window.GetWindow(), dt);
            auto& state = editor.State();
            playerInput.Update(window.GetWindow(), scene, gameCamera, dt,
                !state.enabled && glfwGetWindowAttrib(window.GetWindow(), GLFW_FOCUSED));
            if (!state.enabled || state.running || state.step) scene.Update(state.step ? 1.f / 60 : dt, !state.enabled);
            else scene.UpdatePreview(dt);
            state.step = false;
            if (!state.enabled) gameCamera.setCameraPos(scene.player.GetEyePosition());
            renderer.Render(scene, state.enabled ? state.camera : gameCamera, width, height, state.enabled);
            if (state.enabled) { glViewport(0, 0, width, height); glClearColor(.04f,.05f,.06f,1); glClear(GL_COLOR_BUFFER_BIT); }
            else DrawGameHUD(scene);
            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            { // TEMP capture + fps log
                static int frames = 0; static float fpsStart = now; ++frames;
                if (now - fpsStart > 5) { std::printf("[FPS] %.1f@", frames / (now - fpsStart)); std::fflush(stdout); frames = 0; fpsStart = now; }
                const char* shot = std::getenv("HH_SHOT");
                if (shot && now > std::atof(std::getenv("HH_SHOT_AT"))) {
                    std::vector<unsigned char> px(size_t(width) * height * 3);
                    glPixelStorei(GL_PACK_ALIGNMENT, 1);
                    glReadPixels(0, 0, width, height, GL_BGR, GL_UNSIGNED_BYTE, px.data());
                    const int row = (width * 3 + 3) & ~3; const unsigned size = 54 + row * height;
                    unsigned char h[54] = {'B','M'}; auto put = [&](int o, unsigned v) { for (int i = 0; i < 4; ++i) h[o + i] = (v >> (8 * i)) & 255; };
                    put(2, size); put(10, 54); put(14, 40); put(18, width); put(22, height); h[26] = 1; h[28] = 24;
                    FILE* f = std::fopen(shot, "wb"); std::fwrite(h, 1, 54, f);
                    const unsigned char pad[3] = {0, 0, 0};
                    for (int y = 0; y < height; ++y) { std::fwrite(&px[size_t(y) * width * 3], 1, width * 3, f); std::fwrite(pad, 1, row - width * 3, f); }
                    std::fclose(f); std::printf("[SHOT]@"); std::fflush(stdout); break;
                }
            }
            glfwSwapBuffers(window.GetWindow());
        }
    } // Release scene and viewport resources before destroying the GL context.
    ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext();
    return 0;
}
