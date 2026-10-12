#include "editor/Panels.h"

namespace {
class ConsolePanel final : public EditorPanel {
public:
    ConsolePanel() : EditorPanel("Console") {}
    void Draw(EditorContext& c) override {
        if (ImGui::Begin(Title(), &visible)) {
            if (ImGui::SmallButton("Clear")) c.scene.messages.clear();
            ImGui::SameLine(); filter.Draw("Filter", 200);
            ImGui::BeginChild("Messages");
            const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
            for (const auto& message : c.scene.messages) if (filter.PassFilter(message.c_str())) ImGui::TextUnformatted(message.c_str());
            if (atBottom) ImGui::SetScrollHereY(1);
            ImGui::EndChild();
        }
        ImGui::End();
    }
private:
    ImGuiTextFilter filter;
};
}
std::unique_ptr<EditorPanel> MakeConsolePanel() { return std::make_unique<ConsolePanel>(); }
