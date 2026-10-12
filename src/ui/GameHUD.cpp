#include "GameHUD.h"
#include "scene/Scene.h"
#include "Vendor/imgui/imgui.h"

void DrawGameHUD(const Scene& scene) {
    auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({viewport->Pos.x + 16, viewport->Pos.y + 16});
    const auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings;
    ImGui::SetNextWindowBgAlpha(.6f);
    ImGui::Begin("Play controls", nullptr, flags);
    ImGui::TextUnformatted("F1 Editor   |   WASD Move   Shift Run   Space Jump   E Farm");
    ImGui::End();
    const auto p = scene.player.GetPosition();
    if (!scene.farm.IsOnFarmPlot(p.x, p.z) && scene.interactionMessage.empty()) return;
    ImGui::SetNextWindowPos({viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y - 30}, 0, {.5f, 1});
    ImGui::SetNextWindowBgAlpha(.8f);
    ImGui::Begin("Farm HUD", nullptr, flags);
    ImGui::TextUnformatted(scene.farm.GetTileStatusText(p.x, p.z).c_str());
    ImGui::TextUnformatted(scene.farm.GetInteractionHint(p.x, p.z).c_str());
    if (!scene.interactionMessage.empty()) ImGui::TextColored({.8f,.9f,.5f,1}, "%s", scene.interactionMessage.c_str());
    ImGui::End();
}
