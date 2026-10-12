#pragma once
#include "Vendor/imgui/imgui.h"
#include <glm/glm.hpp>

namespace EditorWidgets {
inline bool Section(const char* label) { return ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen); }
inline bool Vector3(const char* label, glm::vec3& value, float speed = .05f) {
    ImGui::TextUnformatted(label);
    ImGui::PushID(label);
    ImGui::SetNextItemWidth(-1);
    const bool changed = ImGui::DragFloat3("##value", &value.x, speed, 0, 0, "%.2f");
    ImGui::PopID();
    return changed;
}
inline void Help(const char* text) { if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text); }
}
