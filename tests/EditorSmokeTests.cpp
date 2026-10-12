#include "Vendor/Window.h"
#include "editor/EditorLayer.h"
#include "ui/GameHUD.h"
#include "Vendor/imgui/imgui_internal.h"
#include "Vendor/imgui/imgui_impl_glfw.h"
#include "Vendor/imgui/imgui_impl_opengl3.h"
#include <iostream>
#include <fstream>
#include <cstdint>
#include <stdexcept>

static void Check(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
static void Capture(GLFWwindow* window, const char* path) {
    int width, height; glfwGetFramebufferSize(window, &width, &height);
    const int stride = (width * 3 + 3) & ~3;
    std::vector<unsigned char> pixels(stride*height);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0,0,width,height,GL_BGR,GL_UNSIGNED_BYTE,pixels.data());
    std::ofstream out(path,std::ios::binary);
    auto u16=[&](uint16_t n){out.write((char*)&n,2);};
    auto u32=[&](uint32_t n){out.write((char*)&n,4);};
    u16(0x4d42);u32(54+pixels.size());u32(0);u32(54);u32(40);u32(width);u32(height);u16(1);u16(24);
    u32(0);u32(pixels.size());u32(0);u32(0);u32(0);u32(0);out.write((char*)pixels.data(),pixels.size());
}
int main(int argc, char** argv) {
    Window window(1440,900,"Editor validation",false);
    if (!window.GetWindow()) return 77;
    while (glGetError() != GL_NO_ERROR) {}
    IMGUI_CHECKVERSION(); ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    EditorLayer::ApplyTheme();
    ImGui_ImplGlfw_InitForOpenGL(window.GetWindow(), true);
    ImGui_ImplOpenGL3_Init("#version 330");
    int result = 0;
    try {
        Scene scene; scene.Init(); Renderer renderer; renderer.Init(); EditorLayer editor;
        auto frame = [&](const std::function<void()>& input = {}) {
            glfwPollEvents(); ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame();
            ImGui::GetIO().DeltaTime=1.f/60;
            if (input) input();
            ImGui::NewFrame(); editor.Draw(scene, renderer);
            auto& s=editor.State();
            int width, height; glfwGetFramebufferSize(window.GetWindow(), &width, &height);
            if (s.running || s.step || !s.enabled) scene.Update(1.f/60, !s.enabled);
            else scene.UpdatePreview(1.f/60);
            s.step=false;
            renderer.Render(scene,s.camera,width,height,s.enabled);
            if(s.enabled){glViewport(0,0,width,height);glClearColor(.04f,.05f,.06f,1);glClear(GL_COLOR_BUFFER_BIT);}
            else DrawGameHUD(scene);
            ImGui::Render(); ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); glFinish();
            Check(glGetError()==GL_NO_ERROR,"Editor frame raised GL error");
        };
        frame(); frame(); frame();
        for(const char* title:{"Hierarchy","Inspector","Scene View","Assets","Animation","Console"}) {
            const auto* panel=ImGui::FindWindowByName(title);
            Check(panel && panel->DockId,"Default panel not docked");
        }
        Check(editor.State().viewportVisible && renderer.Viewport().Width()>100 && renderer.Viewport().Height()>100,
            "Scene viewport missing or collapsed");
        // Exercise each tab's contents, including panels hidden by the initial docking layout.
        for (const char* title : {"Assets", "Animation", "Console"}) {
            ImGui::SetWindowFocus(title); frame(); frame();
            Check(!ImGui::FindWindowByName(title)->Hidden, "Bottom panel cannot be activated");
        }
        ImGui::SetWindowFocus("Scene View");
        editor.State().tool = TransformTool::Select;
        editor.State().selection = SceneObject::None;
        frame();
        auto project = [&](glm::vec3 position) {
            auto& s = editor.State();
            auto clip = renderer.Projection(renderer.Viewport().Width(), renderer.Viewport().Height()) *
                s.camera.getViewMatrix() * glm::vec4(position, 1);
            auto ndc = glm::vec3(clip) / clip.w;
            return ImVec2(s.viewportOrigin.x + (ndc.x + 1) * .5f * s.viewportSize.x,
                s.viewportOrigin.y + (1 - ndc.y) * .5f * s.viewportSize.y);
        };
        auto mouse = project(scene.npc.GetPosition());
        auto moveMouse = [&]() { ImGui::GetIO().AddMousePosEvent(mouse.x, mouse.y); };
        frame(moveMouse);
        frame([&]() { moveMouse(); ImGui::GetIO().AddMouseButtonEvent(0, true); });
        Check(editor.State().selection == SceneObject::NPC, "Viewport click did not select NPC");
        frame([&]() { moveMouse(); ImGui::GetIO().AddMouseButtonEvent(0, false); });
        // Drag the translate gizmo's center handle through the real ImGui input path.
        editor.State().tool = TransformTool::Move; frame(moveMouse);
        const auto beforeDrag = scene.npc.GetPosition();
        frame([&]() { moveMouse(); ImGui::GetIO().AddMouseButtonEvent(0, true); });
        mouse.x += 35; mouse.y -= 20; frame(moveMouse);
        frame([&]() { moveMouse(); ImGui::GetIO().AddMouseButtonEvent(0, false); });
        Check(glm::length(scene.npc.GetPosition() - beforeDrag) > .01f, "Translate gizmo did not move NPC");
        scene.npc.SetTransform(beforeDrag, 0, 1);
        const float pausedTime=scene.time; auto position=scene.npc.GetPosition();
        frame();Check(scene.time==pausedTime && glm::length(scene.npc.GetPosition()-position)<.0001f,"Paused editor advances simulation");
        ImGui::SetWindowFocus("Animation"); frame();
        scene.PreviewAnimation("Walking"); frame();
        Check(scene.npc.GetPreviewTime()>0 && scene.time==pausedTime,"Preview cannot play independently of simulation");
        scene.npc.SetPreviewPaused(true); const auto previewTime=scene.npc.GetPreviewTime(); frame();
        Check(scene.npc.GetPreviewTime()==previewTime,"Paused animation advances");
        editor.State().step=true; frame(); Check(scene.time>pausedTime,"Single step did not advance simulation");
        const auto afterStep=scene.time; frame(); Check(scene.time==afterStep,"Single step kept running");
        for(auto selected:{SceneObject::World,SceneObject::Sky,SceneObject::Terrain,SceneObject::Farm,SceneObject::Player,SceneObject::NPC}) {
            editor.State().selection=selected;frame();
        }
        scene.npc.SetTransform({1,2,3},.5f,2);
        Check(std::abs(scene.npc.GetAABB().getSize().y-5)<.001f,"NPC scale does not update collision bounds");
        scene.npc.SetTransform({0,1.25f,0},0,1);
        // F1 goes to gameplay and returns without losing the editor camera.
        auto camera=editor.State().camera.getCameraPos();
        ImGui::GetIO().AddKeyEvent(ImGuiKey_F1,true);frame();
        Check(!editor.State().enabled,"F1 did not enter gameplay");
        ImGui::GetIO().AddKeyEvent(ImGuiKey_F1,false);frame();
        ImGui::GetIO().AddKeyEvent(ImGuiKey_F1,true);frame();
        Check(editor.State().enabled && glm::length(editor.State().camera.getCameraPos()-camera)<.001f,"F1 lost editor camera");
        ImGui::GetIO().AddKeyEvent(ImGuiKey_F1,false);frame();
        // Resizing reallocates the target and preserves a complete framebuffer.
        renderer.Viewport().Resize(800,420); renderer.Viewport().Bind();
        Check(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Resized viewport incomplete");
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        glfwSetWindowSize(window.GetWindow(), 1280, 720); frame(); frame();
        Check(renderer.Viewport().Width() < 800 && renderer.Viewport().Height() < 500,
            "Scene target did not follow resized workspace");
        glfwSetWindowSize(window.GetWindow(), 1440, 900); frame(); frame();
        editor.State().resetLayout=true;frame();frame();
        scene.npc.StopPreview(); ImGui::SetWindowFocus("Assets"); frame(); frame();
        if(argc>1) Capture(window.GetWindow(), argv[1]);
        std::cout<<"PASS: docking, inspectors, viewport picking, gizmo drag, resize, pause/step, preview and F1\n";
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';result=1;}
    ImGui_ImplOpenGL3_Shutdown();ImGui_ImplGlfw_Shutdown();ImGui::DestroyContext();
    return result;
}
