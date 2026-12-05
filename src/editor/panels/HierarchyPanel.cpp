#include "editor/Panels.h"
#include <string>

namespace {
class HierarchyPanel final : public EditorPanel {
public:
    HierarchyPanel() : EditorPanel("Hierarchy") {}
    void Draw(EditorContext& c) override {
        if (ImGui::Begin(Title(), &visible)) {
            ImGui::TextDisabled("Search hierarchy");
            filter.Draw("##search", -1);
            ImGui::Separator();
            for (const auto& object : c.objects) {
                if (object.id == SceneObject::NPC) { // one row per villager
                    for (int i = 0; i < int(c.scene.npcs.size()); ++i) {
                        const auto& npc = *c.scene.npcs[i];
                        const std::string label = npc.GetTraits().name + "  (" + npc.GetId() + ")";
                        if (!filter.PassFilter(label.c_str())) continue;
                        ImGui::PushID(1000 + i); ImGui::Indent(14);
                        if (ImGui::Selectable(label.c_str(), c.state.selection == SceneObject::NPC && c.scene.selectedNPC == i,
                            ImGuiSelectableFlags_AllowDoubleClick)) {
                            c.state.selection = SceneObject::NPC; c.scene.selectedNPC = i;
                            if (ImGui::IsMouseDoubleClicked(0)) c.state.focusSelection = true;
                        }
                        ImGui::Unindent(14); ImGui::PopID();
                    }
                    continue;
                }
                if (!filter.PassFilter(object.name)) continue;
                ImGui::PushID(static_cast<int>(object.id));
                if (object.id != SceneObject::World) ImGui::Indent(14);
                if (ImGui::Selectable(object.name, c.state.selection == object.id,
                    ImGuiSelectableFlags_AllowDoubleClick)) {
                    c.state.selection = object.id;
                    if (ImGui::IsMouseDoubleClicked(0)) c.state.focusSelection = true;
                }
                if (object.id != SceneObject::World) ImGui::Unindent(14);
                ImGui::PopID();
            }
            ImGui::Spacing();
            ImGui::TextDisabled("Double-click to focus");
        }
        ImGui::End();
    }
private:
    ImGuiTextFilter filter;
};
}
std::unique_ptr<EditorPanel> MakeHierarchyPanel() { return std::make_unique<HierarchyPanel>(); }
