#pragma once
#include "ai/LlmClient.h"
#include <string>
#include <vector>

struct NPCTraits;

// What the model is told about a villager. No Scene dependency, so the console checks
// and the training-data tools build exactly the prompt the game uses.
namespace ai {

// The fixed part of a villager's prompt: who they are, how they talk, the rules of the world,
// and a few example exchanges in their own voice (persona "examples"). Cached per villager.
std::string PersonaPrompt(const std::string& id, const NPCTraits& traits);

// True when a reply sounds like an assistant instead of a villager ("I can't help with that",
// "as an AI", "I'm sorry, but I cannot"...). Checked on the streamed text, so it can stop early.
bool BreaksCharacter(const std::string& reply);

// Added to the player's line when a reply broke character, before asking once more.
std::string StayInCharacterNudge(const NPCTraits& traits);

// ---- Tier 2: every conversational reply is one JSON object (locked format, see docs/llm-villagers.md) ----
//   {"say": "spoken words", "action": "say_only", "target": "", "amount": 0}
// actions: say_only | go_to | follow_player | stop | give | sell | buy | refuse | steal | report
//   go_to: target tavern|market|plaza|home|field|barn     give/sell/buy: target seeds|crops|coins|drink, or a crop: "carrot seeds", "pumpkins", amount
//   steal: target stall|player|<villager name>            report: target <villager name> (the wrongdoer)
// ---- Tier 3: once a game hour a villager decides on its own (DecisionPrompt) ----
//   {"thought": "one short private reason", "action": "...", "target": "", "amount": 0}
extern const char* kReplySchema;     // JSON schema llama-server turns into a grammar
extern const char* kDecisionSchema;
extern const char* kActions[];       // the nine action names, nullptr-terminated

struct NpcAction {
    std::string action = "say_only", target;
    int amount = 0;
};
// Parses a full reply. False when it is not valid JSON of the locked shape (say/thought may be empty).
// The action is cleaned with CleanAction.
bool ParseReply(const std::string& json, std::string& say, NpcAction& action);
// Makes an action something the game can carry out: go_to needs a place (tavern, market, plaza, home,
// field, barn; "farm" -> field, "inn" -> tavern...), give/sell/buy an item (seeds, crops, coins, drink)
// and an amount of at least 1, steal/report a target. Anything else becomes say_only.
void CleanAction(NpcAction& action);
// The "say" text of a reply that is still streaming in: everything after "say":" so far, unescaped.
std::string PartialSay(const std::string& raw);
// The game's own check of the model's pick against the player's words: "stop following me" is always
// stop; follow_player needs the player to ask for company, and becomes go_to when they name a place to go;
// sell/buy need the player to talk trade (asking for money is never a sale).
void CheckAction(const std::string& playerText, NpcAction& action);
std::string PlaceIn(const std::string& playerText); // "tavern", "market"... named in the text, or ""
bool AsksToStop(const std::string& playerText);
bool SaysYes(const std::string& playerText);         // "yes", "deal", "ok" without a "no"
bool SaysNo(const std::string& playerText);          // "no", "no thanks", "too much", "forget it"
// The player takes a deal on the table: a yes, or asking for it ("give me it", "hand them over", "I'll take it").
bool TakesOffer(const std::string& playerText);
// Keeping a villager's words and deeds in step. WordsGive: the words hand something over for nothing
// ("four seeds for free, for you", "here, take them") without turning it down or naming a price.
// WordsRefuseGift: the words turn a gift down ("I don't give gifts", "nothing is free").
bool WordsGive(const std::string& say);
bool WordsRefuseGift(const std::string& say);
// The player talks trade: buying, selling, a price ("give me money" or a bare "please" is not trade).
bool TalksTrade(const std::string& playerText);
// The villager's words put a price on goods ("two seeds, two coins each"), without turning the deal down.
bool WordsNamePrice(const std::string& say);
// Which way a deal the player talks about goes: "sell" (the villager sells: "sell me", "how much") or
// "buy" (the villager buys: "buy my crops", "I'll sell you").
std::string DealDirection(const std::string& playerText);
// Goods named in a line: base "seeds", "crops", "coins", "drink" or ""; crop -1 when none is named;
// amount 0 when no number is said ("4", "four", "a couple").
struct GoodsMention { std::string base; int crop = -1, amount = 0; };
GoodsMention GoodsIn(const std::string& text);
// What the player sees after the words: "(Bram heads to the tavern.)", or "" for say_only.
std::string ActionLabel(const std::string& name, const NpcAction& action);
// A villager's state for the hourly decision: needs, what it saw and heard, the time and the options.
struct DecisionInput {
    std::string clock;              // "Day 2, 23:00 (night)"
    std::string doing;              // "resting at home"
    float hunger = 0, mood = .5f;   // 0..1
    int money = 0, crops = 0, seeds = 0;
    std::vector<std::string> saw, heard; // short sentences, most recent last
};
std::string DecisionPrompt(const DecisionInput& in); // the user message; the system message is PersonaPrompt

// How the villager feels about the player, one line for the prompt ("How you feel about the traveller: ...").
// liking: -1..1 (Dialogue::Relationship). At -0.35 and below the game refuses their requests anyway.
std::string FeelingLine(float liking);
// A villager walking up to the player on their own to ask for something (a quest). facts: WorldFacts.
// request: "3 crops from your harvest"; reward: "8 coins". The answer is a reply JSON, normally say_only.
std::string ApproachPrompt(const std::string& facts, float liking, const std::string& request, const std::string& reward);

// ---- What the player's words mean for a villager's request (src/scene/Quests.cpp), sorted by the model ----
// The player's inventory decides whether anything changes hands; this only says what the words meant, so the
// game and the villager can follow: give (hands it over now), not_yet (doesn't have it yet, will bring it later),
// never (won't bring it at all), ask (a question about the request), other. A short few-shot prompt with its own
// cache slot, answered as {"intent": "..."}; checked against your fine-tune with tools/finetune/eval_quest_memory.py.
enum class QuestIntent { Other, Give, NotYet, Never, Ask };
extern const char* kQuestIntentSchema;
// goods: "4 pumpkins"; asked: the villager's last words ("" when none); said: the player's line.
std::vector<ChatMessage> QuestIntentPrompt(const std::string& goods, const std::string& asked, const std::string& said);
QuestIntent ParseQuestIntent(const std::string& json); // Other when it is not one of the labels
const char* QuestIntentName(QuestIntent intent);

// ---- Villagers talking to each other: same system prompt and reply JSON, the other villager instead of the traveller ----
struct NeighbourInput {
    std::string facts;               // the speaker's live world facts (Dialogue::WorldFacts)
    std::string other, otherRole;    // "Bram", "the tavern keeper"
    std::vector<std::string> about;  // the speaker's memories of the other villager, oldest first
    std::string news;                // something the speaker could pass on ("" = nothing in particular)
    std::string opening;             // the words the speaker answers, said by `other`; "" = the speaker starts the chat
    // A group chat (three or four villagers). `other` is the one the speaker answers (whoever spoke last);
    // listening: the rest, "Bram and Wren"; heard: what was said before `opening`, "Bram: words" or "You: words".
    std::string listening;
    std::vector<std::string> heard;
    // What the talk is about: someone the news or topic concerns ("Wren", "the traveller") and the
    // speaker's own memories of them, so a reply can add something real instead of filler.
    std::string topicName;
    std::vector<std::string> topicMemories;
    bool closing = false;            // a group chat's last line: answer and bring the chat to an end
};
// The first user message of a chat between neighbours. Later turns are just "Bram: words". With only
// `other` and `opening` this is exactly the two-villager shape the fine-tuned model was trained on;
// a group chat keeps that shape (one neighbour addressed, their last words at the end) and adds who
// else is listening and what was said before.
std::string NeighbourPrompt(const NeighbourInput& in);
std::string RoleOf(const NPCTraits& traits); // "a farmer", "the tavern keeper", "the merchant"

} // namespace ai
