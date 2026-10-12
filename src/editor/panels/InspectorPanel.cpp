#include "editor/Panels.h"

namespace {
class InspectorPanel final : public EditorPanel {
public:
    InspectorPanel() : EditorPanel("Inspector") {}
    void Draw(EditorContext& c) override {
        if (ImGui::Begin(Title(), &visible)) {
            bool found = false;
            for (const auto& object : c.objects) if (object.id == c.state.selection) {
                found = true;
                ImGui::TextColored(ImVec4(.75f,.85f,.65f,1), "%s", object.name);
                ImGui::Separator();
                object.inspector(c);
                break;
            }
            if (!found) ImGui::TextWrapped("Select an object in the hierarchy or scene view.");
        }
        ImGui::End();
    }
};
}
std::unique_ptr<EditorPanel> MakeInspectorPanel() { return std::make_unique<InspectorPanel>(); }
