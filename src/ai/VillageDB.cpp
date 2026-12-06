#include "VillageDB.h"
#include "NPC/Persona.h"
#include "sqlite/sqlite3.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>
#include <sstream>

namespace ai {

const char* MemoryTypeName(MemoryType type) {
    switch (type) {
    case MemoryType::Talk: return "talk";
    case MemoryType::Saw: return "saw";
    case MemoryType::Heard: return "heard";
    case MemoryType::Did: return "did";
    }
    return "talk";
}
static MemoryType ParseType(const std::string& s) {
    if (s == "saw") return MemoryType::Saw;
    if (s == "heard") return MemoryType::Heard;
    if (s == "did") return MemoryType::Did;
    return MemoryType::Talk;
}

// Small RAII statement helper.
namespace {
struct Stmt {
    sqlite3_stmt* s = nullptr;
    Stmt(sqlite3* db, const char* sql) { sqlite3_prepare_v2(db, sql, -1, &s, nullptr); }
    ~Stmt() { sqlite3_finalize(s); }
    explicit operator bool() const { return s != nullptr; }
    Stmt& Text(int i, const std::string& v) { sqlite3_bind_text(s, i, v.c_str(), int(v.size()), SQLITE_TRANSIENT); return *this; }
    Stmt& Real(int i, double v) { sqlite3_bind_double(s, i, v); return *this; }
    Stmt& Int(int i, long long v) { sqlite3_bind_int64(s, i, v); return *this; }
    Stmt& Floats(int i, const std::vector<float>& v) {
        if (v.empty()) sqlite3_bind_null(s, i);
        else sqlite3_bind_blob(s, i, v.data(), int(v.size() * sizeof(float)), SQLITE_TRANSIENT);
        return *this;
    }
    std::vector<float> ColFloats(int i) const {
        const auto* p = static_cast<const float*>(sqlite3_column_blob(s, i));
        const int bytes = sqlite3_column_bytes(s, i);
        return p ? std::vector<float>(p, p + bytes / sizeof(float)) : std::vector<float>{};
    }
    bool Step() { return sqlite3_step(s) == SQLITE_ROW; }
    bool Run() { const int rc = sqlite3_step(s); sqlite3_reset(s); return rc == SQLITE_DONE || rc == SQLITE_ROW; }
    std::string ColText(int i) const { const auto* t = sqlite3_column_text(s, i); return t ? reinterpret_cast<const char*>(t) : ""; }
    double ColReal(int i) const { return sqlite3_column_double(s, i); }
    long long ColInt(int i) const { return sqlite3_column_int64(s, i); }
};

const char* kSchema = R"SQL(
CREATE TABLE IF NOT EXISTS meta(key TEXT PRIMARY KEY, value TEXT);
CREATE TABLE IF NOT EXISTS npcs(
    id TEXT PRIMARY KEY, name TEXT NOT NULL, role TEXT NOT NULL,
    greed REAL, honesty REAL, friendliness REAL, courage REAL,
    persona TEXT, backstory TEXT, speech TEXT);
CREATE TABLE IF NOT EXISTS npc_state(
    npc_id TEXT PRIMARY KEY REFERENCES npcs(id),
    money INTEGER DEFAULT 0, hunger REAL DEFAULT 0, mood REAL DEFAULT 0.5,
    location TEXT, current_action TEXT,
    relationship_to_player REAL DEFAULT 0);
CREATE TABLE IF NOT EXISTS memories(
    id INTEGER PRIMARY KEY,
    npc_id TEXT NOT NULL,
    game_time REAL NOT NULL,
    type TEXT NOT NULL CHECK(type IN ('talk','saw','heard','did')),
    text TEXT NOT NULL,
    importance INTEGER NOT NULL DEFAULT 2 CHECK(importance BETWEEN 1 AND 5),
    about_npc_id TEXT,
    embedding BLOB);
CREATE INDEX IF NOT EXISTS memories_npc_time ON memories(npc_id, game_time);
CREATE INDEX IF NOT EXISTS memories_npc_importance ON memories(npc_id, importance);
CREATE VIRTUAL TABLE IF NOT EXISTS memories_fts USING fts5(
    text, content='memories', content_rowid='id', tokenize='porter unicode61');
CREATE TRIGGER IF NOT EXISTS memories_ai AFTER INSERT ON memories BEGIN
    INSERT INTO memories_fts(rowid, text) VALUES (new.id, new.text); END;
CREATE TRIGGER IF NOT EXISTS memories_ad AFTER DELETE ON memories BEGIN
    INSERT INTO memories_fts(memories_fts, rowid, text) VALUES ('delete', old.id, old.text); END;
CREATE TRIGGER IF NOT EXISTS memories_au AFTER UPDATE OF text ON memories BEGIN
    INSERT INTO memories_fts(memories_fts, rowid, text) VALUES ('delete', old.id, old.text);
    INSERT INTO memories_fts(rowid, text) VALUES (new.id, new.text); END;
CREATE TABLE IF NOT EXISTS world_facts(key TEXT PRIMARY KEY, value TEXT, updated_at REAL);
CREATE TABLE IF NOT EXISTS inventory(owner_id TEXT, item TEXT, qty INTEGER, PRIMARY KEY(owner_id, item));
CREATE TABLE IF NOT EXISTS actions_log(
    id INTEGER PRIMARY KEY, game_time REAL, npc_id TEXT, action TEXT, target TEXT, result TEXT);
INSERT OR IGNORE INTO meta(key, value) VALUES ('schema_version', '1');
)SQL";
} // namespace

VillageDB::~VillageDB() { Close(); }

bool VillageDB::Exec(const char* sql) {
    char* message = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &message) != SQLITE_OK) {
        lastError = message ? message : "sqlite error";
        sqlite3_free(message);
        return false;
    }
    return true;
}

bool VillageDB::Open(const std::string& path, std::string& error) {
    Close();
    std::error_code ec;
    const auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, ec);
    if (sqlite3_open(path.c_str(), &db) != SQLITE_OK) {
        error = db ? sqlite3_errmsg(db) : "cannot open " + path;
        Close();
        return false;
    }
    sqlite3_busy_timeout(db, 2000);
    if (!Exec("PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; PRAGMA foreign_keys=OFF;") || !Exec(kSchema)) {
        error = lastError;
        Close();
        return false;
    }
    return true;
}

void VillageDB::Close() {
    if (!db) return;
    Flush();
    sqlite3_close(db);
    db = nullptr;
}

void VillageDB::UpsertNPC(const std::string& id, const NPCTraits& t) {
    if (!db) return;
    Stmt s(db, "INSERT INTO npcs(id,name,role,greed,honesty,friendliness,courage,persona,backstory,speech) "
               "VALUES(?,?,?,?,?,?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET name=excluded.name, role=excluded.role, "
               "greed=excluded.greed, honesty=excluded.honesty, friendliness=excluded.friendliness, courage=excluded.courage, "
               "persona=excluded.persona, backstory=excluded.backstory, speech=excluded.speech");
    if (!s) return;
    s.Text(1, id).Text(2, t.name).Text(3, t.role).Real(4, t.personality.greed).Real(5, t.personality.honesty)
     .Real(6, t.personality.friendliness).Real(7, t.personality.courage).Text(8, t.persona).Text(9, t.backstory).Text(10, t.speech);
    s.Run();
    Stmt state(db, "INSERT OR IGNORE INTO npc_state(npc_id, money) VALUES(?, ?)");
    if (state) state.Text(1, id).Int(2, t.money).Run();
}

bool VillageDB::LoadState(const std::string& npcId, NPCStateRow& out) {
    for (auto it = pendingStates.rbegin(); it != pendingStates.rend(); ++it)
        if (it->npcId == npcId) { out = *it; return true; }
    if (!db) return false;
    Stmt s(db, "SELECT money,hunger,mood,location,current_action,relationship_to_player FROM npc_state WHERE npc_id=?");
    if (!s) return false;
    s.Text(1, npcId);
    if (!s.Step()) return false;
    out.npcId = npcId;
    out.money = int(s.ColInt(0)); out.hunger = float(s.ColReal(1)); out.mood = float(s.ColReal(2));
    out.location = s.ColText(3); out.currentAction = s.ColText(4); out.relationshipToPlayer = float(s.ColReal(5));
    return true;
}

void VillageDB::AddMemory(Memory memory) {
    memory.importance = std::clamp(memory.importance, 1, 5);
    pendingMemories.push_back(std::move(memory));
}
void VillageDB::SaveState(const NPCStateRow& state) {
    for (auto& s : pendingStates) if (s.npcId == state.npcId) { s = state; return; }
    pendingStates.push_back(state);
}
void VillageDB::SetFact(const std::string& key, const std::string& value, double gameTime) {
    for (auto& f : pendingFacts) if (f.key == key) { f.value = value; f.time = gameTime; return; }
    pendingFacts.push_back({key, value, gameTime});
}
void VillageDB::SetInventory(const std::string& owner, const std::string& item, int qty) {
    for (auto& i : pendingItems) if (i.owner == owner && i.item == item) { i.qty = qty; return; }
    pendingItems.push_back({owner, item, qty});
}
void VillageDB::LogAction(double gameTime, const std::string& npcId, const std::string& action,
                          const std::string& target, const std::string& result) {
    pendingActions.push_back({gameTime, npcId, action, target, result});
}
size_t VillageDB::Pending() const {
    return pendingMemories.size() + pendingStates.size() + pendingFacts.size() + pendingItems.size() + pendingActions.size() +
           pendingEmbeddings.size();
}

bool VillageDB::Flush() {
    if (!db || Pending() == 0) return true;
    if (!Exec("BEGIN IMMEDIATE")) return false;
    bool ok = true;
    {
        Stmt m(db, "INSERT INTO memories(npc_id,game_time,type,text,importance,about_npc_id,embedding) VALUES(?,?,?,?,?,?,?)");
        for (const auto& x : pendingMemories)
            ok &= m.Text(1, x.npcId).Real(2, x.gameTime).Text(3, MemoryTypeName(x.type)).Text(4, x.text)
                   .Int(5, x.importance).Text(6, x.about).Floats(7, x.embedding).Run();
        Stmt v(db, "UPDATE memories SET embedding=? WHERE id=?");
        for (const auto& x : pendingEmbeddings) ok &= v.Floats(1, x.second).Int(2, x.first).Run();
        Stmt s(db, "INSERT INTO npc_state(npc_id,money,hunger,mood,location,current_action,relationship_to_player) "
                   "VALUES(?,?,?,?,?,?,?) ON CONFLICT(npc_id) DO UPDATE SET money=excluded.money, hunger=excluded.hunger, "
                   "mood=excluded.mood, location=excluded.location, current_action=excluded.current_action, "
                   "relationship_to_player=excluded.relationship_to_player");
        for (const auto& x : pendingStates)
            ok &= s.Text(1, x.npcId).Int(2, x.money).Real(3, x.hunger).Real(4, x.mood).Text(5, x.location)
                   .Text(6, x.currentAction).Real(7, x.relationshipToPlayer).Run();
        Stmt f(db, "INSERT INTO world_facts(key,value,updated_at) VALUES(?,?,?) ON CONFLICT(key) DO UPDATE SET "
                   "value=excluded.value, updated_at=excluded.updated_at");
        for (const auto& x : pendingFacts) ok &= f.Text(1, x.key).Text(2, x.value).Real(3, x.time).Run();
        Stmt i(db, "INSERT INTO inventory(owner_id,item,qty) VALUES(?,?,?) ON CONFLICT(owner_id,item) DO UPDATE SET qty=excluded.qty");
        for (const auto& x : pendingItems) ok &= i.Text(1, x.owner).Text(2, x.item).Int(3, x.qty).Run();
        Stmt a(db, "INSERT INTO actions_log(game_time,npc_id,action,target,result) VALUES(?,?,?,?,?)");
        for (const auto& x : pendingActions)
            ok &= a.Real(1, x.time).Text(2, x.npc).Text(3, x.action).Text(4, x.target).Text(5, x.result).Run();
    }
    if (!ok) { lastError = sqlite3_errmsg(db); Exec("ROLLBACK"); return false; }
    if (!Exec("COMMIT")) { Exec("ROLLBACK"); return false; }
    pendingMemories.clear(); pendingStates.clear(); pendingFacts.clear(); pendingItems.clear(); pendingActions.clear();
    pendingEmbeddings.clear();
    return true;
}

void VillageDB::SetEmbedding(long long memoryId, std::vector<float> embedding) {
    if (memoryId > 0 && !embedding.empty()) pendingEmbeddings.emplace_back(memoryId, std::move(embedding));
}

std::vector<Memory> VillageDB::MissingEmbeddings(int limit) {
    std::vector<Memory> out;
    if (!db) return out;
    Stmt s(db, "SELECT m.id, m.npc_id, m.game_time, m.type, m.text, m.importance, m.about_npc_id FROM memories m "
               "WHERE m.embedding IS NULL ORDER BY m.id LIMIT ?");
    if (!s) return out;
    s.Int(1, limit);
    while (s.Step()) {
        Memory m; m.id = s.ColInt(0); m.npcId = s.ColText(1); m.text = s.ColText(4);
        out.push_back(std::move(m));
    }
    return out;
}

void VillageDB::UseEmbeddingModel(const std::string& modelName) {
    if (!db || modelName.empty()) return;
    Stmt get(db, "SELECT value FROM meta WHERE key='embedding_model'");
    const std::string current = get && get.Step() ? get.ColText(0) : "";
    if (current == modelName) return;
    if (!current.empty()) Exec("UPDATE memories SET embedding=NULL");
    Stmt set(db, "INSERT INTO meta(key,value) VALUES('embedding_model',?) ON CONFLICT(key) DO UPDATE SET value=excluded.value");
    if (set) set.Text(1, modelName).Run();
}

float Cosine(const std::vector<float>& a, const std::vector<float>& b) {
    if (a.empty() || a.size() != b.size()) return 0;
    double dot = 0;
    for (size_t i = 0; i < a.size(); ++i) dot += double(a[i]) * b[i];
    return float(dot); // both unit length
}

static Memory ReadMemory(const Stmt& s) {
    Memory m;
    m.id = s.ColInt(0); m.npcId = s.ColText(1); m.gameTime = s.ColReal(2); m.type = ParseType(s.ColText(3));
    m.text = s.ColText(4); m.importance = int(s.ColInt(5)); m.about = s.ColText(6);
    return m;
}
#define MEMORY_COLUMNS "m.id, m.npc_id, m.game_time, m.type, m.text, m.importance, m.about_npc_id"

std::vector<Memory> VillageDB::RecentTalks(const std::string& npcId, int count) {
    std::vector<Memory> out;
    if (!db || count <= 0) return out;
    Stmt s(db, "SELECT " MEMORY_COLUMNS " FROM memories m WHERE m.npc_id=? AND m.type='talk' AND m.about_npc_id='player' "
               "ORDER BY m.id DESC LIMIT ?");
    if (!s) return out;
    s.Text(1, npcId).Int(2, count);
    while (s.Step()) out.push_back(ReadMemory(s));
    std::reverse(out.begin(), out.end()); // oldest first, like a story
    return out;
}

std::vector<Memory> VillageDB::MemoriesAbout(const std::string& npcId, const std::string& about, int count) {
    std::vector<Memory> out;
    if (!db || count <= 0) return out;
    Stmt s(db, "SELECT " MEMORY_COLUMNS " FROM memories m WHERE m.npc_id=? AND m.about_npc_id=? ORDER BY m.id DESC LIMIT ?");
    if (!s) return out;
    s.Text(1, npcId).Text(2, about).Int(3, count);
    while (s.Step()) out.push_back(ReadMemory(s));
    std::reverse(out.begin(), out.end());
    return out;
}

std::vector<Memory> VillageDB::Notable(const std::string& npcId, double sinceHours, int minImportance, int count) {
    std::vector<Memory> out;
    if (!db || count <= 0) return out;
    Stmt s(db, "SELECT " MEMORY_COLUMNS " FROM memories m WHERE m.npc_id=? AND m.game_time>=? AND m.importance>=? "
               "ORDER BY m.importance DESC, m.id DESC LIMIT ?");
    if (!s) return out;
    s.Text(1, npcId).Real(2, sinceHours).Int(3, minImportance).Int(4, count);
    while (s.Step()) out.push_back(ReadMemory(s));
    return out;
}

std::vector<Memory> VillageDB::Recall(const std::string& npcId, const std::string& query, int count,
                                      double nowHours, const std::vector<long long>& exclude,
                                      const std::vector<float>* queryEmbedding) {
    std::vector<Memory> out;
    if (!db || count <= 0) return out;
    const std::set<long long> skip(exclude.begin(), exclude.end());
    // Meaning: cosine against every vector this villager has (a few hundred 384-float rows: well under a millisecond).
    std::map<long long, float> similarity;
    std::vector<std::pair<float, long long>> bySimilarity;
    if (queryEmbedding && !queryEmbedding->empty()) {
        Stmt s(db, "SELECT id, embedding FROM memories WHERE npc_id=? AND embedding IS NOT NULL");
        if (s) {
            s.Text(1, npcId);
            while (s.Step()) {
                const long long id = s.ColInt(0);
                if (skip.count(id)) continue;
                const float c = Cosine(*queryEmbedding, s.ColFloats(1));
                similarity[id] = c;
                bySimilarity.emplace_back(c, id);
            }
        }
        std::sort(bySimilarity.rbegin(), bySimilarity.rend());
        if (bySimilarity.size() > 20) bySimilarity.resize(20);
    }
    std::map<long long, std::pair<Memory, double>> candidates; // id -> memory, bm25 (0 = no match)
    const auto add = [&](Stmt& s, bool hasRank) {
        while (s.Step()) {
            Memory m = ReadMemory(s);
            if (skip.count(m.id)) continue;
            const double rank = hasRank ? s.ColReal(7) : 0.0;
            auto it = candidates.find(m.id);
            if (it == candidates.end()) candidates.emplace(m.id, std::make_pair(std::move(m), rank));
            else if (hasRank) it->second.second = rank;
        }
    };
    const std::string match = KeywordQuery(query);
    if (!match.empty()) {
        Stmt s(db, "SELECT " MEMORY_COLUMNS ", bm25(memories_fts) FROM memories_fts JOIN memories m ON m.id = memories_fts.rowid "
                   "WHERE memories_fts MATCH ? AND m.npc_id = ? ORDER BY bm25(memories_fts) LIMIT 40");
        if (s) { s.Text(1, match).Text(2, npcId); add(s, true); }
    }
    {
        Stmt s(db, "SELECT " MEMORY_COLUMNS " FROM memories m WHERE m.npc_id=? ORDER BY m.importance DESC, m.game_time DESC LIMIT 20");
        if (s) { s.Text(1, npcId); add(s, false); }
    }
    {
        Stmt s(db, "SELECT " MEMORY_COLUMNS " FROM memories m WHERE m.npc_id=? ORDER BY m.game_time DESC, m.id DESC LIMIT 20");
        if (s) { s.Text(1, npcId); add(s, false); }
    }
    if (!bySimilarity.empty()) {
        Stmt s(db, "SELECT " MEMORY_COLUMNS " FROM memories m WHERE m.id=?");
        for (const auto& [c, id] : bySimilarity) {
            if (candidates.count(id) || !s) continue;
            s.Int(1, id);
            add(s, false);
            sqlite3_reset(s.s);
        }
    }
    double best = 0; // bm25 is negative; more negative = better
    for (const auto& c : candidates) best = std::min(best, c.second.second);
    for (auto& c : candidates) {
        Memory& m = c.second.first;
        const double relevance = best < 0 ? c.second.second / best : 0.0;           // 0..1
        const double importance = (m.importance - 1) / 4.0;                           // 0..1
        const double recency = std::pow(0.97, std::max(0.0, nowHours - m.gameTime)); // half-life ~1 game day
        // MiniLM cosine: unrelated sentences sit around 0-0.2, related ones 0.4 and up.
        const auto sim = similarity.find(m.id);
        m.similarity = sim == similarity.end() ? 0.0f : sim->second;
        const double meaning = std::clamp((m.similarity - 0.2) / 0.45, 0.0, 1.0);
        m.score = float(1.0 * relevance + 1.2 * meaning + 0.6 * importance + 0.5 * recency);
        m.matched = c.second.second < 0 || m.similarity >= 0.45f;
        out.push_back(std::move(m));
    }
    std::sort(out.begin(), out.end(), [](const Memory& a, const Memory& b) { return a.score > b.score; });
    if (int(out.size()) > count) out.resize(count);
    return out;
}

std::string VillageDB::GetFact(const std::string& key) {
    for (const auto& f : pendingFacts) if (f.key == key) return f.value;
    if (!db) return "";
    Stmt s(db, "SELECT value FROM world_facts WHERE key=?");
    if (!s) return "";
    s.Text(1, key);
    return s.Step() ? s.ColText(0) : "";
}

int VillageDB::MemoryCount(const std::string& npcId) {
    if (!db) return 0;
    Stmt s(db, "SELECT COUNT(*) FROM memories WHERE npc_id=?");
    if (!s) return 0;
    s.Text(1, npcId);
    return s.Step() ? int(s.ColInt(0)) : 0;
}

bool VillageDB::ResetMemories() {
    pendingMemories.clear(); pendingStates.clear(); pendingFacts.clear(); pendingItems.clear(); pendingActions.clear();
    pendingEmbeddings.clear();
    if (!db) return false;
    return Exec("BEGIN; DELETE FROM memories; INSERT INTO memories_fts(memories_fts) VALUES('rebuild'); "
                "DELETE FROM npc_state; DELETE FROM world_facts; DELETE FROM inventory; DELETE FROM actions_log; COMMIT;");
}

std::string KeywordQuery(const std::string& text) {
    static const std::set<std::string> stop = {
        "the","and","you","your","are","was","were","have","has","had","for","with","that","this","what","who","how",
        "why","when","where","not","but","can","could","would","should","will","just","about","from","they","them",
        "their","there","here","into","been","being","did","does","doing","its","it's","i'm","me","my","our","out",
        "all","any","some","too","very","yes","yeah","hello","hey","hi","please","thanks","thank","tell","know",
        "think","like","want","going","get","got","also","then","than","now","today","one","say","said","much",
        "more","really","well","okay","ok","let","lets","whats","thats","dont","ive","youre","theres","heres","isnt","cant","his","her","him","she","he","we","us","an","or","of","to","in","on","at","is","be","do","so","if","it","as","by","no","up"};
    std::set<std::string> words;
    std::string word;
    const auto take = [&]() {
        if (word.size() >= 3 && !stop.count(word)) words.insert(word);
        word.clear();
    };
    for (unsigned char c : text) {
        if (std::isalnum(c)) word += char(std::tolower(c));
        else if (c != '\'') take();
    }
    take();
    std::string query;
    for (const auto& w : words) {
        if (!query.empty()) query += " OR ";
        query += "\"" + w + "\""; // quoted: no FTS5 operators can sneak in
    }
    return query;
}

} // namespace ai
