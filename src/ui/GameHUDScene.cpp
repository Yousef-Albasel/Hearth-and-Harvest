#include "GameHUD.h"
#include "scene/Scene.h"
#include "NPC/NPC.h"
#include "Vendor/imgui/imgui.h"
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <filesystem>
#include <string>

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
    if (scene.sleeping) {
        SleepOverlay(scene.clock.Label(), float(scene.clock.totalHours - scene.sleptAt));
        EndFrame();
        return;
    }
    if (scene.dialogue.IsOpen()) {
        if (input.Pressed(GLFW_KEY_F8)) promptDebug = !promptDebug;
        DrawChat(scene, input);
        if (promptDebug) DrawPromptDebug(scene);
    } else {
        promptDebug = false; promptDebugNpc.clear();
        chatWasOpen = false;
        const auto p = scene.player.GetPosition();
        std::string hint = scene.interactionMessage;
        if (hint.empty()) hint = scene.TradeHint();
        if (hint.empty()) hint = scene.TalkHint();
        if (hint.empty() && !scene.tradeOpen && scene.PlayerBed()) hint = "[E] Sleep";
        if (hint.empty() && !scene.tradeOpen) hint = scene.doors.Hint(p, scene.player.GetLookAngles().x);
        if (hint.empty() && !scene.tradeOpen) hint = scene.FarmHint();
        if (!scene.tradeOpen) DrawFarmTile(scene, viewProjection);
        if (hint.empty()) hint = scene.QuestText(); // a villager's request the player took
        if (!hint.empty()) Hint(hint);
    }
    EndFrame();
}

namespace {
std::string Hours(float hours) { // "5 h 20 min", "40 min"
    const int minutes = std::max(0, int(std::round(hours * 60)));
    if (minutes < 60) return std::to_string(minutes) + " min";
    const int h = minutes / 60, m = minutes % 60;
    return std::to_string(h) + " h" + (m ? " " + std::to_string(m) + " min" : std::string());
}
std::string Capital(std::string s) { if (!s.empty()) s[0] = char(std::toupper(static_cast<unsigned char>(s[0]))); return s; }
}

// The farm tile the player looks at: an outline on the ground and the card with its crop, growth and water.
void GameHUD::DrawFarmTile(Scene& scene, const glm::mat4& viewProjection) {
    int x, z;
    if (!scene.FarmTarget(x, z)) return;
    const auto& terrain = scene.farm.GetTerrain();
    const ::Tile* tile = terrain.GetTile(x, z);
    if (!tile) return;
    // Outline: the tile's corners on the ground, projected to the screen.
    const float size = terrain.GetTileSize(), half = terrain.GetHalfSize();
    const glm::vec2 c0{-half + x * size, -half + z * size};
    const glm::vec2 offsets[4] = {{.06f, .06f}, {size - .06f, .06f}, {size - .06f, size - .06f}, {.06f, size - .06f}};
    glm::vec2 corners[4];
    bool onScreen = true;
    for (int i = 0; i < 4; ++i) {
        const glm::vec2 g = c0 + offsets[i];
        const glm::vec4 clip = viewProjection * glm::vec4(g.x, scene.farm.GetHeightAt(g.x, g.y) + .04f, g.y, 1);
        if (clip.w <= .05f) { onScreen = false; break; }
        corners[i] = {(clip.x / clip.w * .5f + .5f) * painter.Width(), (.5f - clip.y / clip.w * .5f) * painter.Height()};
    }
    if (onScreen) TileOutline(corners, 1);

    const auto& crop = tile->crop;
    const std::string name = Capital(CropName(scene.farm.CropTypeAt(x, z)));
    TileView view;
    view.owner = scene.FarmOwner(x, z);
    const float T = std::max(crop.growthTime, .01f);
    const auto growthLeft = [&] { return std::max(0.0f, (3 - std::max(crop.growthStage, 1)) * T - crop.growthTimer); };
    const char* stages[] = {"Seedling", "Young plant", "Nearly grown", "Ripe"};
    const auto witherWarning = [&] {
        const float left = crop.witherTime - crop.timeSinceWatered;
        if (left < crop.witherTime * .6f) view.warning = "Withers in " + Hours(left) + " without water";
    };
    switch (tile->type) {
    case TileType::Plot:
        view.title = "Tilled soil";
        view.state = "Ready to sow";
        break;
    case TileType::Seeded:
        view.title = name;
        view.state = "Seeded \u2013 needs water to sprout";
        view.growth = 0; view.growthText = "Seedling (not growing until watered)";
        view.water = 0; view.waterText = "Dry";
        witherWarning();
        break;
    case TileType::Watered:
        view.title = name;
        view.state = "Watered and growing";
        view.growth = std::clamp((std::max(crop.growthStage, 1) - 1 + crop.growthTimer / T) / 2.0f, 0.0f, 1.0f);
        view.growthText = std::string(stages[std::clamp(crop.growthStage, 0, 3)]) + " \u2013 ripe in about " + Hours(growthLeft());
        view.water = crop.waterLevel;
        view.waterText = "Water: dry in " + Hours(crop.waterLevel / std::max(crop.waterDecayRate, .001f));
        break;
    case TileType::Growing:
        view.title = name;
        view.state = "Growing \u2013 water it again";
        view.growth = std::clamp((crop.growthStage - 1 + crop.growthTimer / T) / 2.0f, 0.0f, 1.0f);
        view.growthText = std::string(stages[std::clamp(crop.growthStage, 0, 3)]) + " \u2013 ripe in about " + Hours(growthLeft());
        view.water = 0; view.waterText = "Water: dry";
        witherWarning();
        break;
    case TileType::Grown:
        view.title = name;
        view.state = "Ripe \u2013 ready to harvest";
        view.growth = 1; view.growthText = "Ripe";
        break;
    case TileType::Withered:
        view.title = name + " (withered)";
        view.state = "Dried out \u2013 clear it to sow again";
        break;
    default: return;
    }
    TilePanel(view);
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

// F8 while talking: what each villager's model was given for every reply, exactly as sent.
namespace {
std::string RecordText(const ai::Dialogue::PromptRecord& r, const std::string& name) {
    std::string out = "=== " + name + " | " + r.kind + " | " + r.when + " | " + r.status + " ===\n";
    char settings[160];
    std::snprintf(settings, sizeof settings, "slot %d, temperature %.2f, max tokens %d, JSON reply: %s\n",
                  r.slot, r.temperature, r.maxTokens, r.jsonSchema ? "yes" : "no");
    out += settings;
    if (!r.stop.empty()) {
        out += "stop:";
        for (const auto& s : r.stop) {
            std::string shown;
            for (char c : s) shown += c == '\n' ? std::string("\\n") : std::string(1, c);
            out += " \"" + shown + "\"";
        }
        out += "\n";
    }
    for (const auto& m : r.messages) out += "\n--- " + m.role + " ---\n" + m.content + "\n";
    out += "\n--- model reply (raw) ---\n" + r.reply + "\n";
    return out;
}
void WrappedText(const std::string& text) {
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
    ImGui::PopTextWrapPos();
}
}

void GameHUD::DrawPromptDebug(Scene& scene) {
    auto& dialogue = scene.dialogue;
    const auto nameOf = [&](const std::string& id) {
        const NPC* npc = scene.FindNPC(id);
        return npc ? npc->GetTraits().name : id;
    };
    const std::string shown = promptDebugNpc.empty() ? dialogue.TalkingTo() : promptDebugNpc;
    ImGui::SetNextWindowPos(ImVec2(20, 20), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(760, 640), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Villager prompts (F8)", &promptDebug)) { ImGui::End(); return; }
    if (ImGui::BeginCombo("Villager", nameOf(shown).c_str())) {
        if (ImGui::Selectable(("Talking to: " + nameOf(dialogue.TalkingTo())).c_str(), promptDebugNpc.empty())) promptDebugNpc.clear();
        for (const auto& npc : scene.npcs)
            if (ImGui::Selectable(npc->GetTraits().name.c_str(), promptDebugNpc == npc->GetId())) promptDebugNpc = npc->GetId();
        ImGui::EndCombo();
    }
    std::vector<const ai::Dialogue::PromptRecord*> records;
    for (const auto& r : dialogue.PromptLog()) if (r.npcId == shown) records.push_back(&r);
    ImGui::SameLine();
    if (ImGui::Button("Copy all") && !records.empty()) {
        std::string all;
        for (const auto* r : records) all += RecordText(*r, nameOf(shown)) + "\n";
        ImGui::SetClipboardText(all.c_str());
    }
    ImGui::TextDisabled("%zu requests kept for %s (newest first). Token counts are estimates (~3.5 characters each).",
                        records.size(), nameOf(shown).c_str());
    if (dialogue.Replying() && shown == dialogue.TalkingTo()) ImGui::TextColored(ImVec4(1, .8f, .3f, 1), "Building or streaming a reply...");
    ImGui::Separator();
    ImGui::BeginChild("records");
    for (size_t n = records.size(); n-- > 0;) {
        const auto& r = *records[n];
        size_t chars = 0;
        for (const auto& m : r.messages) chars += m.content.size();
        char header[256];
        std::snprintf(header, sizeof header, "#%zu  %s  |  %s  |  %s  |  %zu messages, ~%zu tokens###rec%d",
                      n + 1, r.kind.c_str(), r.when.c_str(), r.status.c_str(), r.messages.size(), chars * 2 / 7, r.request);
        if (!ImGui::CollapsingHeader(header, n + 1 == records.size() ? ImGuiTreeNodeFlags_DefaultOpen : 0)) continue;
        ImGui::PushID(r.request);
        if (ImGui::SmallButton("Copy this request")) ImGui::SetClipboardText(RecordText(r, nameOf(shown)).c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("slot %d, temperature %.2f, max tokens %d%s", r.slot, r.temperature, r.maxTokens, r.jsonSchema ? ", JSON reply" : "");
        for (size_t i = 0; i < r.messages.size(); ++i) {
            const auto& m = r.messages[i];
            char label[96];
            std::snprintf(label, sizeof label, "%s  (%zu chars)###m%zu", m.role.c_str(), m.content.size(), i);
            // The system prompt and the newest message start open; older turns stay folded.
            const bool open = i == 0 || i + 1 == r.messages.size();
            if (ImGui::TreeNodeEx(label, open ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
                if (ImGui::SmallButton("Copy")) ImGui::SetClipboardText(m.content.c_str());
                WrappedText(m.content);
                ImGui::TreePop();
            }
        }
        if (ImGui::TreeNodeEx("Model reply (raw)", ImGuiTreeNodeFlags_DefaultOpen)) {
            WrappedText(r.reply.empty() ? std::string("(nothing yet)") : r.reply);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::End();
}
