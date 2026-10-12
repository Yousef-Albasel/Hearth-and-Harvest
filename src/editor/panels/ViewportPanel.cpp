#include "editor/Panels.h"
#include "editor/EditorMath.h"
#include "Vendor/ImGuizmo/ImGuizmo.h"
#include <glm/gtc/type_ptr.hpp>
#include <cstdint>

namespace {
class ViewportPanel final : public EditorPanel {
public:
    ViewportPanel() : EditorPanel("Scene View") {}
    void Draw(EditorContext& c) override {
        auto& s = c.state;
        if (ImGui::Begin(Title(), &visible, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            const char* tools[] = {"Select", "Move", "Rotate", "Scale"};
            for (int i = 0; i < 4; ++i) {
                if (i) ImGui::SameLine();
                if (ImGui::RadioButton(tools[i], int(s.tool) == i)) s.tool = static_cast<TransformTool>(i);
            }
            ImGui::SameLine(); if (ImGui::Button("Focus")) s.focusSelection = true;
            ImGui::SameLine(); ImGui::Checkbox("Snap", &s.snap);
            ImGui::TextDisabled("%.0f FPS | %s | RMB + WASD to fly | F focus | 1-4 tools",
                ImGui::GetIO().Framerate, s.running ? "Simulating" : "Paused");
            const auto size = ImGui::GetContentRegionAvail();
            if (size.x >= 1 && size.y >= 1) {
                s.viewportVisible = true;
                s.viewportOrigin = ImGui::GetCursorScreenPos(); s.viewportSize = size;
                auto& target = c.renderer.Viewport();
                auto dpi = ImGui::GetIO().DisplayFramebufferScale;
                target.Resize(int(size.x * dpi.x), int(size.y * dpi.y));
                ImGui::Image(reinterpret_cast<ImTextureID>(static_cast<intptr_t>(target.Texture())), size, {0, 1}, {1, 0});
                s.viewportHovered = ImGui::IsItemHovered();
                s.viewportFocused = ImGui::IsWindowFocused();
                const auto view = s.camera.getViewMatrix();
                const auto projection = c.renderer.Projection(target.Width(), target.Height());
                const bool gizmoCapturesMouse = DrawGizmo(c, view, projection);
                if (s.viewportHovered && ImGui::IsMouseClicked(0) && !gizmoCapturesMouse && !s.captureMouse) {
                    const auto mouse = ImGui::GetIO().MousePos;
                    const auto ray = EditorMath::ViewRay({(mouse.x - s.viewportOrigin.x) / size.x,
                        (mouse.y - s.viewportOrigin.y) / size.y}, view, projection);
                    const auto origin = s.camera.getCameraPos();
                    if (EditorMath::RayBox(origin, ray, c.scene.npc.GetAABB())) s.selection = SceneObject::NPC;
                    else {
                        const float t = std::abs(ray.y) > .0001f ? -origin.y / ray.y : -1;
                        auto point = origin + ray * t;
                        s.selection = t > 0 && c.scene.farm.IsInBounds(point.x, point.z) ?
                            (c.scene.farm.IsOnFarmPlot(point.x, point.z) ? SceneObject::Farm : SceneObject::Terrain) : SceneObject::None;
                    }
                }
            }
        }
        ImGui::End();
    }
private:
    bool DrawGizmo(EditorContext& c, const glm::mat4& view, const glm::mat4& projection) {
        auto& s = c.state;
        const bool npcSelected = s.selection == SceneObject::NPC;
        const bool playerSelected = s.selection == SceneObject::Player;
        if ((!npcSelected && !playerSelected) || s.tool == TransformTool::Select || s.captureMouse) return false;
        auto position = npcSelected ? c.scene.npc.GetPosition() : c.scene.player.GetPosition();
        const float yaw = npcSelected ? c.scene.npc.GetRotation() : 0;
        const float scale = npcSelected ? c.scene.npc.GetScale() : 1;
        auto matrix = glm::translate(glm::mat4(1), position) * glm::rotate(glm::mat4(1), yaw, glm::vec3(0, 1, 0)) *
            glm::scale(glm::mat4(1), glm::vec3(scale));
        auto op = ImGuizmo::TRANSLATE;
        if (npcSelected && s.tool == TransformTool::Rotate) op = ImGuizmo::ROTATE_Y;
        if (npcSelected && s.tool == TransformTool::Scale) op = ImGuizmo::SCALE;
        float snap[3] = {s.snapDistance, s.snapDistance, s.snapDistance};
        if (op == ImGuizmo::ROTATE_Y) snap[0] = 15;
        if (op == ImGuizmo::SCALE) snap[0] = .1f;
        ImGuizmo::SetDrawlist(); ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetRect(s.viewportOrigin.x, s.viewportOrigin.y, s.viewportSize.x, s.viewportSize.y);
        if (ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection), op,
            ImGuizmo::LOCAL, glm::value_ptr(matrix), nullptr, s.snap ? snap : nullptr)) {
            if (npcSelected) {
                float newScale = scale;
                for (int axis = 0; axis < 3; ++axis) {
                    const float candidate = glm::length(glm::vec3(matrix[axis]));
                    if (std::abs(candidate - scale) > std::abs(newScale - scale)) newScale = candidate;
                }
                c.scene.npc.SetTransform(glm::vec3(matrix[3]), std::atan2(matrix[2].x, matrix[2].z), newScale);
            } else c.scene.player.SetPosition(glm::vec3(matrix[3]));
        }
        return ImGuizmo::IsOver() || ImGuizmo::IsUsing();
    }
};
}
std::unique_ptr<EditorPanel> MakeViewportPanel() { return std::make_unique<ViewportPanel>(); }
