#include "EditorLayer.h"
#include "Panels.h"
#include "Vendor/imgui/imgui_internal.h"
#include "Vendor/ImGuizmo/ImGuizmo.h"
#include <algorithm>

EditorLayer::EditorLayer() {
    state.camera.LookAt({0, 1.25f, 0});
    RegisterSceneInspectors(objects);
    AddPanel(MakeHierarchyPanel()); AddPanel(MakeInspectorPanel()); AddPanel(MakeViewportPanel());
    AddPanel(MakeAssetsPanel()); AddPanel(MakeAnimationPanel()); AddPanel(MakeConsolePanel());
}
void EditorLayer::ApplyTheme() {
    ImGui::StyleColorsDark();
    auto& style = ImGui::GetStyle();
    style.WindowPadding = {12, 10}; style.FramePadding = {7, 5}; style.ItemSpacing = {8, 7};
    style.WindowRounding = 3; style.FrameRounding = 3; style.TabRounding = 3;
    style.Colors[ImGuiCol_WindowBg] = {.055f,.065f,.073f,1};
    style.Colors[ImGuiCol_TitleBgActive] = {.1f,.13f,.15f,1};
    style.Colors[ImGuiCol_Header] = {.16f,.26f,.28f,1};
    style.Colors[ImGuiCol_HeaderHovered] = {.23f,.36f,.36f,1};
    style.Colors[ImGuiCol_Button] = {.16f,.23f,.24f,1};
    style.Colors[ImGuiCol_ButtonHovered] = {.26f,.37f,.36f,1};
    style.Colors[ImGuiCol_CheckMark] = {.66f,.82f,.53f,1};
    style.Colors[ImGuiCol_TabActive] = {.16f,.26f,.28f,1};
    style.Colors[ImGuiCol_DockingPreview] = {.5f,.7f,.5f,.7f};
}
void EditorLayer::DrawMenu(Scene& scene) {
    if (!ImGui::BeginMainMenuBar()) return;
    ImGui::TextColored({.77f,.87f,.66f,1}, "Hearth & Harvest"); ImGui::Dummy({20,0});
    if (ImGui::BeginMenu("Scene")) {
        ImGui::SetNextItemWidth(300);
        ImGui::InputText("World file",worldPath,sizeof(worldPath));
        if(ImGui::MenuItem("Save World")) {
            auto result=scene.SaveWorld(worldPath);
            persistenceStatus=result ? std::string("Saved world: ")+worldPath : result.error;
        }
        if(ImGui::MenuItem("Load World")) {
            auto result=scene.LoadWorld(worldPath);
            persistenceStatus=result ? "World loaded. Simulation paused; NPC is idle." : result.error;
            if(result) {
                state.running=false; state.step=false; state.captureMouse=false; state.tileBrush=TileBrush::Off;
                state.placingLabel=false; state.movingLabel.clear(); state.selectedLabel.clear();
            }
        }
        if(!persistenceStatus.empty()) {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+350);
            ImGui::TextUnformatted(persistenceStatus.c_str()); ImGui::PopTextWrapPos();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Focus selection", "F")) state.focusSelection = true;
        if (ImGui::MenuItem("Stop NPC actions")) scene.StopNPCs();
        ImGui::Separator(); ImGui::TextDisabled("Save World preserves scene edits and crop progress");
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Tools")) {
        if (ImGui::MenuItem("Reload character animations")) scene.ReloadAnimations();
        if (ImGui::MenuItem("Camera settings")) state.selection = SceneObject::World;
        ImGui::MenuItem("Snap transforms", nullptr, &state.snap);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        for (auto& panel : panels) ImGui::MenuItem(panel->Title(), nullptr, &panel->visible);
        ImGui::Separator();
        if (ImGui::MenuItem("Reset workspace")) { state.resetLayout = true; for (auto& p : panels) p->visible = true; }
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Play", "F1")) { state.enabled = false; state.captureMouse = false; }
    ImGui::Dummy({15,0});
    if (ImGui::Button(state.running ? "Pause simulation" : "Resume simulation")) state.running = !state.running;
    ImGui::SameLine();
    ImGui::BeginDisabled(state.running);
    if (ImGui::Button("Step")) state.step = true;
    ImGui::EndDisabled();
    ImGui::EndMainMenuBar();
}
void EditorLayer::BuildLayout(ImGuiID dockspace, ImVec2 size) {
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, size);
    auto center = dockspace;
    auto bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, .29f, nullptr, &center);
    auto left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, .18f, nullptr, &center);
    auto right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, .29f, nullptr, &center);
    ImGui::DockBuilderDockWindow("Hierarchy", left);
    ImGui::DockBuilderDockWindow("Inspector", right);
    ImGui::DockBuilderDockWindow("Scene View", center);
    for (auto* name : {"Assets", "Animation", "Console"}) ImGui::DockBuilderDockWindow(name, bottom);
    ImGui::DockBuilderFinish(dockspace);
}
void EditorLayer::Focus(Scene& scene) {
    glm::vec3 target(0,1,0); float distance = 20;
    if(state.selection==SceneObject::Map) {
        if(const auto* label=scene.FindLabel(state.selectedLabel)) { target=label->center; distance=12; }
    }
    if (state.selection == SceneObject::NPC) { target = scene.ActiveNPC().GetPosition(); distance = 6 * scene.ActiveNPC().GetScale(); }
    if (state.selection == SceneObject::Player) { target = scene.player.GetEyePosition(); distance = 6; }
    if (state.selection == SceneObject::Props) {
        if (const auto* prop = scene.FindProp(state.selectedProp)) { target = prop->position; distance = 18; }
    }
    if (state.selection == SceneObject::Farm) {
        const auto plot=scene.farm.GetPlotBounds(); const auto& terrain=scene.farm.GetTerrain();
        target={-terrain.GetHalfSize()+(plot.x+plot.width*.5f)*terrain.GetTileSize(),0,
            -terrain.GetHalfSize()+(plot.z+plot.height*.5f)*terrain.GetTileSize()};
        distance=std::max(4,std::max(plot.width,plot.height))*terrain.GetTileSize()*1.7f;
        if(!plot.width) target={0,0,0};
    }
    state.camera.setCameraPos(target + glm::normalize(glm::vec3(1,.5f,1.5f)) * distance);
    state.camera.LookAt(target);
    state.focusSelection = false;
}
void EditorLayer::Draw(Scene& scene, Renderer& renderer) {
    // F1 is available even with all editor panels hidden.
    if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) { state.enabled = !state.enabled; state.captureMouse = false; }
    state.viewportHovered = state.viewportFocused = state.viewportVisible = false;
    if (!state.enabled) return;
    ImGuizmo::BeginFrame();
    DrawMenu(scene);
    if (!state.enabled) return;
    auto* viewport = ImGui::GetMainViewport();
    const auto id = ImGui::DockSpaceOverViewport(viewport);
    if (state.resetLayout || !ImGui::DockBuilderGetNode(id)->IsSplitNode()) {
        // Only initialize once; a user may intentionally merge every panel later.
        if (state.resetLayout || !ImGui::FindWindowSettingsByID(ImHashStr("Scene View"))) BuildLayout(id, viewport->WorkSize);
        state.resetLayout = false;
    }
    EditorContext context{scene, renderer, state, objects};
    for (auto& panel : panels) if (panel->visible) panel->Draw(context);
    if (state.focusSelection) Focus(scene);
}
void EditorLayer::ProcessInput(GLFWwindow* window, float dt) {
    auto& io = ImGui::GetIO();
    const bool focused = glfwGetWindowAttrib(window, GLFW_FOCUSED) == GLFW_TRUE;
    if (!state.enabled || !state.viewportVisible || !focused) state.captureMouse = false;
    if (state.enabled && focused) {
        if (!io.WantTextInput && state.viewportHovered && ImGui::IsMouseClicked(1)) state.captureMouse = true;
        if (ImGui::IsMouseReleased(1) || ImGui::IsKeyPressed(ImGuiKey_Escape)) state.captureMouse = false;
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) { state.tileBrush=TileBrush::Off; state.placingLabel=false; state.movingLabel.clear(); state.placingProp=false; }
        if (!io.WantTextInput && state.viewportHovered && ImGui::IsKeyPressed(ImGuiKey_F3, false)) state.captureMouse = !state.captureMouse;
        if (!io.WantTextInput && state.viewportFocused && !state.captureMouse) {
            if (ImGui::IsKeyPressed(ImGuiKey_F, false)) state.focusSelection = true;
            for (int i = 0; i < 4; ++i) if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_1 + i), false)) {
                state.tool = static_cast<TransformTool>(i); state.tileBrush=TileBrush::Off; state.placingLabel=false;
            }
        }
    }
    const bool captured = focused && (state.enabled ? state.captureMouse : !state.gamePaused);
    if (glfwGetInputMode(window, GLFW_CURSOR) != (captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL))
        glfwSetInputMode(window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    double x, y; glfwGetCursorPos(window, &x, &y);
    if (state.enabled && captured) {
        if (wasCaptured) state.camera.updateMouseInput(1.f/60, (x-lastX)*state.sensitivity, (lastY-y)*state.sensitivity);
        const float step = std::clamp(dt, 0.f, .1f) * state.moveSpeed / 50;
        const int keys[] = {GLFW_KEY_W, GLFW_KEY_S, GLFW_KEY_D, GLFW_KEY_A, GLFW_KEY_LEFT_SHIFT, GLFW_KEY_SPACE};
        for (int i=0;i<6;++i) if (glfwGetKey(window, keys[i]) == GLFW_PRESS) state.camera.updateKeyboardInput(step,i);
    }
    wasCaptured = captured; lastX=x; lastY=y;
}
