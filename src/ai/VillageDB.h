#pragma once
#include <string>
#include <vector>

struct sqlite3;
struct NPCTraits;

// The village's long-term mind: one SQLite file (saves/village.db, WAL mode).
// Tables: npcs, npc_state, memories (+ memories_fts, an FTS5 index over the text),
// world_facts, inventory, actions_log. See docs/llm-villagers.md.
//
// Main thread only. Writes are queued and land in one transaction on Flush()
// (the scene flushes once per game hour and when a conversation ends).
namespace ai {

enum class MemoryType { Talk, Saw, Heard, Did };
const char* MemoryTypeName(MemoryType type);

struct Memory {
    long long id = 0;
    std::string npcId;
    double gameTime = 0;      // game hours since Day 1, 00:00
    MemoryType type = MemoryType::Talk;
    std::string text;
    int importance = 2;       // 1 small talk .. 5 life-changing
    std::string about;        // "player", another npc id, or ""
    float score = 0;          // Recall(): how well it fits (relevance + importance + recency)
    bool matched = false;     // Recall(): its words or its meaning matched the query
    float similarity = 0;     // Recall(): cosine similarity to the query's vector (0 when either has none)
    std::vector<float> embedding; // unit-length sentence vector (all-MiniLM-L6-v2, 384 floats); may be empty
};

struct NPCStateRow {
    std::string npcId;
    int money = 0;
    float hunger = 0, mood = .5f;         // 0..1
    std::string location, currentAction;
    float relationshipToPlayer = 0;       // -1..1
};

class VillageDB {
public:
    VillageDB() = default;
    ~VillageDB();
    VillageDB(const VillageDB&) = delete;
    VillageDB& operator=(const VillageDB&) = delete;

    bool Open(const std::string& path, std::string& error);
    void Close();
    bool IsOpen() const { return db != nullptr; }
    const std::string& LastError() const { return lastError; }

    // Insert or refresh a villager's fixed identity (from its persona). Keeps existing state rows.
    void UpsertNPC(const std::string& id, const NPCTraits& traits);
    // Read state (relationship etc.). Returns false if the villager has no row yet.
    bool LoadState(const std::string& npcId, NPCStateRow& out);

    // Queued writes.
    void AddMemory(Memory memory);
    void SaveState(const NPCStateRow& state);
    void SetFact(const std::string& key, const std::string& value, double gameTime);
    void SetInventory(const std::string& owner, const std::string& item, int qty);
    void LogAction(double gameTime, const std::string& npcId, const std::string& action,
                   const std::string& target, const std::string& result);
    void SetEmbedding(long long memoryId, std::vector<float> embedding); // fills in a saved memory's vector
    bool Flush();                 // writes everything queued in one transaction
    size_t Pending() const;

    // Reads (flushed data only).
    std::vector<Memory> RecentTalks(const std::string& npcId, int count);
    // The latest memories a villager has about someone (another npc id or "player"), oldest first.
    std::vector<Memory> MemoriesAbout(const std::string& npcId, const std::string& about, int count);
    // A villager's most important memories since `sinceHours`, most important (then newest) first: news worth passing on.
    std::vector<Memory> Notable(const std::string& npcId, double sinceHours, int minImportance, int count);
    // Memories that best fit `query`: FTS5 keyword match (bm25) and, when `queryEmbedding` is given,
    // cosine similarity of meaning, mixed with importance and recency.
    // Ids in `exclude` are skipped (e.g. talks already in the prompt).
    std::vector<Memory> Recall(const std::string& npcId, const std::string& query, int count,
                               double nowHours, const std::vector<long long>& exclude = {},
                               const std::vector<float>* queryEmbedding = nullptr);
    // Saved memories that have no vector yet (oldest first), to embed in the background.
    std::vector<Memory> MissingEmbeddings(int limit);
    // Vectors from another model don't compare: when the embedding model changes, forget the old ones.
    void UseEmbeddingModel(const std::string& modelName);
    std::string GetFact(const std::string& key);
    int MemoryCount(const std::string& npcId);
    // Forget everything (new game): memories, states, facts, inventory, log.
    bool ResetMemories();

private:
    bool Exec(const char* sql);
    sqlite3* db = nullptr;
    std::string lastError;
    std::vector<Memory> pendingMemories;
    std::vector<NPCStateRow> pendingStates;
    struct Fact { std::string key, value; double time; };
    std::vector<Fact> pendingFacts;
    struct Item { std::string owner, item; int qty; };
    std::vector<Item> pendingItems;
    struct ActionRow { double time; std::string npc, action, target, result; };
    std::vector<ActionRow> pendingActions;
    std::vector<std::pair<long long, std::vector<float>>> pendingEmbeddings;
};

// Cosine similarity of two unit-length vectors (0 if their sizes differ).
float Cosine(const std::vector<float>& a, const std::vector<float>& b);

// Words worth searching for: lower-case, 3+ letters, no stop words, as an FTS5 OR query ("" if none).
std::string KeywordQuery(const std::string& text);

} // namespace ai
