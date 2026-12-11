#include "ai/Dialogue.h"
#include "ai/Prompt.h"
#include "Vendor/nlohmann/json.hpp"
#include "scene/Scene.h"
#include "NPC/NPC.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

// Villagers talking to each other. Two neighbours standing (or sitting) close together, neither walking,
// start a chat: A opens, B answers, A closes. Anyone who stops close by before the close joins in and
// answers in turn (at most four), so a group at the plaza talks one line at a time. Each line is a normal villager reply (same persona
// prompt, same JSON) streamed into a speech bubble, spoken to one neighbour: A talks to B, everyone after
// answers whoever spoke last, and the prompt names the others as listening (the small model was only
// trained on two-villager chats, so a group turn is shown to it in that same shape). A brings up the most important thing on its mind from
// the last three days; B keeps it as a "heard" memory and may pass it on later, a little less important
// each time. With no news the opener brings up something smaller from its own day, so the chat has a
// subject. A chat stays short: at most two answers before the opener closes, sooner when an answer is
// just a few words. A "report" said within earshot is overheard by everyone close by.
namespace ai {

static constexpr float kMeetDistance = 3.5f;   // metres between two villagers for a chat to start
static constexpr float kApartDistance = 5.0f;  // a chat ends when they drift further apart
static constexpr float kEarshot = 10.0f;       // who overhears a report
static constexpr double kPairCooldown = 3.0;   // game hours before the same two chat again
static constexpr double kChatPause = 8.0;      // real seconds between two chats anywhere in the village
static constexpr double kChatTimeout = 30.0;   // real seconds; a chat that takes longer is dropped
static constexpr double kNewsWindow = 72.0;    // game hours: how old news may be
static constexpr int kNewsImportance = 3;      // the least important memory worth passing on
static constexpr size_t kMaxMembers = 4;       // people in one chat
static constexpr int kTopicImportance = 2;     // something smaller from the opener's own day, when it has no news
static constexpr double kTopicWindow = 24.0;   // game hours: how old such a topic may be
static constexpr size_t kMaxAnswers = 2;       // answers before the opener closes (the rest of a group listens)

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
static bool FreeToChat(const NPC& npc) { return !npc.IsHidden() && !npc.OnErrand() && npc.GetCurrentState() != CharacterState::Walking; }

// Memories that make nothing to tell: the villager's own words when it walked up to the traveller (it
// would just say them again) and earlier chats with neighbours.
static bool WorthTelling(const Memory& m) {
    return m.text.find("walked up to the traveller") == std::string::npos && m.text.find("you chatted with") == std::string::npos;
}

// The most important recent thing `teller` could pass on to `listener`, if any. Smaller things from the
// teller's own day with minImportance kTopicImportance and window kTopicWindow.
static bool FindNews(VillageDB& db, const std::set<std::string>& told, const std::string& teller, const std::string& listener,
                     double now, Memory& out, int minImportance = kNewsImportance, double window = kNewsWindow) {
    for (auto& m : db.Notable(teller, now - window, minImportance, 16)) {
        if (m.about == listener || !WorthTelling(m) || told.count(listener + "|" + std::to_string(m.id))) continue;
        if (minImportance < kNewsImportance && m.type == MemoryType::Heard) continue; // old gossip, already faded
        out = std::move(m);
        return true;
    }
    return false;
}

std::string Dialogue::ChatPartner(const std::string& id) const {
    if (!chatting || !chat.Has(id)) return "";
    // Everyone faces whoever is speaking; the speaker faces the one it answers.
    const std::string& speaker = chat.Speaker();
    if (speaker != id) return speaker;
    return chat.Addressee(id);
}

static std::string NameOf(Scene& scene, const std::string& id) {
    const NPC* n = scene.FindNPC(id);
    return n ? n->GetTraits().name : std::string("Someone");
}

// The model sometimes writes a line as someone else ("Edda: ...") or starts with its own name. Drop that label.
static std::string DropSpeakerLabel(Scene& scene, const std::vector<std::string>& members, std::string said) {
    for (const auto& id : members) {
        const std::string label = NameOf(scene, id) + ":";
        if (said.rfind(label, 0) == 0) {
            said.erase(0, label.size());
            said.erase(0, said.find_first_not_of(" \t\""));
            break;
        }
    }
    return said;
}

// Who a memory is about, as the speaker would say it: "the traveller", "Wren", or "".
static std::string SubjectName(Scene& scene, const std::string& about) {
    if (about == "player") return "the traveller";
    if (about.empty()) return "";
    const NPC* n = scene.FindNPC(about);
    return n ? n->GetTraits().name : "";
}

// A line that says next to nothing ("All right.", "Good enough for me."): the subject is spent.
static bool Filler(const std::string& said) {
    if (said.find('?') != std::string::npos) return false;
    int words = 0;
    bool inWord = false;
    for (const char c : said) {
        const bool letter = std::isalnum(static_cast<unsigned char>(c)) || c == '\'';
        words += letter && !inWord;
        inWord = letter;
    }
    return words < 5;
}

static std::string Names(Scene& scene, const std::vector<std::string>& ids, const std::string& except,
                         const std::string& except2 = "") {
    std::vector<std::string> names;
    for (const auto& id : ids) if (id != except && id != except2) if (const NPC* n = scene.FindNPC(id)) names.push_back(n->GetTraits().name);
    std::string s;
    for (size_t i = 0; i < names.size(); ++i) s += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
    return s;
}

void Dialogue::UpdateChatter(Scene& scene) {
    const double now = Now();
    for (auto it = bubbles.begin(); it != bubbles.end();) it = it->second.until < now ? bubbles.erase(it) : std::next(it);
    if (chatting) {
        const NPC* opener = scene.FindNPC(chat.members[0]);
        bool apart = !opener || opener->IsHidden() || now - chat.startedAt > kChatTimeout;
        for (const auto& id : chat.members) {
            const NPC* m = scene.FindNPC(id);
            if (!m || m->IsHidden() || (opener && Distance(*m, *opener) > kApartDistance)) apart = true;
        }
        if (apart) { EndChat(scene, true); return; }
        // Someone who stops close by joins in before the close.
        if (chat.members.size() < kMaxMembers && !chat.Closing() && now >= nextChatAt) {
            nextChatAt = now + 1.0;
            for (auto& npc : scene.npcs) {
                if (chat.Has(npc->GetId()) || !FreeToChat(*npc)) continue;
                bool near = false;
                for (const auto& id : chat.members)
                    if (const NPC* m = scene.FindNPC(id)) near |= Distance(*npc, *m) <= kMeetDistance;
                if (near) { JoinChat(scene, *npc); break; }
            }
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
    chat.members = {a.GetId(), b.GetId()};
    chat.joinedAt = {{a.GetId(), 0}, {b.GetId(), 0}};
    chat.startedAt = chat.turnReadyAt = Now();
    chat.passOn = FindNews(db, told, a.GetId(), b.GetId(), scene.clock.totalHours, chat.news);
    chat.hasNews = chat.passOn ||
                   FindNews(db, told, a.GetId(), b.GetId(), scene.clock.totalHours, chat.news, kTopicImportance, kTopicWindow);
    NeighbourInput in;
    in.facts = WorldFacts(scene, a);
    in.other = b.GetTraits().name;
    in.otherRole = RoleOf(b.GetTraits());
    for (const auto& m : db.MemoriesAbout(a.GetId(), b.GetId(), 3)) in.about.push_back(m.text);
    if (chat.hasNews) in.news = chat.news.text;
    chat.openerPrompt = {{"system", SystemPrompt(scene, a)}, {"user", NeighbourPrompt(in)}};
    chatting = true;
    pairChattedAt[PairKey(a.GetId(), b.GetId())] = scene.clock.totalHours;
    scene.Log(a.GetTraits().name + " starts chatting with " + b.GetTraits().name +
              (chat.passOn ? " (has news)" : chat.hasNews ? " (has something to talk about)" : ""));
}

void Dialogue::JoinChat(Scene& scene, NPC& npc) {
    chat.members.push_back(npc.GetId());
    chat.joinedAt[npc.GetId()] = chat.lines.size();
    for (const auto& id : chat.members) if (id != npc.GetId()) pairChattedAt[PairKey(id, npc.GetId())] = scene.clock.totalHours;
    scene.Log(npc.GetTraits().name + " joins the chat with " + Names(scene, chat.members, npc.GetId()));
}

void Dialogue::SubmitChatTurn(Scene& scene) {
    const std::string speakerId = chat.Speaker();
    NPC* speaker = scene.FindNPC(speakerId);
    if (!speaker) { EndChat(scene, false); return; }
    std::vector<ChatMessage> messages;
    if (speakerId == chat.members[0] && chat.members.size() == 2) {
        // Just the two of them: the opener's own prompt, kept as sent so its cache slot is reused.
        messages = chat.openerPrompt;
        if (chat.Closing()) {
            nlohmann::json j = {{"say", chat.lines[0].second}, {"action", "say_only"}, {"target", ""}, {"amount", 0}};
            messages.push_back({"assistant", j.dump()});
            messages.push_back({"user", NameOf(scene, chat.lines.back().first) + ": " + chat.lines.back().second});
        }
    } else {
        // One neighbour addressed (whoever spoke last), the rest listening, earlier lines as context.
        const std::string toId = chat.Addressee(speakerId);
        const NPC* to = scene.FindNPC(toId);
        NeighbourInput in;
        in.facts = WorldFacts(scene, *speaker);
        in.other = NameOf(scene, toId);
        in.otherRole = to ? RoleOf(to->GetTraits()) : "a neighbour";
        in.listening = Names(scene, chat.members, speakerId, toId);
        for (const auto& m : db.MemoriesAbout(speakerId, toId, 3)) in.about.push_back(m.text);
        if (chat.lines.empty() && chat.hasNews) in.news = chat.news.text; // the opener, when someone joined before it spoke
        in.closing = chat.Closing();
        // What the speaker heard: from the line before it walked up (it caught the end of that one).
        const auto joined = chat.joinedAt.find(speakerId);
        size_t from = joined == chat.joinedAt.end() || joined->second == 0 ? 0 : joined->second - 1;
        size_t answered = chat.lines.size();
        if (!chat.lines.empty() && chat.lines.back().first == toId) answered = chat.lines.size() - 1;
        for (size_t i = from; i < answered; ++i) {
            const auto& [id, said] = chat.lines[i];
            in.heard.push_back((id == speakerId ? std::string("You") : NameOf(scene, id)) + ": " + said);
        }
        if (answered < chat.lines.size()) in.opening = chat.lines.back().second;
        // What the speaker knows about whoever the news is about, so its answer can add something real.
        if (chat.hasNews && speakerId != chat.members[0] && chat.news.about != speakerId && chat.news.about != toId) {
            in.topicName = SubjectName(scene, chat.news.about);
            if (!in.topicName.empty())
                for (const auto& m : db.MemoriesAbout(speakerId, chat.news.about, 2)) in.topicMemories.push_back(m.text);
        }
        messages = {{"system", SystemPrompt(scene, *speaker)}, {"user", NeighbourPrompt(in)}};
    }
    LlmRequest r;
    r.messages = std::move(messages);
    r.slot = SlotOf(scene, speakerId); // the speaker's own slot: its persona is already cached
    r.maxTokens = 96;
    r.jsonSchema = kReplySchema;
    r.stop = {"\n\n"};
    chat.raw.clear();
    chat.request = SubmitLogged(scene, speakerId, "neighbour chat", std::move(r));
}

void Dialogue::OnChatEvent(Scene& scene, const LlmEvent& e) {
    const std::string speakerId = chat.Speaker();
    NPC* speaker = scene.FindNPC(speakerId);
    if (!speaker) { EndChat(scene, false); return; }
    const std::string name = speaker->GetTraits().name;
    if (e.kind == LlmEvent::Token) {
        chat.raw += e.text;
        const std::string say = DropSpeakerLabel(scene, chat.members, PartialSay(chat.raw));
        if (BreaksCharacter(say)) { scene.Log("Neighbour chat broke character: " + say); EndChat(scene, true); return; }
        if (say.size() >= 12) bubbles[speakerId] = {CleanReply(say, name, false), Now() + 30};
        return;
    }
    chat.request = 0;
    if (e.kind == LlmEvent::Error) { scene.Log("Neighbour chat error: " + e.text); EndChat(scene, true); return; }
    std::string raw;
    NpcAction action;
    if (!ParseReply(chat.raw, raw, action)) { raw = PartialSay(chat.raw); action = {}; }
    const std::string said = DropSpeakerLabel(scene, chat.members, CleanReply(raw, name, e.truncated));
    if (said.empty() || BreaksCharacter(said)) { bubbles.erase(speakerId); EndChat(scene, true); return; }
    const std::string toId = chat.Addressee(speakerId);
    chat.lines.push_back({speakerId, said});
    bubbles[speakerId] = {said, Now() + 3.5 + .06 * double(said.size())};
    const std::string listening = Names(scene, chat.members, speakerId, toId);
    scene.Log(name + " (to " + NameOf(scene, toId) + (listening.empty() ? "" : ", " + listening + " listening") + "): " + said);
    if (action.action != "say_only") {
        db.LogAction(scene.clock.totalHours, speakerId, action.action,
                     action.target + (action.amount ? " x" + std::to_string(action.amount) : ""), "said in a chat with a neighbour");
        requestedActions.push_back({speakerId, action, toId});
        if (action.action == "report") {
            // Said out loud: everyone close by overhears it.
            for (const auto& other : scene.npcs) {
                if (chat.Has(other->GetId()) || other->IsHidden() || Distance(*other, *speaker) > kEarshot) continue;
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
    if (chat.Closing()) { EndChat(scene, true); return; }
    ++chat.turn;
    // Keep it short: after two answers, or an answer that says next to nothing, the opener closes.
    if (chat.lines.size() - 1 >= kMaxAnswers || (speakerId != chat.members[0] && Filler(said))) chat.turn = int(chat.members.size());
    chat.turnReadyAt = Now() + .5 + .03 * double(said.size()); // let the bubble be read first
}

void Dialogue::LeaveChat(Scene& scene, const std::string& id) {
    if (!chatting || !chat.Has(id)) return;
    if (chat.members.size() <= 2 || chat.members[0] == id) { EndChat(scene, true); return; }
    if (chat.Speaker() == id && chat.request) { llm.Cancel(chat.request); chat.request = 0; chat.raw.clear(); }
    const auto it = std::find(chat.members.begin(), chat.members.end(), id);
    if (int(it - chat.members.begin()) < chat.turn) --chat.turn; // the others keep their place in the order
    chat.members.erase(it);
    bubbles.erase(id);
}

void Dialogue::EndChat(Scene& scene, bool remember) {
    if (chat.request) { llm.Cancel(chat.request); chat.request = 0; }
    chatting = false;
    nextChatAt = Now() + kChatPause;
    if (!remember || chat.lines.size() < 2) return;
    const double now = scene.clock.totalHours;
    const std::string day = DayLabel(now);
    const NPC* opener = scene.FindNPC(chat.members[0]);
    if (!opener) return;
    const std::string openerName = opener->GetTraits().name;
    // Each member remembers the chat; with news, the listeners keep it as something they heard.
    for (const auto& id : chat.members) {
        Memory m;
        m.npcId = id;
        m.gameTime = now;
        m.about = id == chat.members[0] ? chat.members[1] : chat.members[0];
        std::string transcript;
        size_t shown = 0;
        for (const auto& [who, said] : chat.lines) {
            if (shown++ == 4) break;
            const NPC* n = scene.FindNPC(who);
            transcript += std::string(transcript.empty() ? "" : "; ") + (who == id ? "you" : n ? n->GetTraits().name : "someone") +
                          " said \"" + Clip(said, 140) + "\"";
        }
        const auto joined = chat.joinedAt.find(id);
        const bool present = id != chat.members[0] && (joined == chat.joinedAt.end() || joined->second == 0);
        const bool heardNews = chat.passOn && present;
        if (chat.hasNews && present) told.insert(id + "|" + std::to_string(chat.news.id)); // not brought up to them again
        m.type = heardNews ? MemoryType::Heard : MemoryType::Talk;
        m.importance = heardNews ? std::max(2, chat.news.importance - 1) : 2;
        m.text = day + ": you chatted with " + Names(scene, chat.members, id) + ". " + transcript;
        if (heardNews) told.insert(id + "|" + std::to_string(chat.news.id));
        Remember(std::move(m));
    }
    if (!IsOpen()) db.Flush();
    scene.Log("Chat led by " + openerName + " with " + Names(scene, chat.members, chat.members[0]) + " remembered" +
              (chat.passOn ? " (news passed on)" : ""));
}

} // namespace ai
