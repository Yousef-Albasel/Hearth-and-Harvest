#include "editor/Panels.h"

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
