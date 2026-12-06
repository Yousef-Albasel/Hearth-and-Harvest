#include "ai/Dialogue.h"
#include "ai/Prompt.h"
#include "Vendor/nlohmann/json.hpp"
#include "scene/Scene.h"
#include "NPC/NPC.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

// Villagers talking to each other. Two neighbours standing (or sitting) close together, neither walking,
// trade three short lines: A opens, B answers, A closes. Each line is a normal villager reply (same persona
// prompt, same JSON) streamed into a speech bubble. A brings up the most important thing on its mind from
// the last three days; B keeps it as a "heard" memory and may pass it on later, a little less important
// each time. A "report" said within earshot is overheard by everyone close by.
namespace ai {

static constexpr float kMeetDistance = 3.5f;   // metres between two villagers for a chat to start
static constexpr float kApartDistance = 5.0f;  // a chat ends when they drift further apart
static constexpr float kEarshot = 10.0f;       // who overhears a report
static constexpr double kPairCooldown = 3.0;   // game hours before the same two chat again
static constexpr double kChatPause = 8.0;      // real seconds between two chats anywhere in the village
static constexpr double kChatTimeout = 30.0;   // real seconds; a chat that takes longer is dropped
static constexpr double kNewsWindow = 72.0;    // game hours: how old news may be
static constexpr int kNewsImportance = 3;      // the least important memory worth passing on

static std::string Clip(const std::string& s, size_t n) { return s.size() <= n ? s : s.substr(0, n) + "..."; }
static std::string DayLabel(double totalHours) {
    const int day = int(std::floor(totalHours / 24.0)) + 1;
    const float hour = float(std::fmod(totalHours, 24.0));
    const char* period = hour < 5 ? "night" : hour < 12 ? "morning" : hour < 17 ? "afternoon" : hour < 21 ? "evening" : "night";
    return "Day " + std::to_string(day) + " " + period;
}
static float Distance(const NPC& a, const NPC& b) {
    const auto d = a.GetPosition() - b.GetPosition();
    return std::sqrt(d.x * d.x + d.z * d.z);
}
static std::string PairKey(const std::string& a, const std::string& b) { return a < b ? a + "|" + b : b + "|" + a; }
static bool FreeToChat(const NPC& npc) { return !npc.IsHidden() && npc.GetCurrentState() != CharacterState::Walking; }

// The most important recent thing `teller` could pass on to `listener`, if any.
static bool FindNews(VillageDB& db, const std::set<std::string>& told, const std::string& teller, const std::string& listener,
                     double now, Memory& out) {
    for (auto& m : db.Notable(teller, now - kNewsWindow, kNewsImportance, 8)) {
        if (m.about == listener || told.count(listener + "|" + std::to_string(m.id))) continue;
        out = std::move(m);
        return true;
    }
    return false;
}

std::string Dialogue::ChatPartner(const std::string& id) const {
    if (!chatting) return "";
    if (id == chat.a) return chat.b;
    if (id == chat.b) return chat.a;
    return "";
}

void Dialogue::UpdateChatter(Scene& scene) {
    const double now = Now();
    for (auto it = bubbles.begin(); it != bubbles.end();) it = it->second.until < now ? bubbles.erase(it) : std::next(it);
    if (chatting) {
        const NPC* a = scene.FindNPC(chat.a);
        const NPC* b = scene.FindNPC(chat.b);
        if (!a || !b || a->IsHidden() || b->IsHidden() || Distance(*a, *b) > kApartDistance || now - chat.startedAt > kChatTimeout) {
            EndChat(scene, true);
            return;
        }
        // Wait while the player's own conversation is being answered, so it gets the GPU to itself.
        if (!chat.request && now >= chat.turnReadyAt && !Replying()) SubmitChatTurn(scene);
        return;
    }
    if (!ModelReady() || !warmed || !warmups.empty() || IsOpen() || now < nextChatAt) return;
    nextChatAt = now + 1.0; // look for a pair once a second
    std::vector<std::pair<NPC*, NPC*>> pairs;
    for (size_t i = 0; i < scene.npcs.size(); ++i) {
        NPC& a = *scene.npcs[i];
        if (!FreeToChat(a)) continue;
        for (size_t j = i + 1; j < scene.npcs.size(); ++j) {
            NPC& b = *scene.npcs[j];
            if (!FreeToChat(b) || Distance(a, b) > kMeetDistance) continue;
            const auto last = pairChattedAt.find(PairKey(a.GetId(), b.GetId()));
            if (last != pairChattedAt.end() && scene.clock.totalHours - last->second < kPairCooldown) continue;
            pairs.push_back({&a, &b});
        }
    }
    if (pairs.empty()) return;
    auto [a, b] = pairs[size_t(std::rand()) % pairs.size()];
    // Whoever has news speaks first; otherwise the friendlier one.
    Memory news;
    const double hours = scene.clock.totalHours;
    const bool aNews = FindNews(db, told, a->GetId(), b->GetId(), hours, news);
    if (!aNews && (FindNews(db, told, b->GetId(), a->GetId(), hours, news) ||
                   b->GetTraits().personality.friendliness > a->GetTraits().personality.friendliness)) std::swap(a, b);
    StartChat(scene, *a, *b);
}

void Dialogue::StartChat(Scene& scene, NPC& a, NPC& b) {
    chat = Chat{};
    chat.a = a.GetId();
    chat.b = b.GetId();
    chat.startedAt = chat.turnReadyAt = Now();
    chat.hasNews = FindNews(db, told, chat.a, chat.b, scene.clock.totalHours, chat.news);
    NeighbourInput in;
    in.facts = WorldFacts(scene, a);
    in.other = b.GetTraits().name;
    in.otherRole = RoleOf(b.GetTraits());
    for (const auto& m : db.MemoriesAbout(chat.a, chat.b, 3)) in.about.push_back(m.text);
    if (chat.hasNews) in.news = chat.news.text;
    chat.historyA = {{"system", SystemPrompt(scene, a)}, {"user", NeighbourPrompt(in)}};
    chatting = true;
    pairChattedAt[PairKey(chat.a, chat.b)] = scene.clock.totalHours;
    scene.Log(a.GetTraits().name + " starts chatting with " + b.GetTraits().name + (chat.hasNews ? " (has news)" : ""));
}

void Dialogue::SubmitChatTurn(Scene& scene) {
    NPC* a = scene.FindNPC(chat.a);
    NPC* b = scene.FindNPC(chat.b);
    if (!a || !b) { EndChat(scene, false); return; }
    if (chat.turn == 1) {
        NeighbourInput in;
        in.facts = WorldFacts(scene, *b);
        in.other = a->GetTraits().name;
        in.otherRole = RoleOf(a->GetTraits());
        for (const auto& m : db.MemoriesAbout(chat.b, chat.a, 3)) in.about.push_back(m.text);
        in.opening = chat.said[0];
        chat.historyB = {{"system", SystemPrompt(scene, *b)}, {"user", NeighbourPrompt(in)}};
    } else if (chat.turn == 2) {
        chat.historyA.push_back({"user", b->GetTraits().name + ": " + chat.said[1]});
    }
    LlmRequest r;
    r.messages = chat.turn == 1 ? chat.historyB : chat.historyA;
    r.slot = SlotOf(scene, chat.turn == 1 ? chat.b : chat.a); // the speaker's own slot: its persona is already cached
    r.maxTokens = 96;
    r.jsonSchema = kReplySchema;
    r.stop = {"\n\n"};
    chat.raw.clear();
    chat.request = llm.Submit(std::move(r));
}

void Dialogue::OnChatEvent(Scene& scene, const LlmEvent& e) {
    const std::string& speakerId = chat.turn == 1 ? chat.b : chat.a;
    NPC* speaker = scene.FindNPC(speakerId);
    if (!speaker) { EndChat(scene, false); return; }
    const std::string name = speaker->GetTraits().name;
    if (e.kind == LlmEvent::Token) {
        chat.raw += e.text;
        const std::string say = PartialSay(chat.raw);
        if (BreaksCharacter(say)) { scene.Log("Neighbour chat broke character: " + say); EndChat(scene, true); return; }
        if (say.size() >= 12) bubbles[speakerId] = {CleanReply(say, name, false), Now() + 30};
        return;
    }
    chat.request = 0;
    if (e.kind == LlmEvent::Error) { scene.Log("Neighbour chat error: " + e.text); EndChat(scene, true); return; }
    std::string raw;
    NpcAction action;
    if (!ParseReply(chat.raw, raw, action)) { raw = PartialSay(chat.raw); action = {}; }
    const std::string said = CleanReply(raw, name, e.truncated);
    if (said.empty() || BreaksCharacter(said)) { bubbles.erase(speakerId); EndChat(scene, true); return; }
    chat.said[chat.turn] = said;
    chat.actions[chat.turn] = action;
    nlohmann::json j = {{"say", said}, {"action", action.action}, {"target", action.target}, {"amount", action.amount}};
    (chat.turn == 1 ? chat.historyB : chat.historyA).push_back({"assistant", j.dump()});
    bubbles[speakerId] = {said, Now() + 3.5 + .06 * double(said.size())};
    scene.Log(name + " (to " + (chat.turn == 1 ? chat.a : chat.b) + "): " + said);
    if (action.action != "say_only") {
        db.LogAction(scene.clock.totalHours, speakerId, action.action,
                     action.target + (action.amount ? " x" + std::to_string(action.amount) : ""), "said in a chat with a neighbour");
        requestedActions.push_back({speakerId, action});
        if (action.action == "report") {
            // Said out loud: everyone close by overhears it.
            for (const auto& other : scene.npcs) {
                if (other->GetId() == chat.a || other->GetId() == chat.b || other->IsHidden() || Distance(*other, *speaker) > kEarshot) continue;
                Memory m;
                m.npcId = other->GetId();
                m.gameTime = scene.clock.totalHours;
                m.type = MemoryType::Heard;
                m.about = speakerId;
                m.importance = 4;
                m.text = DayLabel(m.gameTime) + ": you overheard " + name + " say \"" + Clip(said, 200) + "\"";
                Remember(std::move(m));
            }
        }
    }
    if (++chat.turn == 3) { EndChat(scene, true); return; }
    chat.turnReadyAt = Now() + .5 + .03 * double(said.size()); // let the bubble be read first
}

void Dialogue::EndChat(Scene& scene, bool remember) {
    if (chat.request) { llm.Cancel(chat.request); chat.request = 0; }
    chatting = false;
    nextChatAt = Now() + kChatPause;
    if (!remember || chat.said[0].empty() || chat.said[1].empty()) return;
    const NPC* a = scene.FindNPC(chat.a);
    const NPC* b = scene.FindNPC(chat.b);
    if (!a || !b) return;
    const std::string nameA = a->GetTraits().name, nameB = b->GetTraits().name;
    const double now = scene.clock.totalHours;
    const std::string day = DayLabel(now);
    const std::string& l0 = chat.said[0], & l1 = chat.said[1], & l2 = chat.said[2];

    Memory ma;
    ma.npcId = chat.a;
    ma.gameTime = now;
    ma.type = MemoryType::Talk;
    ma.about = chat.b;
    ma.importance = 2;
    ma.text = day + ": you chatted with " + nameB + ". You said \"" + Clip(l0, 160) + "\"; " + nameB + " said \"" + Clip(l1, 160) + "\"" +
              (l2.empty() ? "" : "; you said \"" + Clip(l2, 120) + "\"");
    Remember(std::move(ma));

    Memory mb;
    mb.npcId = chat.b;
    mb.gameTime = now;
    mb.about = chat.a;
    if (chat.hasNews) {
        // Gossip: B heard it from A, and it loses a little weight each time it is passed on.
        mb.type = MemoryType::Heard;
        mb.importance = std::max(2, chat.news.importance - 1);
        mb.text = day + ": " + nameA + " told you \"" + Clip(l0, 200) + "\"" + (l2.empty() ? "" : " and \"" + Clip(l2, 140) + "\"") +
                  "; you answered \"" + Clip(l1, 120) + "\"";
        told.insert(chat.b + "|" + std::to_string(chat.news.id));
    } else {
        mb.type = MemoryType::Talk;
        mb.importance = 2;
        mb.text = day + ": you chatted with " + nameA + ". " + nameA + " said \"" + Clip(l0, 160) + "\"; you said \"" + Clip(l1, 160) + "\"";
    }
    Remember(std::move(mb));
    if (!IsOpen()) db.Flush();
    scene.Log("Neighbour chat " + nameA + " / " + nameB + " remembered" + (chat.hasNews ? " (news passed on)" : ""));
}

} // namespace ai
