#include "GameHUD.h"
#include "scene/Scene.h"
#include "Vendor/imgui/imgui.h"

// Minimal play HUD: the clock and the player's purse in the top-right corner, and a small hint
// only while standing on farmland or at a market stall.
void DrawGameHUD(const Scene& scene) {
    const auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground;
    auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({viewport->Pos.x + viewport->Size.x - 16, viewport->Pos.y + 12}, 0, {1, 0});
    ImGui::Begin("Clock", nullptr, flags);
    ImGui::TextColored({1, 1, 1, .85f}, "%s", scene.clock.Label().c_str());
    ImGui::TextColored({1, .9f, .6f, .85f}, "Coins %d  Seeds %d  Crops %d", scene.purse.money, scene.purse.seeds, scene.purse.crops);
    ImGui::End();
    const auto p = scene.player.GetPosition();
    std::string hint = scene.interactionMessage;
    if (hint.empty()) hint = scene.TradeHint();
    if (hint.empty()) hint = scene.farm.GetInteractionHint(p.x, p.z);
    if (hint.empty()) return;
    ImGui::SetNextWindowPos({viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y - 40}, 0, {.5f, 1});
    ImGui::Begin("Farm hint", nullptr, flags);
    ImGui::TextColored({1, 1, 1, .85f}, "%s", hint.c_str());
    ImGui::End();
}
