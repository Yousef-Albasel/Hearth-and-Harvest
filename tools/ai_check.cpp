// Console check for the villagers' mind, without the game window.
//   ai-check db      exercise village.db: write memories, recall them by keyword
//   ai-check embed   recall by meaning with all-MiniLM-L6-v2 (embedding server only)
//   ai-check chat [model.gguf]  start llama-server, hold a short conversation, print speed per reply
// Run from build/ so the default paths in assets/ai/llm.json resolve.
#include "ai/LlmClient.h"
#include "ai/VillageDB.h"
#include "NPC/Persona.h"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <thread>

using namespace ai;

static int CheckDB() {
    const std::string path = "../saves/ai-check.db";
    std::error_code ec;
    for (const char* ext : {"", "-wal", "-shm"}) std::filesystem::remove(path + ext, ec);
    VillageDB db;
    std::string error;
    if (!db.Open(path, error)) { std::cerr << "open failed: " << error << "\n"; return 1; }
    NPCTraits bram; bram.name = "Bram"; bram.role = "tavern_keeper"; bram.persona = "Keeps the tavern.";
    db.UpsertNPC("npc_tavern_keeper", bram);
    const char* texts[] = {
        "Day 1 morning: the traveller said \"my corn failed, the crows ate it\" and you answered \"Bad luck, friend.\"",
        "Day 1 evening: the traveller said \"my name is Yusuf\" and you answered \"Welcome, Yusuf!\"",
        "Day 2 morning: the traveller said \"nice weather\" and you answered \"Aye.\"",
        "Day 2 evening: Tomas told you Godric overcharges for seeds.",
    };
    int importance[] = {3, 4, 1, 3};
    for (int i = 0; i < 4; ++i) {
        Memory m; m.npcId = "npc_tavern_keeper"; m.gameTime = 8 + i * 12; m.text = texts[i]; m.importance = importance[i];
        m.about = i == 3 ? "npc_02" : "player"; m.type = i == 3 ? MemoryType::Heard : MemoryType::Talk;
        db.AddMemory(m);
    }
    const auto t0 = std::chrono::steady_clock::now();
    if (!db.Flush()) { std::cerr << "flush failed: " << db.LastError() << "\n"; return 1; }
    const auto t1 = std::chrono::steady_clock::now();
    std::cout << "flush: " << std::chrono::duration<double, std::milli>(t1 - t0).count() << " ms, "
              << db.MemoryCount("npc_tavern_keeper") << " memories\n";
    int failures = 0;
    const auto expect = [&](const std::string& query, const std::string& wanted) {
        const auto t = std::chrono::steady_clock::now();
        const auto got = db.Recall("npc_tavern_keeper", query, 3, 40);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
        const bool ok = !got.empty() && got[0].text.find(wanted) != std::string::npos;
        failures += !ok;
        std::printf("%s recall(\"%s\") %.2f ms -> %s\n", ok ? "PASS" : "FAIL", query.c_str(), ms, got.empty() ? "(none)" : got[0].text.c_str());
    };
    expect("How is your crops? The corn?", "corn failed");
    expect("Do you remember my name?", "Yusuf");
    expect("is Godric cheating on the seed prices", "overcharges");
    const auto talks = db.RecentTalks("npc_tavern_keeper", 3);
    std::printf("%s recent talks: %zu (oldest first)\n", talks.size() == 3 ? "PASS" : "FAIL", talks.size());
    failures += talks.size() != 3;
    std::cout << "keyword query: " << KeywordQuery("Hey Bram, what's the price of CORN seeds today?") << "\n";
    return failures ? 1 : 0;
}

static int CheckChat(const std::string& model) {
    std::string error;
    auto config = LoadLlmConfig("../assets/ai/llm.json", error);
    if (!error.empty()) std::cout << error << "\n";
    if (!model.empty()) config.model = model;
    LlmClient llm;
    llm.Start(config);
    while (llm.GetStatus() == LlmClient::Status::Starting || llm.GetStatus() == LlmClient::Status::Off)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::cout << llm.StatusText() << "\n";
    if (llm.GetStatus() != LlmClient::Status::Ready) return 1;
    std::vector<ChatMessage> history = {{"system",
        "You are Bram, the keeper of the village tavern of Hearth and Harvest, a small farming village. The cheerful keeper "
        "of the village tavern. Bram inherited the tavern from his uncle and hears every rumour.\nPersonality: you are "
        "honest, you are warm and talkative.\nYou speak: cheerful and chatty, loves gossip, calls the player 'friend'.\n"
        "You are talking with a traveller who recently took over a farm plot in the village. Stay in character. Answer in "
        "one to three short sentences of spoken words only: no narration, no actions in asterisks, no lists, no emojis. "
        "Never mention being an AI or a game. Use only the facts you are given and your memories; if you do not know "
        "something, say so in character."}};
    const char* turns[] = {
        "[Now: Day 2, 19:30 (evening). You are serving customers at the tavern, with 20 coins.\nMarket: crops sell for 5 coins, "
        "seeds cost 2, open 8:00-18:00, now closed.\nTavern: a drink costs 3 coins, open 10:00-23:00, now open; sitting there "
        "now: Tomas, Mara.\nYour earlier talks with the traveller:\n- Day 1 morning: the traveller said \"my corn failed, the crows "
        "ate it\" and you answered \"Bad luck, friend.\"\n]\nTraveller: Evening Bram! Who's here tonight?",
        "Traveller: Do you remember what happened to my corn?",
        "Traveller: How much is a drink?",
    };
    for (const char* turn : turns) {
        history.push_back({"user", turn});
        LlmRequest r; r.messages = history; r.slot = 4; r.stop = {"Traveller:", "\n\n"};
        const int id = llm.Submit(r);
        std::string reply;
        std::cout << "\n> " << (std::string(turn).rfind("Traveller: ") != std::string::npos ? std::string(turn).substr(std::string(turn).rfind("Traveller: ")) : turn) << "\nBram: " << std::flush;
        for (bool done = false; !done;) {
            for (const auto& e : llm.Poll()) {
                if (e.request != id) continue;
                if (e.kind == LlmEvent::Token) { reply += e.text; std::cout << e.text << std::flush; }
                else if (e.kind == LlmEvent::Error) { std::cout << "\nERROR: " << e.text << "\n"; return 1; }
                else {
                    std::printf("\n   [first word %.0f ms | %.1f tok/s | %d tokens | prompt %d new, %d cached, %.0f ms%s]\n",
                        e.firstTokenMs, e.tokensPerSecond, e.tokens, e.promptTokens, e.cachedTokens, e.promptMs, e.truncated ? " | truncated" : "");
                    done = true;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        history.push_back({"assistant", reply});
    }
    return 0;
}

// Recall by meaning: memories and questions that share no words.
static int CheckEmbed() {
    std::string error;
    auto config = LoadEmbeddingConfig("../assets/ai/llm.json", error);
    config.servers.push_back("qwen-demo/llama/llama-server.exe"); // a CPU build is enough for this check
    LlmClient embedder;
    embedder.Start(config);
    while (embedder.GetStatus() == LlmClient::Status::Starting || embedder.GetStatus() == LlmClient::Status::Off)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    std::cout << embedder.StatusText() << "\n";
    if (embedder.GetStatus() != LlmClient::Status::Ready) return 1;
    float totalMs = 0;
    int calls = 0;
    const auto embed = [&](const std::string& text) {
        LlmRequest r; r.embedInput = text;
        const int id = embedder.Submit(r);
        for (;;) {
            for (auto& e : embedder.Poll()) if (e.request == id) {
                if (e.kind == LlmEvent::Error) { std::cout << "ERROR " << e.text << "\n"; return std::vector<float>{}; }
                totalMs += e.firstTokenMs; ++calls;
                return e.embedding;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    const std::string path = "../saves/ai-check-embed.db";
    std::error_code ec;
    for (const char* ext : {"", "-wal", "-shm"}) std::filesystem::remove(path + ext, ec);
    VillageDB db;
    if (!db.Open(path, error)) { std::cerr << error << "\n"; return 1; }
    const char* texts[] = {
        "the traveller said \"the crows ate every one of my corn plants\" and you answered \"Bad luck, friend.\"",
        "the traveller said \"my name is Yusuf and I came from the coast\" and you answered \"Welcome, Yusuf!\"",
        "the traveller said \"lovely sunny morning\" and you answered \"Aye.\"",
        "Tomas told you Godric overcharges for seeds.",
        "the traveller said \"I'm saving up to marry Lina\" and you answered \"Good luck!\"",
    };
    for (int i = 0; i < 5; ++i) {
        Memory m; m.npcId = "bram"; m.gameTime = 8 + i * 6; m.text = texts[i]; m.importance = 2; m.about = "player";
        m.embedding = embed(texts[i]);
        db.AddMemory(m);
    }
    db.Flush();
    int failures = 0;
    const auto expect = [&](const std::string& query, const std::string& wanted) {
        const auto q = embed(query);
        const auto keywordOnly = db.Recall("bram", query, 1, 40);
        const auto t = std::chrono::steady_clock::now();
        const auto got = db.Recall("bram", query, 1, 40, {}, &q);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
        const bool ok = !got.empty() && got[0].text.find(wanted) != std::string::npos;
        failures += !ok;
        std::printf("%s \"%s\" (recall %.2f ms)\n   with vectors  -> %s (cos %.2f)\n   keywords only -> %s\n", ok ? "PASS" : "FAIL",
            query.c_str(), ms, got.empty() ? "-" : got[0].text.c_str(), got.empty() ? 0.0f : got[0].similarity,
            keywordOnly.empty() ? "-" : keywordOnly[0].text.c_str());
    };
    expect("How did your harvest go? Did the birds get it?", "crows");
    expect("Where am I from, do you recall?", "coast");
    expect("Is the merchant ripping us off?", "overcharges");
    expect("Is the merchant ripping us off? Godric", "overcharges");
    expect("Who did I say I want to wed?", "marry");
    std::printf("average embedding time: %.1f ms over %d calls\n", calls ? totalMs / calls : 0.0f, calls);
    return failures ? 1 : 0;
}

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "db";
    if (mode == "db") return CheckDB();
    if (mode == "embed") return CheckEmbed();
    if (mode == "chat") return CheckChat(argc > 2 ? argv[2] : "");
    std::cerr << "usage: ai-check db|chat\n";
    return 2;
}
