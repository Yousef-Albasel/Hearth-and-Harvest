#pragma once
#include "ai/LlmClient.h"
#include "ai/Prompt.h"
#include "ai/VillageDB.h"
#include <algorithm>
#include <chrono>
#include <map>
#include <set>
#include <string>
#include <vector>

class Scene;
class NPC;

// Tier 1: talk to a villager. Builds the prompt (persona + memories + live world facts),
// streams the reply from the local model, and remembers each exchange in village.db.
// Game-thread only; the model runs on LlmClient's worker. No ImGui here (see ui/GameHUD).
namespace ai {

struct ChatLine {
    bool fromPlayer = false;
    std::string text;
};

class Dialogue {
public:
    ~Dialogue() { Shutdown(); }
    void Init(Scene& scene);           // opens saves/village.db, seeds the villagers, starts the model server
    void Shutdown();
    void Update(Scene& scene);         // polls the model, flushes the database once per game hour

    bool IsOpen() const { return !npcId.empty(); }
    const std::string& TalkingTo() const { return npcId; }
    std::string PartnerName(const Scene& scene) const;
    void Open(Scene& scene, NPC& npc);
    // The villager walked up to the player and speaks first; prompt: ApproachPrompt (src/scene/Quests.cpp).
    void OpenApproach(Scene& scene, NPC& npc, const std::string& prompt);
    void AddNote(const std::string& text) { lines.push_back({false, text}); } // "(You hand over 3 crops.)"
    // Something that just happened, for the villager's next prompt (it is not shown): "The traveller just agreed to...".
    void TellVillager(const std::string& text) { if (IsOpen()) toldVillager += (toldVillager.empty() ? "" : " ") + text; }
    // What the game did about the talk ("Godric gives you 4 pumpkin seeds"): shown in the chat box, and
    // told to the villager with the player's next line, so the next reply matches what happened.
    void Outcome(const std::string& npcId, const std::string& shown, const std::string& forVillager);
    void RememberDeed(Scene& scene, const std::string& npcId, const std::string& what, int importance); // "the traveller brought you 3 crops"
    void Close(Scene& scene);
    bool Send(Scene& scene, const std::string& text); // false while a reply is still coming
    bool Replying() const { return request != 0 || queryRequest != 0 || intentRequest != 0; }

    const std::vector<ChatLine>& Lines() const { return lines; }
    const std::vector<ChatMessage>& History() const { return history; } // the messages the model gets (village-shot "prompt")
    std::string ModelStatus() const;    // "Ready (GPU, loaded in 4 s)", "Loading the language model..."
    bool ModelReady() const { return llm.GetStatus() == LlmClient::Status::Ready; }
    const std::string& LastTiming() const { return lastTiming; } // "first word 0.31 s, 42 tok/s"
    double lastUpdateMs = 0;            // main-thread time the last Update took (village-shot perf)
    bool LlmBusy() const { return Replying() || chatting || !warmups.empty(); } // the model is generating something

    // Debug (F8 in a conversation): every request sent to a villager's model, exactly as sent, and the
    // raw text that came back. Newest last; the oldest are dropped past kPromptLogSize.
    struct PromptRecord {
        std::string npcId, kind;        // kind: "talk", "talk (retry)", "neighbour chat"
        std::string when;               // game clock when it was sent ("Day 4, 12:35")
        std::vector<ChatMessage> messages;
        int request = 0, slot = -1, maxTokens = -1;
        float temperature = -1;         // <0: config default
        std::vector<std::string> stop;
        bool jsonSchema = false;
        std::string reply;              // raw model output so far
        std::string status = "waiting"; // waiting, streaming, done, cut off at max tokens, error: ...
    };
    static constexpr size_t kPromptLogSize = 80;
    const std::vector<PromptRecord>& PromptLog() const { return promptLog; }

    // The pieces of the prompt, public so the editor and tests can show them.
    std::string SystemPrompt(const Scene& scene, const NPC& npc) const;
    std::string WorldFacts(const Scene& scene, const NPC& npc) const;

    // Tier 2: actions villagers agreed to in conversation, oldest first, for the game to carry out.
    // other: the neighbour it was said to in a chat ("" = the player); said: the player's words.
    struct RequestedAction { std::string npcId; NpcAction action; std::string other, said; };
    static constexpr float kIgnoreBelow = -.35f; // liking at or below this: requests are refused
    std::vector<RequestedAction> requestedActions;

    // Villagers talking to each other (src/ai/Chatter.cpp): two idle neighbours close together trade
    // three short lines (A, B, A) shown as speech bubbles; news A passes on becomes a "heard" memory for B.
    struct Bubble { std::string text; double until = 0; }; // until: real seconds (steady clock)
    const std::map<std::string, Bubble>& Bubbles() const { return bubbles; }
    static double Now();
    // Where villagers' memories live. Test tools point this at a scratch file before Scene::Init.
    static inline std::string databasePath = "../saves/village.db";
    std::string ChatPartner(const std::string& id) const; // the neighbour this villager is chatting with, or ""
    void LeaveChat(Scene& scene, const std::string& id);   // a villager with an errand walks off (a pair ends the chat)

    // For the rest of the game (src/scene/VillageEvents.cpp): how a villager feels about the player,
    // -1..1 (saved with the villager's state), deeds that change it, and a speech bubble for a line
    // the game says without the model (a grumble, a greeting, "Stop, thief!").
    float Relationship(const std::string& id) const { const auto it = relationship.find(id); return it == relationship.end() ? 0.0f : it->second; }
    void AdjustRelationship(const std::string& id, float delta);
    void SetRelationship(const std::string& id, float value) { AdjustRelationship(id, value - Relationship(id)); }
    void WriteState(Scene& scene) { SaveHour(scene); } // villagers' coins, goods and liking into village.db now (Save game)
    void ShowBubble(const std::string& id, const std::string& text, double seconds) { bubbles[id] = {text, Now() + seconds}; }

    VillageDB db;
    LlmClient llm;
    LlmClient embedder;                 // second, small server: all-MiniLM-L6-v2 sentence vectors for recall
    bool EmbedderReady() const { return embedder.GetStatus() == LlmClient::Status::Ready; }

private:
    void Finish(Scene& scene, bool truncated);
    void MatchWords(const std::string& said, NpcAction& action) const;
    void Ask(Scene& scene, const std::vector<float>* queryEmbedding); // builds the prompt for pendingPlayerText and submits it
    void Recall(Scene& scene);          // after the player's line is settled: embed it for recall, then Ask
    void IntentHeard(Scene& scene, const std::string& raw); // the model sorted the player's words about a request
    void SpeakFirst(Scene& scene, const std::string& prompt); // the villager opens the talk (OpenApproach, a hand-in)
    void PollEmbedder(Scene& scene);
    void SubmitReply(Scene& scene, float temperature); // sends history; temperature < 0: config default
    int SubmitLogged(Scene& scene, const std::string& npcId, const std::string& kind, LlmRequest r); // llm.Submit + PromptLog
    void LogEvent(const LlmEvent& e);   // a reply's tokens and end into PromptLog
    void SaveHour(Scene& scene);
    int SlotOf(const Scene& scene, const std::string& id) const;
    void Remember(Memory m);            // saves a memory, with its sentence vector when the embedder is up

    // A chat between two to four neighbours. members[0] opens and closes; the others answer in the order
    // they joined (someone walking up may join before the close). One line at a time, each spoken to one
    // neighbour: the opener talks to members[1], everyone after answers whoever spoke last.
    struct Chat {
        std::vector<std::string> members;
        std::map<std::string, size_t> joinedAt; // member -> lines already said when they walked up
        std::vector<std::pair<std::string, std::string>> lines; // speaker id, words
        int turn = 0;                   // 0: members[0] opens, 1..n-1: the others, n: members[0] closes
        int request = 0;
        std::string raw;
        double startedAt = 0, turnReadyAt = 0;
        // What the opener brings up: news (important, passed on as something heard) or a smaller topic
        // from its own day (talked about, not passed on). hasNews: either one; passOn: it is news.
        Memory news; bool hasNews = false, passOn = false;
        std::vector<ChatMessage> openerPrompt; // members[0]'s system and first message, reused for its closing line
        const std::string& Speaker() const { return turn < int(members.size()) ? members[size_t(turn)] : members[0]; }
        bool Closing() const { return turn >= int(members.size()); }
        bool Has(const std::string& id) const { return std::find(members.begin(), members.end(), id) != members.end(); }
        // Who `id` speaks to on its turn: the last one still here who spoke before it, else the first other member.
        std::string Addressee(const std::string& id) const {
            for (auto it = lines.rbegin(); it != lines.rend(); ++it)
                if (it->first != id && Has(it->first)) return it->first;
            for (const auto& m : members) if (m != id) return m;
            return "";
        }
    };
    void UpdateChatter(Scene& scene);
    void StartChat(Scene& scene, NPC& a, NPC& b);
    void JoinChat(Scene& scene, NPC& npc);
    void SubmitChatTurn(Scene& scene);
    void OnChatEvent(Scene& scene, const LlmEvent& e);
    void EndChat(Scene& scene, bool completed);
    Chat chat;
    bool chatting = false;
    double nextChatAt = 0;              // real seconds
    std::map<std::string, double> pairChattedAt; // "a|b" (sorted) -> game hours
    std::set<std::string> told;         // "listener|memory id": news already passed to that villager
    std::map<std::string, Bubble> bubbles;

    std::string npcId;                  // who the player is talking to ("" = no conversation)
    std::vector<ChatLine> lines;        // shown in the chat box
    std::vector<ChatMessage> history;   // sent to the model (exactly as sent, so the KV cache is reused)
    std::vector<long long> shownMemories;
    std::string pendingPlayerText, reply;
    std::string happened;               // Outcome text for the villager, sent with the player's next line
    std::string pendingQuery;           // the player's words plus the names their role words point to (recall)
    int request = 0;
    bool retried = false;               // this reply already broke character once
    bool approaching = false;           // the villager walked up to ask for something (remembered as the ask)
    bool speakingFirst = false;         // the villager is speaking first (no player line to answer)
    int intentRequest = 0;              // the model sorting the player's words about a request (QuestIntentPrompt)
    std::string intentRaw, intentAsked; // its reply so far; the villager's last words before the player's line
    double intentSentAt = 0;
    std::string toldVillager;           // TellVillager notes waiting for the next player line
    bool settledThisTurn = false;       // a request was handed in with this line: no give/sell/buy on top
    int queryRequest = 0;               // embedding of the player's words, needed before recall
    double querySentAt = 0;             // real seconds (glfw-free steady clock)
    std::map<int, Memory> embeddingMemories; // new memories waiting for their vector before they are saved
    std::map<int, long long> backfillIds; // embedding request -> memory saved without a vector
    bool embedderPrepared = false;
    std::set<int> warmups;              // prefill requests that only warm each villager's cache slot
    bool warmed = false;
    std::map<std::string, float> relationship; // -1..1 toward the player, per villager
    long long lastSavedHour = -1;
    std::string lastTiming;
    std::vector<PromptRecord> promptLog;
    int replyFrames = 0;                // game frames while the reply streamed (fps check)
    double replyStarted = 0, lastFrame = 0, worstFrame = 0;
};

// The player's words plus the villager names that role words refer to ("the merchant" -> Godric),
// so recall finds memories that use the name.
std::string ExpandQuery(const Scene& scene, const std::string& text);

// How much an exchange is worth remembering, 1..5, from cheap cues in the player's words.
int ScoreImportance(const std::string& playerText);
// Cleans a model reply for display: drops "Bram:" prefixes, quotes and a dangling half sentence.
std::string CleanReply(const std::string& raw, const std::string& speaker, bool truncated);

} // namespace ai
