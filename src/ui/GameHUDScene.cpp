#include "GameHUD.h"
#include "scene/Scene.h"
#include "NPC/NPC.h"
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <filesystem>

// The HUD's link to the game: reads the scene and the dialogue each frame and hands plain views
// to the drawing in GameHUD.cpp (which knows nothing of Scene, so tools/hud_preview.cpp can use it).
using ui::FontId;

namespace {
float EaseOut(float t) { t = std::clamp(t, 0.0f, 1.0f); return 1 - (1 - t) * (1 - t) * (1 - t); }
}

void GameHUD::Draw(Scene& scene, const glm::mat4& viewProjection, int width, int height, bool visible) {
    const ui::InputFrame input = ui::TakeInput();
    if (!visible || width <= 0 || height <= 0) { chatWasOpen = false; menuOpen = false; return; }
    BeginFrame(width, height, glfwGetTime());
    // Esc while walking about opens the pause menu (in a conversation Esc leaves the talk instead).
    bool justOpened = false;
    if (!menuOpen && !scene.dialogue.IsOpen() && input.Pressed(GLFW_KEY_ESCAPE)) {
        menuOpen = justOpened = true; menuChoice = 0; menuNote.clear(); mouseWasDown = true;
    }
    DrawBubbles(scene, viewProjection);
    Status({scene.clock.Label(), scene.purse.money, scene.purse.seeds.Total(), scene.purse.crops.Total(),
            scene.dialogue.ModelReady() ? "" : scene.dialogue.ModelStatus(), scene.SeedLine(), scene.CropLine()});
    // The mouse wheel also picks the seed while walking about.
    if (!menuOpen && !scene.dialogue.IsOpen() && !scene.tradeOpen && input.scroll != 0) scene.NextSeed(input.scroll > 0 ? -1 : 1);
    if (scene.tradeOpen) {
        const NPC* merchant = scene.Merchant();
        TradeView trade{merchant ? merchant->GetTraits().name + "\u2019s Stall" : std::string("Market"), {}};
        for (const auto& d : scene.TradeDeals()) trade.deals.push_back({d.label, d.coins, d.possible});
        trade.selected = scene.tradeChoice;
        Trade(trade);
    }
    if (menuOpen) {
        std::error_code ec;
        const bool hasSave = std::filesystem::exists(Scene::savePath, ec);
        switch (PauseMenu({menuNote, hasSave}, justOpened ? ui::InputFrame{} : input)) {
        case MenuAction::Resume: menuOpen = false; break;
        case MenuAction::Save: scene.SaveGame(menuNote); break;
        case MenuAction::Load:
            if (scene.LoadGame(menuNote)) { menuOpen = false; scene.interactionMessage = menuNote; scene.messageTimer = 4; }
            break;
        case MenuAction::Quit: glfwSetWindowShouldClose(window, GLFW_TRUE); break;
        default: break;
        }
        EndFrame();
        return;
    }
    if (scene.dialogue.IsOpen()) DrawChat(scene, input);
    else {
        chatWasOpen = false;
        const auto p = scene.player.GetPosition();
        std::string hint = scene.interactionMessage;
        if (hint.empty()) hint = scene.TradeHint();
        if (hint.empty()) hint = scene.TalkHint();
        if (hint.empty()) hint = scene.farm.GetInteractionHint(p.x, p.z);
        if (hint.empty()) hint = scene.QuestText(); // a villager's request the player took
        if (!hint.empty()) Hint(hint);
    }
    EndFrame();
}

void GameHUD::DrawChat(Scene& scene, const ui::InputFrame& input) {
    auto& dialogue = scene.dialogue;
    const ChatView view{dialogue.PartnerName(scene), &dialogue.Lines(), dialogue.Replying(),
                        dialogue.ModelReady() ? "" : dialogue.ModelStatus(), dialogue.LastTiming()};
    switch (Chat(view, input)) {
    case ChatAction::Send: if (dialogue.Send(scene, field.text)) field.Clear(); break;
    case ChatAction::Leave: dialogue.Close(scene); break;
    default: break;
    }
}

// What villagers say to each other, over their heads (nearby and on screen only), and a thinking
// bubble over the villager the player is talking to until their reply starts.
void GameHUD::DrawBubbles(Scene& scene, const glm::mat4& viewProjection) {
    const glm::vec3 eye = scene.player.GetPosition();
    const double dialogueNow = ai::Dialogue::Now();
    auto project = [&](const NPC& npc, glm::vec2& out, float& distance) {
        const glm::vec3 head = npc.GetPosition() + glm::vec3(0, 2.2f, 0);
        distance = glm::length(head - eye);
        if (distance > 22) return false;
        const glm::vec4 clip = viewProjection * glm::vec4(head, 1);
        if (clip.w <= .1f) return false; // behind the camera
        const glm::vec2 ndc{clip.x / clip.w, clip.y / clip.w};
        if (std::abs(ndc.x) > 1.2f || std::abs(ndc.y) > 1.2f) return false;
        out = {(ndc.x * .5f + .5f) * painter.Width(), (.5f - ndc.y * .5f) * painter.Height()};
        return true;
    };
    struct Pending { float distance; glm::vec2 anchor; std::string name; const std::vector<std::string>* lines;
                     size_t reveal; float alpha, rise; bool thinking; };
    std::vector<Pending> pending;
    static const std::vector<std::string> none;
    for (auto it = seenBubbles.begin(); it != seenBubbles.end();)
        it = scene.dialogue.Bubbles().count(it->first) ? std::next(it) : seenBubbles.erase(it);
    for (const auto& [id, bubble] : scene.dialogue.Bubbles()) {
        const NPC* npc = scene.FindNPC(id);
        if (!npc || npc->IsHidden() || bubble.text.empty()) continue;
        auto& seen = seenBubbles[id];
        if (seen.text != bubble.text) seen = {bubble.text, now};
        glm::vec2 anchor; float distance;
        if (!project(*npc, anchor, distance)) continue;
        const float age = float(now - seen.since);
        const float fadeOut = std::clamp(float(bubble.until - dialogueNow) / .5f, 0.0f, 1.0f);
        const float alpha = std::clamp(1.3f - distance / 22, .35f, 1.0f) * EaseOut(age / .2f) * fadeOut;
        pending.push_back({distance, anchor, npc->GetTraits().name, &Wrapped(FontId::BubbleText, bubble.text, 250 * s),
                           size_t(age * 55), alpha, (1 - EaseOut(age / .25f)) * 10 * s, false});
    }
    const auto& dialogue = scene.dialogue;
    if (dialogue.IsOpen() && dialogue.Replying() && (dialogue.Lines().empty() || dialogue.Lines().back().fromPlayer ||
                                                     dialogue.Lines().back().text.empty())) {
        if (const NPC* npc = scene.FindNPC(dialogue.TalkingTo()); npc && !npc->IsHidden()) {
            glm::vec2 anchor; float distance;
            if (project(*npc, anchor, distance)) pending.push_back({distance, anchor, "", &none, 0, 1, 0, true});
        }
    }
    std::sort(pending.begin(), pending.end(), [](const Pending& a, const Pending& b) { return a.distance > b.distance; });
    for (const auto& p : pending) DrawBubble(p.anchor, p.name, *p.lines, p.reveal, p.alpha, p.rise, p.thinking);
}
