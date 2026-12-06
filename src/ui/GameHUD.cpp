#include "GameHUD.h"
#include "scene/Scene.h"
#include "NPC/NPC.h"
#include "Vendor/imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/glm.hpp>

// Minimal play HUD: the clock and the player's purse in the top-right corner, a small hint
// only while standing on farmland or at the market, and the trade panel while trading.
// The conversation window: the exchange so far, the reply as it streams in, and a text box.
static void DrawChat(Scene& scene) {
    auto& dialogue = scene.dialogue;
    static char input[300] = "";
    auto* viewport = ImGui::GetMainViewport();
    const float width = std::min(680.0f, viewport->Size.x - 40);
    ImGui::SetNextWindowPos({viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y - 24}, 0, {.5f, 1});
    ImGui::SetNextWindowSize({width, 300});
    ImGui::SetNextWindowBgAlpha(.72f);
    ImGui::Begin("Conversation", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoFocusOnAppearing);
    const std::string name = dialogue.PartnerName(scene);
    ImGui::TextColored({1, .9f, .6f, 1}, "%s", name.c_str());
    if (!dialogue.ModelReady()) {
        ImGui::SameLine();
        ImGui::TextColored({1, .6f, .4f, .9f}, "  %s", dialogue.ModelStatus().c_str());
    }
    ImGui::Separator();
    const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetTextLineHeightWithSpacing() + 4;
    ImGui::BeginChild("lines", {0, -footer}, false);
    const auto& lines = dialogue.Lines();
    for (size_t i = 0; i < lines.size(); ++i) {
        const auto& line = lines[i];
        const bool streaming = dialogue.Replying() && i + 1 == lines.size();
        if (line.fromPlayer) ImGui::TextColored({.65f, .85f, 1, 1}, "You:");
        else if (!line.text.empty() && line.text[0] == '(') { ImGui::TextColored({1, 1, 1, .5f}, "%s", line.text.c_str()); continue; }
        else ImGui::TextColored({1, .9f, .6f, 1}, "%s:", name.c_str());
        ImGui::SameLine();
        const std::string text = streaming ? line.text + (int(ImGui::GetTime() * 3) % 2 ? " ..." : " ..  ") : line.text;
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted(text.c_str());
        ImGui::PopTextWrapPos();
    }
    static size_t lastCount = 0, lastLength = 0;
    const size_t length = lines.empty() ? 0 : lines.back().text.size();
    if (lines.size() != lastCount || length != lastLength) ImGui::SetScrollHereY(1.0f);
    lastCount = lines.size(); lastLength = length;
    ImGui::EndChild();

    ImGui::SetNextItemWidth(-1);
    if (!ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
    const bool entered = ImGui::InputTextWithHint("##say", dialogue.Replying() ? (name + " is speaking...").c_str() : "Say something and press Enter",
        input, sizeof(input), ImGuiInputTextFlags_EnterReturnsTrue);
    if (entered && dialogue.Send(scene, input)) input[0] = 0;
    ImGui::TextColored({1, 1, 1, .45f}, "[Enter] Say   [Esc] Leave");
    if (!dialogue.LastTiming().empty()) {
        ImGui::SameLine();
        ImGui::TextColored({1, 1, 1, .3f}, "   %s", dialogue.LastTiming().c_str());
    }
    ImGui::End();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { dialogue.Close(scene); input[0] = 0; }
}

// What villagers say to each other, in a bubble over their heads (nearby and on screen only).
static void DrawBubbles(Scene& scene, const glm::mat4& viewProjection) {
    auto* viewport = ImGui::GetMainViewport();
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const glm::vec3 eye = scene.player.GetPosition();
    const float wrap = 230;
    for (const auto& [id, bubble] : scene.dialogue.Bubbles()) {
        const NPC* npc = scene.FindNPC(id);
        if (!npc || npc->IsHidden() || bubble.text.empty()) continue;
        const glm::vec3 head = npc->GetPosition() + glm::vec3(0, 2.2f, 0);
        const float distance = glm::length(head - eye);
        if (distance > 22) continue;
        const glm::vec4 clip = viewProjection * glm::vec4(head, 1);
        if (clip.w <= .1f) continue; // behind the camera
        const glm::vec2 ndc{clip.x / clip.w, clip.y / clip.w};
        if (std::abs(ndc.x) > 1.2f || std::abs(ndc.y) > 1.2f) continue;
        const ImVec2 anchor{viewport->Pos.x + (ndc.x * .5f + .5f) * viewport->Size.x,
                            viewport->Pos.y + (.5f - ndc.y * .5f) * viewport->Size.y};
        const std::string text = npc->GetTraits().name + ": " + bubble.text;
        const ImVec2 size = ImGui::CalcTextSize(text.c_str(), nullptr, false, wrap);
        const float alpha = std::clamp(1.3f - distance / 22, .35f, 1.0f);
        const ImVec2 min{anchor.x - size.x * .5f - 8, anchor.y - size.y - 14};
        const ImVec2 max{anchor.x + size.x * .5f + 8, anchor.y - 4};
        draw->AddRectFilled(min, max, ImGui::GetColorU32({.08f, .07f, .06f, .72f * alpha}), 6);
        draw->AddTriangleFilled({anchor.x - 6, max.y}, {anchor.x + 6, max.y}, anchor, ImGui::GetColorU32({.08f, .07f, .06f, .72f * alpha}));
        draw->AddText(nullptr, 0, {min.x + 8, min.y + 5}, ImGui::GetColorU32({1, .95f, .85f, alpha}), text.c_str(), nullptr, wrap);
    }
}

void DrawGameHUD(Scene& scene, const glm::mat4& viewProjection) {
    DrawBubbles(scene, viewProjection);
    const auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground;
    auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({viewport->Pos.x + viewport->Size.x - 16, viewport->Pos.y + 12}, 0, {1, 0});
    ImGui::Begin("Clock", nullptr, flags);
    ImGui::TextColored({1, 1, 1, .85f}, "%s", scene.clock.Label().c_str());
    ImGui::TextColored({1, .9f, .6f, .85f}, "Coins %d  Seeds %d  Crops %d", scene.purse.money, scene.purse.seeds, scene.purse.crops);
    if (!scene.dialogue.ModelReady()) ImGui::TextColored({1, 1, 1, .45f}, "%s", scene.dialogue.ModelStatus().c_str());
    ImGui::End();
    if (scene.tradeOpen) {
        const NPC* merchant = scene.Merchant();
        ImGui::SetNextWindowPos({viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y - 70}, 0, {.5f, 1});
        ImGui::SetNextWindowBgAlpha(.55f);
        ImGui::Begin("Trade", nullptr, flags & ~ImGuiWindowFlags_NoBackground);
        ImGui::TextColored({1, .9f, .6f, 1}, "%s's stall   Coins %d  Seeds %d  Crops %d",
            merchant ? merchant->GetTraits().name.c_str() : "Market", scene.purse.money, scene.purse.seeds, scene.purse.crops);
        const auto deals = scene.TradeDeals();
        for (size_t i = 0; i < deals.size(); ++i) {
            const auto& d = deals[i];
            ImGui::TextColored(d.possible ? ImVec4(1, 1, 1, .9f) : ImVec4(1, 1, 1, .35f), "[%d] %-22s %+d coins",
                int(i + 1), d.label.c_str(), d.coins);
        }
        ImGui::TextColored({1, 1, 1, .5f}, "[E] Close");
        ImGui::End();
    }
    if (scene.dialogue.IsOpen()) { DrawChat(scene); return; }
    const auto p = scene.player.GetPosition();
    std::string hint = scene.interactionMessage;
    if (hint.empty()) hint = scene.TradeHint();
    if (hint.empty()) hint = scene.TalkHint();
    if (hint.empty()) hint = scene.farm.GetInteractionHint(p.x, p.z);
    if (hint.empty()) return;
    ImGui::SetNextWindowPos({viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y - 40}, 0, {.5f, 1});
    ImGui::Begin("Farm hint", nullptr, flags);
    ImGui::TextColored({1, 1, 1, .85f}, "%s", hint.c_str());
    ImGui::End();
}
