#include "ai/Dialogue.h"
#include "ai/Prompt.h"
#include "Vendor/nlohmann/json.hpp"
#include "scene/Scene.h"
#include "NPC/NPC.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iostream>

namespace ai {

static const char* kPlayer = "the traveller"; // how villagers think of the player

static std::string Lower(std::string s) {
    for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
static std::string Clip(const std::string& s, size_t n) { return s.size() <= n ? s : s.substr(0, n) + "..."; }

static std::string Period(float hour) {
    if (hour < 5) return "night";
    if (hour < 12) return "morning";
    if (hour < 17) return "afternoon";
    if (hour < 21) return "evening";
    return "night";
}
static std::string DayLabel(double totalHours) {
    const int day = int(std::floor(totalHours / 24.0)) + 1;
    return "Day " + std::to_string(day) + " " + Period(float(std::fmod(totalHours, 24.0)));
}
static std::string Doing(const NPC& npc) {
    std::string text = npc.CurrentJobText();
    if (const auto cut = text.find(" ("); cut != std::string::npos) text.resize(cut);
    if (text.rfind("Walking: ", 0) == 0) text = "on your way to: " + Lower(text.substr(9));
    else text = Lower(text);
    if (text == "idle") text = "taking a short break";
    if (text == "serve customers") text = "serving customers at the tavern";
    return text;
}

std::string Dialogue::SystemPrompt(const Scene&, const NPC& npc) const {
    return PersonaPrompt(npc.GetId(), npc.GetTraits());
}

std::string Dialogue::WorldFacts(const Scene& scene, const NPC& npc) const {
    const float hour = scene.clock.HourOfDay();
    const auto& e = scene.economy;
    std::string s = "Now: " + scene.clock.Label() + " (" + Period(hour) + "). ";
    s += "You are " + Doing(npc) + ", with " + std::to_string(npc.GetTraits().money) + " coins";
    const auto& plot = npc.GetTraits().farm;
    if (npc.GetTraits().IsFarmer() && plot.width > 0) {
        const int crop = scene.farm.CropTypeAt(plot.x + plot.width / 2, plot.z + plot.height / 2);
        s += "; you grow " + std::string(CropPlural(crop)) + " and have " + std::to_string(npc.GetTraits().numCrops + npc.GetStoredCrops()) + " " +
             CropPlural(crop) + " and " + std::to_string(npc.GetTraits().seeds) + " " + CropName(crop) + " seeds";
    }
    s += ".\n";
    const NPC* merchant = scene.Merchant();
    std::string paid, sold;
    for (int i = 0; i < CropTypeCount; ++i) paid += (i ? ", " : "") + std::string(CropPlural(i)) + " " + std::to_string(e.crops[i].sellPrice);
    for (int type : scene.SeedsOnSale()) sold += (sold.empty() ? "" : " and ") + std::string(CropName(type)) + " seeds (" + std::to_string(e.crops[type].seedPrice) + " each)";
    s += "Market: the merchant pays " + paid + " coins each and sells " + sold + " today; open " + std::to_string(int(e.marketOpen)) + ":00-" + std::to_string(int(e.marketClose)) + ":00, now " +
         (e.MarketOpen(hour) ? "open" : "closed");
    if (merchant && merchant != &npc) s += std::string("; ") + merchant->GetTraits().name + (scene.MerchantAtStall() ? " is at his stall" : " is away from the stalls");
    s += ".\n";
    std::string guests;
    for (const auto& other : scene.npcs)
        if (other.get() != &npc && other->IsSeated()) guests += (guests.empty() ? "" : ", ") + other->GetTraits().name;
    s += "Tavern: a drink costs " + std::to_string(e.drinkPrice) + " coins, open " + std::to_string(int(e.tavernOpen)) + ":00-" +
         std::to_string(int(e.tavernClose)) + ":00, now " + (e.TavernOpen(hour) ? "open" : "closed") +
         "; sitting there now: " + (guests.empty() ? "nobody" : guests) + ".";
    return s;
}

void Dialogue::Init(Scene& scene) {
    std::string error;
    if (!db.Open(databasePath, error)) scene.Log("village.db unavailable: " + error);
    for (const auto& npc : scene.npcs) {
        db.UpsertNPC(npc->GetId(), npc->GetTraits());
        NPCStateRow state;
        relationship[npc->GetId()] = db.LoadState(npc->GetId(), state) ? state.relationshipToPlayer : 0.0f;
    }
    std::string configError;
    const auto config = LoadLlmConfig("../assets/ai/llm.json", configError);
    if (!configError.empty()) scene.Log("LLM config: " + configError);
    llm.Start(config);
    const auto embedConfig = LoadEmbeddingConfig("../assets/ai/llm.json", configError);
    embedder.Start(embedConfig); // if its model is missing, recall falls back to keywords only
}

static double Seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
double Dialogue::Now() { return Seconds(); }
// The part of a memory worth embedding: its words, without the "Day 2 evening:" stamp.
static std::string EmbedText(const std::string& memory) {
    const auto colon = memory.find(": ");
    return colon != std::string::npos && colon < 24 ? memory.substr(colon + 2) : memory;
}

void Dialogue::Shutdown() {
    llm.Stop();
    embedder.Stop();
    for (auto& [id, m] : embeddingMemories) db.AddMemory(std::move(m)); // keep them, vector or not
    embeddingMemories.clear();
    db.Flush();
    db.Close();
}

std::string Dialogue::ModelStatus() const { return llm.StatusText(); }

std::string Dialogue::PartnerName(const Scene& scene) const {
    for (const auto& npc : scene.npcs) if (npc->GetId() == npcId) return npc->GetTraits().name;
    return "";
}

int Dialogue::SlotOf(const Scene& scene, const std::string& id) const {
    for (size_t i = 0; i < scene.npcs.size(); ++i) if (scene.npcs[i]->GetId() == id) return int(i);
    return -1;
}

void Dialogue::Open(Scene& scene, NPC& npc) {
    if (IsOpen()) Close(scene);
    if (chatting && chat.Has(npc.GetId())) EndChat(scene, false); // the player cuts in
    bubbles.erase(npc.GetId());
    npcId = npc.GetId();
    lines.clear(); history.clear(); shownMemories.clear(); reply.clear(); pendingPlayerText.clear(); happened.clear();
    toldVillager.clear(); settledThisTurn = false;
    history.push_back({"system", SystemPrompt(scene, npc)});
    const float r = relationship[npcId];
    lines.push_back({false, std::string(r > .2f ? "(" + npc.GetTraits().name + " smiles, glad to see you.)"
                                                : "(" + npc.GetTraits().name + " stops and turns to you.)")});
    // Coming back with what this villager asked for: the goods change hands as the talk opens, and the
    // villager speaks first to thank the player (or hears it with the player's first line, model still loading).
    if (const std::string done = scene.QuestHandIn(npc); !done.empty()) {
        if (!ModelReady()) { TellVillager(done); return; }
        settledThisTurn = true; // the thanks gives, sells and buys nothing
        SpeakFirst(scene, "[" + WorldFacts(scene, npc) + "\n" + FeelingLine(Relationship(npcId)) + "\n" + done +
                              " Say it in one or two sentences, in your own way.]");
    }
}

void Dialogue::OpenApproach(Scene& scene, NPC& npc, const std::string& prompt) {
    Open(scene, npc);
    lines.back().text = "(" + npc.GetTraits().name + " walks up to you.)";
    if (!ModelReady()) { Close(scene); return; }
    approaching = true;
    SpeakFirst(scene, prompt);
}

void Dialogue::SpeakFirst(Scene& scene, const std::string& prompt) {
    history.push_back({"user", prompt});
    pendingPlayerText.clear();
    speakingFirst = true;
    retried = true; // no second try: there is no player line to ask again
    lines.push_back({false, ""});
    SubmitReply(scene, -1);
}

void Dialogue::RememberDeed(Scene& scene, const std::string& id, const std::string& what, int importance) {
    Memory m;
    m.npcId = id;
    m.gameTime = scene.clock.totalHours;
    m.type = MemoryType::Talk;
    m.about = "player";
    m.importance = importance;
    m.text = DayLabel(m.gameTime) + ": " + what;
    Remember(std::move(m));
}

void Dialogue::Close(Scene& scene) {
    if (!IsOpen()) return;
    if (request) { llm.Cancel(request); request = 0; }
    if (queryRequest) { embedder.Cancel(queryRequest); queryRequest = 0; }
    if (intentRequest) { llm.Cancel(intentRequest); intentRequest = 0; }
    approaching = speakingFirst = false;
    NPCStateRow state;
    if (NPC* npc = scene.FindNPC(npcId)) {
        db.LoadState(npcId, state);
        state.npcId = npcId;
        state.money = npc->GetTraits().money;
        state.currentAction = npc->CurrentJobText();
        state.relationshipToPlayer = relationship[npcId];
        db.SaveState(state);
    }
    if (!db.Flush()) scene.Log("village.db write failed: " + db.LastError());
    npcId.clear();
    history.clear();
}

bool Dialogue::Send(Scene& scene, const std::string& rawText) {
    std::string text = rawText;
    text.erase(0, text.find_first_not_of(" \t\r\n"));
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.pop_back();
    if (!IsOpen() || Replying() || text.empty()) return false;
    NPC* npc = scene.FindNPC(npcId);
    if (!npc) { Close(scene); return false; }
    text = Clip(text, 400);
    // The villager's last words (not a "(...)" note): a "yes" may answer "did you bring my pumpkins?".
    std::string lastAsked;
    for (auto it = lines.rbegin(); it != lines.rend(); ++it)
        if (!it->fromPlayer && !it->text.empty() && it->text[0] != '(') { lastAsked = it->text; break; }
    lines.push_back({true, text});
    pendingPlayerText = text;
    reply.clear();
    lines.push_back({false, ""});
    // A request this villager waits on: the player's inventory decides. Carrying the goods hands them over
    // now, whatever the words (they may have got them during the talk). Without them, the model first sorts
    // what the words mean for the request, so the villager hears how things stand before answering.
    if (const std::string handIn = scene.QuestHandIn(*npc); !handIn.empty()) {
        TellVillager(handIn);
        settledThisTurn = true;
    } else if (scene.QuestWaiting(*npc) && ModelReady()) {
        LlmRequest r;
        r.messages = QuestIntentPrompt(scene.QuestGoods(), lastAsked, text);
        r.slot = int(scene.npcs.size()); // a slot of its own (llm.json "slots": villagers + 1), so its examples stay cached
        r.maxTokens = 12;
        r.temperature = 0;
        r.jsonSchema = kQuestIntentSchema;
        intentRaw.clear();
        intentAsked = lastAsked;
        intentRequest = SubmitLogged(scene, npcId, "quest intent", std::move(r));
        intentSentAt = Seconds();
        return true;
    }
    Recall(scene);
    return true;
}

void Dialogue::IntentHeard(Scene& scene, const std::string& raw) {
    intentRequest = 0;
    NPC* npc = scene.FindNPC(npcId);
    if (!npc) { Close(scene); return; }
    const QuestIntent intent = ParseQuestIntent(raw);
    scene.Log(npc->GetTraits().name + "'s request, the player's words: " + QuestIntentName(intent));
    if (const std::string heard = scene.QuestIntentHeard(*npc, intent); !heard.empty()) TellVillager(heard);
    Recall(scene);
}

void Dialogue::Recall(Scene& scene) {
    NPC* npc = scene.FindNPC(npcId);
    if (!npc) { Close(scene); return; }
    // A deal on the table goes through (or not) before the villager answers; a line that just handed in a
    // request answers the request, not the deal.
    if (!settledThisTurn) scene.AnswerOffer(*npc, pendingPlayerText);
    pendingQuery = ExpandQuery(scene, pendingPlayerText);
    if (EmbedderReady()) { // recall by meaning needs the words' vector first (a few ms)
        LlmRequest r;
        r.embedInput = pendingQuery;
        queryRequest = embedder.Submit(std::move(r));
        querySentAt = Seconds();
        return;
    }
    Ask(scene, nullptr);
}

// The header the villager model was trained on for memories of the player (tools/finetune/build_dataset.py).
static const char* kWithPlayerHeader = "Your earlier talks and dealings with this traveller (the person in front of you; speak to them as 'you'):\n";

// Memories of the player as prompt lines, oldest first. Deeds ("the traveller chased the crows off your field")
// are marked as the traveller's, and one done on several days is said once ("Day 4 afternoon and Day 3 evening: ..."),
// so a list of the same line doesn't read as the villager's own routine. deed: set when a marked deed is among them.
static std::string PlayerMemoryLines(std::vector<Memory> memories, bool& deed) {
    std::sort(memories.begin(), memories.end(), [](const Memory& a, const Memory& b) { return a.gameTime < b.gameTime; });
    std::vector<std::pair<std::string, std::string>> lines; // what, when
    std::set<long long> seen;
    for (const auto& m : memories) {
        if (m.id && !seen.insert(m.id).second) continue;
        const std::string what = EmbedText(m.text);
        const std::string when = what.size() < m.text.size() ? m.text.substr(0, m.text.size() - what.size() - 2) : "";
        auto it = std::find_if(lines.begin(), lines.end(), [&](const auto& l) { return l.first == what; });
        if (it == lines.end()) lines.push_back({what, when});
        else if (!when.empty()) it->second = when + (it->second.empty() ? "" : " and " + it->second); // newest first
    }
    std::string s;
    for (const auto& [what, when] : lines) {
        const bool byTraveller = what.rfind("the traveller ", 0) == 0 && what.rfind("the traveller told you", 0) != 0;
        deed |= byTraveller;
        s += "- " + (when.empty() ? "" : when + ": ") + what + (byTraveller ? " (the traveller did this, not you)" : "") + "\n";
    }
    return s;
}

void Dialogue::Ask(Scene& scene, const std::vector<float>* queryEmbedding) {
    queryRequest = 0;
    NPC* npc = scene.FindNPC(npcId);
    if (!npc) { Close(scene); return; }
    const std::string& text = pendingPlayerText;
    const double now = scene.clock.totalHours;
    std::string content;
    const bool first = history.size() == 1;
    // Memories of the traveller apart from the rest (chats with neighbours, things seen or heard), so the
    // villager never quotes to the player what it once said to another villager.
    std::vector<Memory> playerMemories;
    std::string elsewhere;
    const auto sortMemory = [&](const Memory& m) { if (m.about == "player") playerMemories.push_back(m); else elsewhere += "- " + m.text + "\n"; };
    bool deedShown = false;
    const auto withPlayerLines = [&] { return PlayerMemoryLines(playerMemories, deedShown); };
    if (first) {
        // First turn: live facts, the request this villager waits on, earlier talks with the player, and what else fits.
        content = "[" + WorldFacts(scene, *npc) + "\n" + FeelingLine(Relationship(npcId)) + "\n";
        if (const std::string request = scene.QuestFacts(*npc); !request.empty()) content += request + "\n";
        const auto talks = db.RecentTalks(npcId, 3);
        std::vector<long long> exclude;
        for (const auto& m : talks) exclude.push_back(m.id);
        const auto recalled = db.Recall(npcId, pendingQuery, 3, now, exclude, queryEmbedding);
        for (const auto& m : talks) sortMemory(m);
        for (const auto& m : recalled) if (m.about == "player") sortMemory(m);
        if (playerMemories.empty()) content += "You have never spoken with this traveller before.\n";
        else content += std::string(kWithPlayerHeader) + withPlayerLines();
        for (const auto& m : recalled) { if (m.about != "player") sortMemory(m); exclude.push_back(m.id); }
        if (!elsewhere.empty())
            content += "Other things you remember from village life (the traveller was not there; never say you told them these):\n" + elsewhere;
        shownMemories = exclude;
        content += "]\n";
    } else {
        // Later turns: only memories the new words call up, so the cached prompt keeps growing.
        for (const auto& m : db.Recall(npcId, pendingQuery, 2, now, shownMemories, queryEmbedding)) {
            if (!m.matched) continue;
            sortMemory(m);
            shownMemories.push_back(m.id);
        }
        if (!playerMemories.empty() || !elsewhere.empty()) {
            content = "[";
            if (!playerMemories.empty()) content += std::string(kWithPlayerHeader) + withPlayerLines();
            if (!elsewhere.empty()) content += "You recall from village life (not said to or by the traveller):\n" + elsewhere;
            content += "]\n";
        }
    }
    if (!toldVillager.empty()) { content += "[" + toldVillager + "]\n"; toldVillager.clear(); }
    if (!happened.empty()) { content += "[What just happened: " + happened + " It is done: say nothing against it.]\n"; happened.clear(); }
    content += "Traveller: " + text;
    // Small models take "the traveller chased the crows off your field" as their own deed when asked about it
    // ("Who scared the crows?" "Me!"). Said right before the answer, the reminder sticks best.
    if (deedShown) content += "\n(What the traveller did, they did, not you: speak of it to them as 'you'.)";
    history.push_back({"user", content});

    if (!ModelReady()) {
        const std::string why = llm.GetStatus() == LlmClient::Status::Failed ? llm.StatusText() : "still waking up";
        if (!lines.empty()) lines.back().text = "(" + npc->GetTraits().name + " looks at you blankly. The model is " + why + ".)";
        history.pop_back();
        return;
    }
    retried = false;
    SubmitReply(scene, -1);
}

// A long talk outgrows the villager's context slot and the server refuses every later line. Before
// that happens, drop the oldest exchanges (keeping the persona and the first turn with the facts)
// down to two thirds of the slot, so the trimmed prompt is cached again for the next several turns.
static void TrimHistory(std::vector<ChatMessage>& history, int contextTokens, int replyTokens) {
    auto tokens = [&] { size_t chars = 0; for (const auto& m : history) chars += m.content.size() + 12; return int(chars / 3); }; // ~3 chars a token, rounded up
    const int limit = contextTokens - replyTokens - 64;
    if (tokens() <= limit) return;
    while (history.size() > 5 && tokens() > limit * 2 / 3) history.erase(history.begin() + 3, history.begin() + 5); // a (player, villager) pair
}

void Dialogue::SubmitReply(Scene& scene, float temperature) {
    TrimHistory(history, llm.Config().contextPerSlot, llm.Config().maxTokens);
    LlmRequest r;
    r.messages = history;
    r.slot = SlotOf(scene, npcId);
    r.temperature = temperature;
    r.stop = {"Traveller:", "\nTraveller", "\n\n"};
    r.jsonSchema = kReplySchema;
    reply.clear();
    request = SubmitLogged(scene, npcId, retried ? "talk (retry)" : "talk", std::move(r));
}

int Dialogue::SubmitLogged(Scene& scene, const std::string& id, const std::string& kind, LlmRequest r) {
    // One request per villager at a time: one still open was cancelled (a retry, or the talk ended).
    for (auto& old : promptLog)
        if (old.npcId == id && (old.status == "waiting" || old.status == "streaming")) old.status = "cancelled";
    PromptRecord record;
    record.npcId = id; record.kind = kind; record.when = scene.clock.Label();
    record.messages = r.messages; record.slot = r.slot; record.maxTokens = r.maxTokens < 0 ? llm.Config().maxTokens : r.maxTokens;
    record.temperature = r.temperature < 0 ? llm.Config().temperature : r.temperature;
    record.stop = r.stop; record.jsonSchema = !r.jsonSchema.empty();
    record.request = llm.Submit(std::move(r));
    promptLog.push_back(std::move(record));
    if (promptLog.size() > kPromptLogSize) promptLog.erase(promptLog.begin(), promptLog.end() - kPromptLogSize);
    return promptLog.back().request;
}

void Dialogue::LogEvent(const LlmEvent& e) {
    for (auto it = promptLog.rbegin(); it != promptLog.rend(); ++it) {
        if (it->request != e.request) continue;
        if (e.kind == LlmEvent::Token) { it->reply += e.text; it->status = "streaming"; }
        else if (e.kind == LlmEvent::Error) it->status = "error: " + e.text;
        else it->status = e.truncated ? "cut off at max tokens" : "done";
        return;
    }
}

void Dialogue::PollEmbedder(Scene& scene) {
    if (!embedderPrepared && EmbedderReady()) {
        // Vectors from another model don't compare; then embed whatever was saved without one.
        embedderPrepared = true;
        std::string error;
        db.UseEmbeddingModel(std::filesystem::path(embedder.Config().model).filename().string());
        for (const auto& m : db.MissingEmbeddings(1000)) {
            LlmRequest r; r.embedInput = EmbedText(m.text);
            backfillIds[embedder.Submit(std::move(r))] = m.id;
        }
        if (!backfillIds.empty()) scene.Log("Embedding " + std::to_string(backfillIds.size()) + " older memories.");
    }
    for (auto& e : embedder.Poll()) {
        const bool ok = e.kind == LlmEvent::Done && !e.embedding.empty();
        if (e.request == queryRequest) {
            if (!ok) scene.Log("Query embedding failed: " + e.text);
            Ask(scene, ok ? &e.embedding : nullptr);
        } else if (auto it = embeddingMemories.find(e.request); it != embeddingMemories.end()) {
            if (ok) it->second.embedding = std::move(e.embedding);
            db.AddMemory(std::move(it->second));
            embeddingMemories.erase(it);
            if (!IsOpen()) db.Flush();
        } else if (auto b = backfillIds.find(e.request); b != backfillIds.end()) {
            if (ok) db.SetEmbedding(b->second, std::move(e.embedding));
            backfillIds.erase(b);
            if (backfillIds.empty()) db.Flush();
        }
    }
    // Never keep the player waiting on the index: after half a second, recall by keywords alone.
    if (queryRequest && Seconds() - querySentAt > 0.5) {
        embedder.Cancel(queryRequest);
        scene.Log("Query embedding slow; recalling by keywords only.");
        Ask(scene, nullptr);
    }
}

void Dialogue::Update(Scene& scene) {
    const double frameAt = Seconds();
    if (Replying()) {
        if (replyFrames++ == 0) { replyStarted = frameAt; worstFrame = 0; }
        else worstFrame = std::max(worstFrame, frameAt - lastFrame);
    }
    lastFrame = frameAt;
    PollEmbedder(scene);
    // Warm every villager's cache slot with its persona once the model is up.
    if (!warmed && ModelReady()) {
        warmed = true;
        for (const auto& npc : scene.npcs) {
            LlmRequest r;
            r.messages = {{"system", SystemPrompt(scene, *npc)}, {"user", "["}};
            r.maxTokens = 1;
            r.slot = SlotOf(scene, npc->GetId());
            warmups.insert(llm.Submit(std::move(r)));
        }
    }
    for (const auto& e : llm.Poll()) {
        LogEvent(e);
        if (warmups.count(e.request)) { if (e.kind != LlmEvent::Token) warmups.erase(e.request); continue; }
        if (chatting && e.request == chat.request) { OnChatEvent(scene, e); continue; }
        if (intentRequest && e.request == intentRequest) {
            if (e.kind == LlmEvent::Token) intentRaw += e.text;
            else IntentHeard(scene, e.kind == LlmEvent::Done ? intentRaw : ""); // an error counts as "other"
            continue;
        }
        if (e.request != request) continue; // a cancelled or finished conversation
        if (e.kind == LlmEvent::Token) {
            reply += e.text;
            const std::string say = PartialSay(reply);
            if (!retried && BreaksCharacter(say)) {
                // "I'm sorry, but I can't help with that": ask once more, reminded who they are.
                llm.Cancel(request);
                retried = true;
                if (NPC* npc = scene.FindNPC(npcId)) history.back().content += StayInCharacterNudge(npc->GetTraits());
                scene.Log("Reply broke character, asking again: " + say);
                if (!lines.empty()) lines.back().text.clear();
                SubmitReply(scene, .9f);
                continue;
            }
            // Hold the first few words back, so an assistant-style opening never flashes on screen.
            if (!lines.empty() && (say.size() >= 24 || retried)) lines.back().text = CleanReply(say, PartnerName(scene), false);
        } else if (e.kind == LlmEvent::Error) {
            request = 0;
            if (!lines.empty()) lines.back().text = "(No answer: " + e.text + ")";
            history.pop_back();
            scene.Log("LLM error: " + e.text);
        } else {
            char timing[160];
            std::snprintf(timing, sizeof timing, "first word %.2f s, %.0f tok/s, %d tokens (prompt %d new / %d cached, %.0f ms)",
                          e.firstTokenMs / 1000.0f, e.tokensPerSecond, e.tokens, e.promptTokens, e.cachedTokens, e.promptMs);
            lastTiming = timing;
            const double spent = Seconds() - replyStarted;
            if (replyFrames > 1 && spent > 0) {
                std::snprintf(timing, sizeof timing, ", game %.0f fps (slowest frame %.0f ms)", (replyFrames - 1) / spent, worstFrame * 1000);
                lastTiming += timing;
            }
            replyFrames = 0;
            scene.Log("Chat " + npcId + ": " + lastTiming);
            Finish(scene, e.truncated);
        }
    }
    // The player never waits long on the sorting: past two seconds, the words count as "other".
    if (intentRequest && Seconds() - intentSentAt > 2.0) {
        llm.Cancel(intentRequest);
        scene.Log("Sorting the player's words about the request took too long; going on without it.");
        IntentHeard(scene, "");
    }
    UpdateChatter(scene);
    if (const long long hour = (long long)std::floor(scene.clock.totalHours); hour != lastSavedHour) {
        if (lastSavedHour >= 0) SaveHour(scene);
        lastSavedHour = hour;
    }
    lastUpdateMs = (Seconds() - frameAt) * 1000;
}

// True when a reply copies one of the villager's earlier answers that the prompt shows (memories or this talk).
static bool RepeatsEarlier(const std::vector<ChatMessage>& history, const std::string& said) {
    if (said.size() < 24) return false;
    const std::string head = Lower(said.substr(0, 40));
    for (size_t i = 1; i < history.size(); ++i)
        if (Lower(history[i].content).find(head) != std::string::npos) return true;
    return false;
}

void Dialogue::Outcome(const std::string& id, const std::string& shown, const std::string& forVillager) {
    if (!IsOpen() || id != npcId) return;
    if (!shown.empty()) lines.push_back({false, "(" + shown + ".)"});
    if (!forVillager.empty()) happened += (happened.empty() ? "" : " ") + forVillager + ".";
}

// Words and deeds in step: a reply that hands something over in words gives it, one that turns a gift
// down never gives, and nobody steals in the middle of a talk with the player standing right there.
void Dialogue::MatchWords(const std::string& said, NpcAction& action) const {
    if (action.action == "steal") { action = {}; return; }
    if (action.action == "give" && WordsRefuseGift(said)) { action = {}; action.action = "refuse"; return; }
    // The goods this talk is about: the villager's words first, then the player's, then earlier lines.
    const auto recentGoods = [&](GoodsMention what) {
        for (size_t i = lines.size(), seen = 0; i-- > 0 && seen < 8; ++seen) {
            const std::string& line = i + 1 == lines.size() ? said : lines[i].text;
            if (line.empty() || line[0] == '(') continue; // the game's notes
            const GoodsMention g = GoodsIn(line);
            if (what.base.empty()) what.base = g.base;
            if (what.crop < 0 && g.crop >= 0 && (g.base == what.base || g.base == "crops")) what.crop = g.crop;
            if (what.amount == 0 && g.amount > 0) what.amount = g.amount;
            if (!what.base.empty() && what.crop >= 0 && what.amount > 0) break;
        }
        return what;
    };
    // "4 seeds" from the model while the talk is about pumpkin seeds: those are the ones.
    if ((action.action == "give" || action.action == "sell" || action.action == "buy") &&
        (action.target == "seeds" || action.target == "crops")) {
        GoodsMention known;
        known.base = action.target;
        known.amount = action.amount;
        if (const int crop = recentGoods(known).crop; crop >= 0)
            action.target = action.target == "seeds" ? std::string(CropName(crop)) + " seeds" : CropPlural(crop);
        return;
    }
    // A price in the words while the player talks trade: that is an offer, at the game's price (Scene::CarryOutActions).
    if (action.action == "say_only" && TalksTrade(pendingPlayerText) && WordsNamePrice(said)) {
        GoodsMention what = recentGoods({});
        if (what.base != "seeds" && what.base != "crops" && what.base != "drink") return;
        NpcAction deal;
        deal.action = DealDirection(pendingPlayerText);
        deal.amount = std::max(1, GoodsIn(pendingPlayerText).amount > 0 ? GoodsIn(pendingPlayerText).amount : what.amount);
        deal.target = what.base == "seeds" ? (what.crop >= 0 ? std::string(CropName(what.crop)) + " seeds" : "seeds")
                    : what.base == "crops" ? (what.crop >= 0 ? CropPlural(what.crop) : "crops") : "drink";
        CleanAction(deal);
        if (deal.action != "say_only") action = deal;
        return;
    }
    if ((action.action != "say_only" && action.action != "refuse") || !WordsGive(said)) return;
    GoodsMention what = recentGoods({});
    if (what.base.empty()) return; // the words give, but nothing says what: leave it as talk
    if (what.base != "seeds" && what.base != "crops") what.crop = -1;
    NpcAction gift;
    gift.action = "give";
    gift.amount = std::max(1, what.amount);
    if (what.base == "seeds") gift.target = what.crop >= 0 ? std::string(CropName(what.crop)) + " seeds" : "seeds";
    else if (what.base == "crops") gift.target = what.crop >= 0 ? CropPlural(what.crop) : "crops";
    else gift.target = what.base;
    CleanAction(gift);
    if (gift.action == "give") action = gift;
}

void Dialogue::Finish(Scene& scene, bool truncated) {
    request = 0;
    NPC* npc = scene.FindNPC(npcId);
    const std::string name = npc ? npc->GetTraits().name : PartnerName(scene);
    std::string raw;
    NpcAction action;
    if (!ParseReply(reply, raw, action)) { raw = PartialSay(reply); action = {}; } // cut off mid-JSON
    std::string said = CleanReply(raw, name, truncated);
    if (said.empty()) said = "...";
    if (BreaksCharacter(said)) { said = "Hm. Let's talk about something else, traveller."; action = {}; } // the retry broke too
    if (!retried && RepeatsEarlier(history, said)) {
        // Small models like to copy an answer from the memories in the prompt word for word. Ask once more.
        retried = true;
        scene.Log("Reply repeated an earlier answer, asking again: " + said);
        history.back().content += "\n(Answer this in fresh words. Don't repeat anything you said before.)";
        if (!lines.empty()) lines.back().text.clear();
        SubmitReply(scene, .9f);
        return;
    }
    if (!lines.empty()) lines.back().text = said;
    CheckAction(pendingPlayerText, action);
    MatchWords(said, action);
    // A request was just handed in and paid for by the game: the villager owes nothing more (also when
    // the thank-you words read as a gift).
    if (settledThisTurn && (action.action == "give" || action.action == "sell" || action.action == "buy")) {
        scene.Log(name + " action " + action.action + " dropped: the request was just settled");
        action = {};
    }
    settledThisTurn = false;
    // A villager who can't stand the player does nothing they ask (stopping still works).
    const bool asked = action.action == "go_to" || action.action == "follow_player" || action.action == "give" ||
                       action.action == "sell" || action.action == "buy";
    if (asked && Relationship(npcId) <= kIgnoreBelow) {
        scene.Log(name + " won't do what you ask (" + action.action + ")");
        action = {}; action.action = "refuse";
    }
    {   // the history keeps the JSON, so the model keeps answering in that shape
        nlohmann::json j = {{"say", said}, {"action", action.action}, {"target", action.target}, {"amount", action.amount}};
        history.push_back({"assistant", j.dump()});
    }
    if (action.action != "say_only") {
        if (const std::string label = ActionLabel(name, action); !label.empty()) lines.push_back({false, label});
        db.LogAction(scene.clock.totalHours, npcId, action.action, action.target + (action.amount ? " x" + std::to_string(action.amount) : ""),
                     "agreed in conversation");
        scene.Log(name + " action: " + action.action + " " + action.target);
    }
    requestedActions.push_back({npcId, action, "", pendingPlayerText}); // say_only too: a "yes" can take a deal

    if (speakingFirst) { // the villager spoke first: nothing was said to answer
        speakingFirst = false;
        if (approaching) RememberDeed(scene, npcId, "you walked up to the traveller and asked: \"" + Clip(said, 200) + "\"", 3);
        approaching = false; // a hand-in's thanks: the deed is already remembered (Scene::QuestHandIn)
        return;
    }
    Memory m;
    m.npcId = npcId;
    m.gameTime = scene.clock.totalHours;
    m.type = MemoryType::Talk;
    m.about = "player";
    m.importance = ScoreImportance(pendingPlayerText);
    m.text = DayLabel(m.gameTime) + ": the traveller told you \"" + Clip(pendingPlayerText, 220) + "\" and you answered \"" + Clip(said, 160) + "\"" +
             (action.action != "say_only" ? " (you chose to " + action.action + (action.target.empty() ? "" : " " + action.target) + ")" : "");
    Remember(std::move(m));
    float& r = relationship[npcId];
    r = std::clamp(r + .03f, -1.0f, 1.0f);
    (void)kPlayer;
}

void Dialogue::AdjustRelationship(const std::string& id, float delta) {
    float& r = relationship[id];
    r = std::clamp(r + delta, -1.0f, 1.0f);
}

void Dialogue::Remember(Memory m) {
    if (EmbedderReady()) { // saved once its vector arrives (milliseconds)
        LlmRequest r; r.embedInput = EmbedText(m.text);
        embeddingMemories[embedder.Submit(std::move(r))] = std::move(m);
    } else db.AddMemory(std::move(m));
}

void Dialogue::SaveHour(Scene& scene) {
    const double now = scene.clock.totalHours;
    for (const auto& npc : scene.npcs) {
        NPCStateRow state;
        db.LoadState(npc->GetId(), state);
        state.npcId = npc->GetId();
        state.money = npc->GetTraits().money;
        state.currentAction = npc->CurrentJobText();
        state.location = Doing(*npc);
        state.relationshipToPlayer = relationship[npc->GetId()];
        db.SaveState(state);
        db.SetInventory(npc->GetId(), "seeds", npc->GetTraits().seeds);
        db.SetInventory(npc->GetId(), "crops", npc->GetTraits().numCrops + npc->GetStoredCrops());
    }
    db.SetInventory("player", "coins", scene.purse.money);
    db.SetInventory("player", "seeds", scene.purse.seeds.Total());
    db.SetInventory("player", "crops", scene.purse.crops.Total());
    for (int i = 0; i < CropTypeCount; ++i) {
        db.SetInventory("player", std::string(CropName(i)) + " seeds", scene.purse.seeds[i]);
        db.SetInventory("player", CropPlural(i), scene.purse.crops[i]);
    }
    db.SetFact("time", scene.clock.Label(), now);
    db.SetFact("price.crop", std::to_string(scene.economy.cropPrice), now);
    db.SetFact("price.seed", std::to_string(scene.economy.seedPrice), now);
    std::string guests;
    for (const auto& npc : scene.npcs) if (npc->IsSeated()) guests += (guests.empty() ? "" : ", ") + npc->GetTraits().name;
    db.SetFact("tavern.guests", guests, now);
    if (!IsOpen() && !db.Flush()) scene.Log("village.db write failed: " + db.LastError());
}

std::string ExpandQuery(const Scene& scene, const std::string& text) {
    const std::string t = " " + Lower(text) + " ";
    const auto mentions = [&](std::initializer_list<const char*> words) {
        for (const char* w : words) if (t.find(w) != std::string::npos) return true;
        return false;
    };
    std::string out = text;
    for (const auto& npc : scene.npcs) {
        const auto& traits = npc->GetTraits();
        const bool named = traits.IsMerchant() ? mentions({"merchant", "trader", "seller", "stall", "market"})
                         : traits.IsKeeper() ? mentions({"tavern", "keeper", "innkeeper", "barkeep", "bartender", " inn ", " inn?", "pub"})
                         : false;
        if (named && t.find(" " + Lower(traits.name)) == std::string::npos) out += " " + traits.name;
    }
    return out;
}

int ScoreImportance(const std::string& playerText) {
    const std::string t = Lower(playerText);
    int score = 1;
    if (t.size() > 25) ++score;
    if (t.size() > 90) ++score;
    static const char* cues[] = {"my name", "i am ", "i'm ", "remember", "promise", "secret", "steal", "stole", "thief",
        "cheat", "help", "love", "hate", "sorry", "died", "dead", "fail", "lost", "money", "coins", "debt", "tomorrow",
        "tonight", "meet", "wedding", "sick", "danger", "warn", "never", "always", "family", "friend"};
    int hits = 0;
    for (const char* cue : cues) if (t.find(cue) != std::string::npos) ++hits;
    score += std::min(hits, 2);
    return std::clamp(score, 1, 5);
}

std::string CleanReply(const std::string& raw, const std::string& speaker, bool truncated) {
    std::string s = raw;
    s.erase(0, s.find_first_not_of(" \t\r\n"));
    if (!speaker.empty() && s.rfind(speaker + ":", 0) == 0) s.erase(0, speaker.size() + 1);
    s.erase(0, s.find_first_not_of(" \t\r\n\""));
    if (const auto cut = s.find("\n"); cut != std::string::npos) s.resize(cut);
    while (!s.empty() && (std::isspace(static_cast<unsigned char>(s.back())) || s.back() == '"')) s.pop_back();
    if (truncated) {
        const auto end = s.find_last_of(".!?");
        if (end != std::string::npos && end > 15) s.resize(end + 1);
        else s += "...";
    }
    return s;
}

} // namespace ai
