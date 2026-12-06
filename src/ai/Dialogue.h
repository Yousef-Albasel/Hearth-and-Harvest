#pragma once
#include "ai/LlmClient.h"
#include "ai/Prompt.h"
#include "ai/VillageDB.h"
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
    void Close(Scene& scene);
    bool Send(Scene& scene, const std::string& text); // false while a reply is still coming
    bool Replying() const { return request != 0 || queryRequest != 0; }

    const std::vector<ChatLine>& Lines() const { return lines; }
    std::string ModelStatus() const;    // "Ready (GPU, loaded in 4 s)", "Loading the language model..."
    bool ModelReady() const { return llm.GetStatus() == LlmClient::Status::Ready; }
    const std::string& LastTiming() const { return lastTiming; } // "first word 0.31 s, 42 tok/s"

    // The pieces of the prompt, public so the editor and tests can show them.
    std::string SystemPrompt(const Scene& scene, const NPC& npc) const;
    std::string WorldFacts(const Scene& scene, const NPC& npc) const;

    // Tier 2: actions villagers agreed to in conversation, oldest first, for the game to carry out.
    struct RequestedAction { std::string npcId; NpcAction action; };
    std::vector<RequestedAction> requestedActions;

    VillageDB db;
    LlmClient llm;
    LlmClient embedder;                 // second, small server: all-MiniLM-L6-v2 sentence vectors for recall
    bool EmbedderReady() const { return embedder.GetStatus() == LlmClient::Status::Ready; }

private:
    void Finish(Scene& scene, bool truncated);
    void Ask(Scene& scene, const std::vector<float>* queryEmbedding); // builds the prompt for pendingPlayerText and submits it
    void PollEmbedder(Scene& scene);
    void SubmitReply(Scene& scene, float temperature); // sends history; temperature < 0: config default
    void SaveHour(Scene& scene);
    int SlotOf(const Scene& scene, const std::string& id) const;

    std::string npcId;                  // who the player is talking to ("" = no conversation)
    std::vector<ChatLine> lines;        // shown in the chat box
    std::vector<ChatMessage> history;   // sent to the model (exactly as sent, so the KV cache is reused)
    std::vector<long long> shownMemories;
    std::string pendingPlayerText, reply;
    std::string pendingQuery;           // the player's words plus the names their role words point to (recall)
    int request = 0;
    bool retried = false;               // this reply already broke character once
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
