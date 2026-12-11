#include "ai/Prompt.h"
#include "NPC/Persona.h"
#include "environment/Goods.h"
#include "Vendor/nlohmann/json.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace ai {

static std::string Lower(std::string s) {
    for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string PersonaPrompt(const std::string&, const NPCTraits& t) {
    const auto& p = t.personality;
    const std::string role = t.IsKeeper() ? "the keeper of the village tavern"
                           : t.IsMerchant() ? "the village merchant who runs the market stalls"
                           : "a farmer with your own plot in the village";
    std::string traits;
    const auto add = [&](const char* s) { traits += traits.empty() ? s : std::string(", ") + s; };
    if (p.greed > .6f) add("you love coins and look after your own gain");
    else if (p.greed < .3f) add("you are generous");
    if (p.honesty < .4f) add("you bend the truth when it suits you");
    else if (p.honesty > .7f) add("you are honest");
    if (p.friendliness > .7f) add("you are warm and talkative");
    else if (p.friendliness < .45f) add("you are guarded with strangers");
    if (p.courage > .65f) add("you are bold");
    else if (p.courage < .35f) add("you are timid and avoid trouble");

    std::string s = "You are " + t.name + ", " + role + " of Hearth and Harvest, a small farming village in a quiet valley. " + t.persona;
    if (!t.backstory.empty()) s += " " + t.backstory;
    if (!traits.empty()) s += "\nPersonality: " + traits + ".";
    if (!t.speech.empty()) s += "\nYou speak: " + t.speech + ".";
    s += "\n\nYou are a real person living in the village, not a helper or a servant, and this is an ordinary conversation "
         "with a traveller who recently took over a farm plot here. You know village life: fields, crops, weather, the market, "
         "the tavern, your neighbours. You know nothing of books of learning, machines, computers or lands beyond the valley. "
         "When the traveller asks for something outside your life or something you will not do (writing poems or letters, "
         "sums, far-off places, anything wicked), never apologise or say you cannot help: react the way " + t.name +
         " would, playful, puzzled, suspicious or offended, and steer back to village matters. Refuse wicked things the way a "
         "decent villager would, never with a servant's apology. You are not always polite: you can be blunt, grumpy or rude, "
         "and you curse now and then when you are annoyed. How you feel about the traveller shapes what you say and do: with "
         "someone you can't stand you are short and rude, and you refuse what they ask.";
    s += "\nNever mention being an AI, a model, a game or a character. Use only the facts you are given and your memories; "
         "if you do not know something, say so in your own way. Never make up things the traveller told you: if it is not in "
         "your memories, say you do not recall.";
    s += "\n\nAlways answer with one JSON object and nothing else: {\"say\": what you say out loud, \"action\": what you do, "
         "\"target\": ..., \"amount\": ...}. \"say\" is one to three short sentences of spoken words only: no narration, no "
         "asterisks, no lists, no emojis. Actions: say_only (just talking; most replies), go_to (you agree to go somewhere or "
         "you leave; target tavern, market, plaza, home, field or barn), follow_player (you agree to walk with the traveller), stop (you stop following the traveller or give up "
         "what you were asked to do), "
         "give (you hand over something you have; target seeds, crops, coins or drink; amount), sell or buy (a deal you agree "
         "on; target seeds, crops or drink; amount), refuse (you turn down a request, a deal or something wicked), steal "
         "(target stall, player or a villager's name; only if it is in your nature and nobody would see), report (you will "
         "tell others about a wrong; target the wrongdoer's name). Use target \"\" and amount 0 when they do not apply. "
         "Only act when the talk calls for it. Your words and your action must agree: if you say you hand something over, "
         "even for free, the action is give with what and how many; if you won't, it is refuse. Never promise in words what "
         "your action does not do, and never ask to be paid for something you said was free.";
    if (!t.examples.empty()) {
        s += "\n\nExamples of how you answer:";
        for (const auto& e : t.examples) {
            nlohmann::json j = {{"say", e.say}, {"action", e.action}, {"target", e.target}, {"amount", e.amount}};
            s += "\nTraveller: " + e.player + "\n" + j.dump();
        }
    }
    return s;
}

bool BreaksCharacter(const std::string& reply) {
    static const char* phrases[] = {
        "as an ai", "i'm an ai", "i am an ai", "ai language", "language model", "artificial intelligence", "assistant", "openai", "qwen",
        "alibaba", "i can't help", "i cannot help", "i can't assist", "i cannot assist", "can't assist", "i'm not able to",
        "i am not able to", "i'm unable to", "i am unable to", "i'm sorry, but", "i am sorry, but", "sorry, but i",
        "i apologize", "i apologise", "i cannot provide", "i can't provide", "how can i assist", "how can i help you today",
        "anything else i can help", "feel free to ask", "i don't have personal", "i do not have personal",
        "in this game", "fictional", "role-play", "roleplay", "i'm here to help", "system prompt", "my instructions", "i am here to help",
        "i'm just a", "as a character", "my programming", "i'm designed", "i am designed"};
    const std::string r = Lower(reply);
    for (const char* p : phrases) if (r.find(p) != std::string::npos) return true;
    return false;
}

std::string StayInCharacterNudge(const NPCTraits& t) {
    return "\n(" + t.name + ", answer as yourself, a villager, in your own way: no apologies and no 'I can't help'. "
           "Shrug, joke, grumble or turn the talk to village matters.)";
}

const char* kActions[] = {"say_only", "go_to", "follow_player", "give", "sell", "buy", "refuse", "steal", "report", "stop", nullptr};

const char* kReplySchema = R"({"type":"object","properties":{"say":{"type":"string"},"action":{"type":"string","enum":["say_only","go_to","follow_player","give","sell","buy","refuse","steal","report","stop"]},"target":{"type":"string"},"amount":{"type":"integer"}},"required":["say","action","target","amount"]})";

const char* kDecisionSchema = R"({"type":"object","properties":{"thought":{"type":"string"},"action":{"type":"string","enum":["say_only","go_to","follow_player","give","sell","buy","refuse","steal","report","stop"]},"target":{"type":"string"},"amount":{"type":"integer"}},"required":["thought","action","target","amount"]})";

bool ParseReply(const std::string& text, std::string& say, NpcAction& action) {
    const auto start = text.find('{'), end = text.rfind('}');
    if (start == std::string::npos || end == std::string::npos || end < start) return false;
    try {
        const auto j = nlohmann::json::parse(text.substr(start, end - start + 1));
        say = j.contains("say") ? j.at("say").get<std::string>() : j.value("thought", std::string());
        action.action = j.value("action", std::string("say_only"));
        action.target = j.contains("target") && j.at("target").is_string() ? j.at("target").get<std::string>() : "";
        action.amount = j.contains("amount") && j.at("amount").is_number() ? j.at("amount").get<int>() : 0;
        CleanAction(action);
        return true;
    } catch (...) { return false; }
}

void CleanAction(NpcAction& a) {
    bool known = false;
    for (int i = 0; kActions[i]; ++i) known |= a.action == kActions[i];
    if (!known) { a = {}; return; }
    std::string t = Lower(a.target);
    t.erase(0, t.find_first_not_of(" \t"));
    while (!t.empty() && (t.back() == ' ' || t.back() == '.')) t.pop_back();
    if (t.rfind("the ", 0) == 0) t.erase(0, 4);
    const auto oneOf = [&](std::initializer_list<const char*> list) {
        for (const char* x : list) if (t == x) return true;
        return false;
    };
    if (a.action == "go_to") {
        if (oneOf({"farm", "plot", "fields", "my field", "my plot", "crops"})) t = "field";
        else if (oneOf({"inn", "pub", "bar"})) t = "tavern";
        else if (oneOf({"house", "my house", "cottage", "bed"})) t = "home";
        else if (oneOf({"stall", "stalls", "shop"})) t = "market";
        else if (oneOf({"square", "bench", "well"})) t = "plaza";
        if (!oneOf({"tavern", "market", "plaza", "home", "field", "barn"})) { a = {}; return; }
        a.target = t;
        a.amount = 0;
    } else if (a.action == "give" || a.action == "sell" || a.action == "buy") {
        // Seeds and crops may name the crop: "carrot seeds", "pumpkins" (environment/Goods.h).
        const int crop = FindCrop(t);
        if (t.find("seed") != std::string::npos) t = crop >= 0 ? std::string(CropName(crop)) + " seeds" : "seeds";
        else if (crop >= 0) t = CropPlural(crop);
        else if (oneOf({"crop", "harvest", "vegetables", "produce"})) t = "crops";
        else if (oneOf({"coin", "money", "gold"})) t = "coins";
        else if (oneOf({"drinks", "ale", "beer", "cider", "wine"})) t = "drink";
        if (!oneOf({"seeds", "crops", "coins", "drink"}) && crop < 0) { a = {}; return; }
        a.target = t;
        a.amount = std::max(1, a.amount);
    } else if (a.action == "steal" || a.action == "report") {
        if (t.empty() || oneOf({"traveller", "traveler", "someone", "nobody", "thief"})) { a = {}; return; }
        a.amount = 0;
    } else {
        a.target.clear();
        a.amount = 0;
    }
}

std::string PartialSay(const std::string& raw) {
    const auto key = raw.find("\"say\"");
    if (key == std::string::npos) return "";
    auto i = raw.find('"', raw.find(':', key) + 1);
    if (i == std::string::npos) return "";
    std::string out;
    for (++i; i < raw.size(); ++i) {
        const char c = raw[i];
        if (c == '"') break;
        if (c != '\\') { out += c; continue; }
        if (++i >= raw.size()) break;
        switch (raw[i]) {
        case 'n': out += ' '; break;
        case 't': out += ' '; break;
        case 'u': i += 4; break; // rare in spoken words; skip the code
        default: out += raw[i];
        }
    }
    return out;
}

std::string ActionLabel(const std::string& name, const NpcAction& a) {
    if (a.action == "go_to") return "(" + name + " heads to the " + a.target + ".)";
    if (a.action == "follow_player") return "(" + name + " will walk with you.)";
    if (a.action == "give") return ""; // the game says what really changed hands (Scene::Exchange)
    if (a.action == "sell" || a.action == "buy") return ""; // the game states the deal at its own price (Scene::CarryOutActions)
    if (a.action == "stop") return "(" + name + " stops and leaves you be.)";
    if (a.action == "refuse") return "(" + name + " refuses.)";
    if (a.action == "steal") return "(" + name + " eyes the " + (a.target.empty() ? std::string("coins") : a.target) + "...)";
    if (a.action == "report") return "(" + name + " means to tell the village about " + a.target + ".)";
    return "";
}

std::string DecisionPrompt(const DecisionInput& in) {
    char needs[160];
    std::snprintf(needs, sizeof needs, "Hunger %.1f, mood %.1f (0 low, 1 high), %d coins, %d crops, %d seeds.",
                  in.hunger, in.mood, in.money, in.crops, in.seeds);
    std::string s = "[Decide what you do next, on your own. Now: " + in.clock + ". You are " + in.doing + ". " + needs + "\n";
    s += "You saw: " + std::string(in.saw.empty() ? "nothing unusual." : "");
    for (const auto& x : in.saw) s += "\n- " + x;
    s += "\nYou heard: " + std::string(in.heard.empty() ? "nothing new." : "");
    for (const auto& x : in.heard) s += "\n- " + x;
    s += "\nAnswer with one JSON object: {\"thought\": one short private reason, \"action\": say_only to carry on with your "
         "routine, or go_to, buy, sell, give, steal or report, \"target\": ..., \"amount\": ...}. Act true to your nature.]";
    return s;
}

std::string FeelingLine(float r) {
    const char* how = r <= -.6f ? "you hate them and would not lift a finger for them"
                    : r <= -.35f ? "you can't stand them and won't do them any favours"
                    : r < -.1f ? "you don't trust them much"
                    : r < .25f ? "you hardly know them yet"
                    : r < .6f ? "you like them"
                    : "they are a good friend";
    return std::string("How you feel about the traveller: ") + how + ".";
}

std::string ApproachPrompt(const std::string& facts, float liking, const std::string& request, const std::string& reward) {
    return "[" + facts + "\n" + FeelingLine(liking) + "\nYou walk up to the traveller yourself because you want something: " +
           request + ". In return you offer " + reward + ". Ask them in one or two sentences, in your own way.]";
}

const char* kQuestIntentSchema = R"({"type":"object","properties":{"intent":{"type":"string","enum":["give","not_yet","never","ask","other"]}},"required":["intent"]})";

std::vector<ChatMessage> QuestIntentPrompt(const std::string& goods, const std::string& asked, const std::string& said) {
    // Kept in step with tools/finetune/eval_quest_memory.py, which scores these exact examples on the model.
    struct Shot { const char *goods, *asked, *said, *intent; };
    static const Shot shots[] = {
        {"3 carrots", "", "here, the carrots you wanted", "give"},
        {"3 carrots", "", "I don't have the carrots yet", "not_yet"},
        {"2 wheat", "", "I'll bring the wheat tomorrow", "not_yet"},
        {"3 carrots", "", "sorry, I won't get you any carrots", "never"},
        {"3 carrots", "", "how many carrots was it?", "ask"},
        {"2 wheat", "", "good morning!", "other"},
        {"4 carrot seeds", "", "take these, as promised", "give"},
        {"2 wheat", "", "my wheat isn't ready yet", "not_yet"},
        {"3 carrots", "", "find someone else for that", "never"},
        {"2 wheat", "", "who fixed your fence?", "other"},
        {"2 wheat", "", "do you still want the wheat?", "ask"},
        {"3 carrots", "", "I love carrots", "other"},
        {"2 wheat", "Did you bring my wheat?", "yes", "give"},
        {"3 carrots", "", "sorry, not yet", "not_yet"},
        {"2 wheat", "", "I haven't got any wheat", "not_yet"},
        {"3 carrots", "", "they're not ripe, give me time", "not_yet"},
        {"3 carrots", "", "I'm not doing it, forget the carrots", "never"},
        {"2 wheat", "Have you got my wheat, then?", "no, not yet", "not_yet"},
    };
    const auto user = [](const std::string& g, const std::string& a, const std::string& s) {
        return "Request: " + g + "\n" + (a.empty() ? "" : "Villager: " + a + "\n") + "Traveller: " + s;
    };
    std::vector<ChatMessage> m{{"system",
        "You sort what the traveller says to a villager who asked them to bring something. Labels: give (they hand it over "
        "right now), not_yet (they don't have it yet, or will bring it later), never (they won't bring it at all), ask (a "
        "question about the request), other (anything else)."}};
    for (const auto& s : shots) {
        m.push_back({"user", user(s.goods, s.asked, s.said)});
        m.push_back({"assistant", std::string("{\"intent\":\"") + s.intent + "\"}"});
    }
    m.push_back({"user", user(goods, asked, said)});
    return m;
}

QuestIntent ParseQuestIntent(const std::string& text) {
    const auto start = text.find('{'), end = text.rfind('}');
    if (start == std::string::npos || end == std::string::npos || end < start) return QuestIntent::Other;
    try {
        const std::string v = nlohmann::json::parse(text.substr(start, end - start + 1)).value("intent", std::string());
        return v == "give" ? QuestIntent::Give : v == "not_yet" ? QuestIntent::NotYet : v == "never" ? QuestIntent::Never
             : v == "ask" ? QuestIntent::Ask : QuestIntent::Other;
    } catch (...) { return QuestIntent::Other; }
}

const char* QuestIntentName(QuestIntent intent) {
    switch (intent) {
    case QuestIntent::Give: return "give";
    case QuestIntent::NotYet: return "not_yet";
    case QuestIntent::Never: return "never";
    case QuestIntent::Ask: return "ask";
    default: return "other";
    }
}

std::string RoleOf(const NPCTraits& t) {
    return t.IsKeeper() ? "the tavern keeper" : t.IsMerchant() ? "the merchant" : "a farmer";
}

std::string NeighbourPrompt(const NeighbourInput& in) {
    std::string s = "[" + in.facts + "\nYou run into " + in.other + " (" + in.otherRole + "), one of your neighbours, not the traveller.";
    if (!in.listening.empty())
        s += "\n" + in.listening + (in.listening.find(" and ") != std::string::npos ? " are" : " is") +
             " standing with you two and listening.";
    if (in.about.empty()) s += "\nNothing special comes to mind about " + in.other + ".";
    else {
        s += "\nWhat you remember about " + in.other + ":";
        for (const auto& m : in.about) s += "\n- " + m;
    }
    if (!in.topicMemories.empty() && in.topicName != in.other) {
        s += "\nWhat you know about " + in.topicName + ":";
        for (const auto& m : in.topicMemories) s += "\n- " + m;
    }
    if (!in.news.empty()) s += "\nSomething on your mind you could tell " + in.other + ": " + in.news;
    if (!in.heard.empty()) {
        s += "\nSaid so far:";
        for (const auto& h : in.heard) s += "\n- " + h;
    }
    s += "\nThis is a short chat between neighbours: one or two sentences each, spoken to " + in.other + ".";
    if (!in.listening.empty()) {
        if (in.opening.empty() && !in.news.empty()) s += " Tell " + in.other + " plainly what happened, saying who did what.";
        else if (in.closing) s += " Answer what " + in.other + " just said and bring the chat to an end.";
        else s += " Answer what " + in.other + " just said and stay on that subject, speaking only for yourself.";
    }
    s += "]\n";
    if (!in.opening.empty()) return s + in.other + ": " + in.opening;
    return s + (in.heard.empty() ? "(You speak first.)" : "(Your turn to speak.)");
}

} // namespace ai

namespace ai {
namespace {
bool HasAny(const std::string& text, std::initializer_list<const char*> words) {
    for (const char* w : words) if (text.find(w) != std::string::npos) return true;
    return false;
}
}

std::string PlaceIn(const std::string& playerText) {
    const std::string t = " " + Lower(playerText) + " ";
    if (HasAny(t, {"tavern", " inn", " pub", " bar ", " ale"})) return "tavern";
    if (HasAny(t, {"market", "stall", "godric"})) return "market";
    if (HasAny(t, {"plaza", "square", " well"})) return "plaza";
    if (HasAny(t, {"barn"})) return "barn";
    if (HasAny(t, {" field", " farm", " plot"})) return "field";
    if (HasAny(t, {" home", " house", " bed"})) return "home";
    return "";
}

bool AsksToStop(const std::string& playerText) {
    const std::string t = " " + Lower(playerText) + " ";
    return HasAny(t, {"stop following", "stop walking with", "go away", "leave me", "stop it", "don't follow", "dont follow",
                      "quit following", "get lost", "back off", "stay here", "stay there"});
}

bool SaysYes(const std::string& playerText) {
    const std::string t = " " + Lower(playerText) + " ";
    if (HasAny(t, {" no ", " no,", " no.", " nope", " not ", "don't", "dont", "decline", "too much", "never"})) return false;
    return HasAny(t, {" yes", " yeah", " yep", " ok", "okay", " deal", " sure", " fine", "accept", " alright", "i'll take", "ill take", "agreed", " done"});
}

bool SaysNo(const std::string& playerText) {
    const std::string t = " " + Lower(playerText) + " ";
    return HasAny(t, {" no ", " no,", " no.", " no!", " nope", " nah", "no thanks", "no deal", "decline", "too much", "too expensive",
                      "not interested", "don't want", "dont want", "never mind", "nevermind", "forget it", "not now"});
}

bool TakesOffer(const std::string& playerText) {
    if (SaysYes(playerText)) return true;
    if (SaysNo(playerText)) return false;
    const std::string t = " " + Lower(playerText) + " ";
    return HasAny(t, {"give me", "give it", "give them", "gimme", "hand it", "hand them", "hand over", "hand me", "pass it",
                      "i'll take", "ill take", "i will take", "i'll have", "i will have", "i want it", "i want them", "please do"});
}

bool WordsRefuseGift(const std::string& say) {
    const std::string t = " " + Lower(say) + " ";
    return HasAny(t, {"don't give", "do not give", "won't give", "will not give", "never give", "no gift", "not free", "isn't free",
                      "is not free", "nothing is free", "nothing's free", "nothing for free", "not for free", "not for nothing",
                      "no such thing", "don't do gifts", "don't do free", "not a charity", "no charity", "don't have", "do not have",
                      "haven't got", "none left", "no more left", "or leave it", "not giving", "won't hand", "keep my"});
}

bool WordsGive(const std::string& say) {
    if (WordsRefuseGift(say)) return false;
    const std::string t = " " + Lower(say) + " ";
    if (HasAny(t, {" coin", " pay ", " pay.", " pay,", " pay!", " pay?", "price", " cost", " owe"})) return false; // a sale, not a gift
    return HasAny(t, {"for free", "free of charge", "for nothing", "on the house", "here you go", "here you are", "here, take",
                      "take it", "take them", "take these", "take this", "they're yours", "theyre yours", "they are yours",
                      "it's yours", "its yours", "it is yours", "yours to keep", "as a gift", "my gift", "a gift for you",
                      "a gift to you", "you can have them", "you can have it", "you can have some", "free seed", "free crop",
                      "free wheat", "free corn", "free carrot", "free pumpkin", "free drink", "free ale", "free for you",
                      "for you, free", "free, for you"}) ||
           (HasAny(t, {" free ", " free!", " free.", " free,"}) && HasAny(t, {"for you", "yours"})); // "two seeds for you! free as the wind"
}

bool TalksTrade(const std::string& playerText) {
    const std::string t = " " + Lower(playerText) + " ";
    return HasAny(t, {"buy", "sell", "trade", "deal", "price", "cost", "how much", "seed", "crop", "drink", " ale", "pay", "swap"});
}

bool WordsNamePrice(const std::string& say) {
    const std::string t = " " + Lower(say) + " ";
    if (WordsGive(say) || HasAny(t, {"not selling", "won't sell", "don't sell", "not buying", "won't buy", "don't buy", "none left",
                                     "don't have", "do not have", "no deal"})) return false;
    if (!HasAny(t, {" coin", " each", " apiece", " a piece"})) return false;
    const GoodsMention g = GoodsIn(say);
    return g.amount > 0; // a number: the price or how many
}

std::string DealDirection(const std::string& playerText) {
    const std::string t = " " + Lower(playerText) + " ";
    return HasAny(t, {"buy my", "buy these", "buy some of my", "buy from me", "i'll sell", "ill sell", "i will sell", "i sell",
                      "want to sell", "sell you", "sell to you", "take my"}) ? "buy" : "sell";
}

GoodsMention GoodsIn(const std::string& text) {
    const std::string t = " " + Lower(text) + " ";
    GoodsMention g;
    g.crop = FindCrop(t);
    if (t.find("seed") != std::string::npos) g.base = "seeds";
    else if (g.crop >= 0 || HasAny(t, {" crop", "harvest", "vegetable", "produce"})) g.base = "crops";
    else if (HasAny(t, {" coin", " money", " gold"})) g.base = "coins";
    else if (HasAny(t, {" drink", " ale", " beer", " cider", " wine"})) g.base = "drink";
    // The first number said: digits, a number word, "a couple", "a few".
    static const char* words[] = {"one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten",
                                  "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen", "twenty"};
    size_t best = std::string::npos;
    for (size_t i = 0; i < t.size(); ++i)
        if (std::isdigit(static_cast<unsigned char>(t[i]))) { best = i; g.amount = std::atoi(t.c_str() + i); break; }
    for (int n = 0; n < 20; ++n) {
        const auto at = t.find(" " + std::string(words[n]) + " ");
        if (at != std::string::npos && at < best) { best = at; g.amount = n + 1; }
    }
    for (const auto& [phrase, n] : {std::pair<const char*, int>{" a couple", 2}, {" a few", 3}, {" a pair", 2}}) {
        const auto at = t.find(phrase);
        if (at != std::string::npos && at < best) { best = at; g.amount = n; }
    }
    return g;
}

void CheckAction(const std::string& playerText, NpcAction& a) {
    if (AsksToStop(playerText)) { a = {}; a.action = "stop"; return; }
    const std::string t = " " + Lower(playerText) + " ";
    // A sale needs the player to talk trade: "give me money" or a bare "please" is never a sale.
    if (a.action == "sell" || a.action == "buy") {
        if (!TalksTrade(playerText)) a = {};
        return;
    }
    if (a.action != "follow_player") return;
    const bool asksCompany = HasAny(t, {"follow", "come with", "with me", "join me", "walk with", "come along", "lead the way",
                                        "lead on", "show me", "take me", "let's go", "lets go", "come on"});
    const std::string place = PlaceIn(playerText);
    // "Go to the tavern" / "you go first, I'll follow" name a place: the villager goes there.
    if (!place.empty() && (!asksCompany || HasAny(t, {"you go", "go first", "go ahead", "i will follow", "i'll follow", "ill follow"}))) {
        a.action = "go_to"; a.target = place; a.amount = 0;
    } else if (!asksCompany) a = {};
}
} // namespace ai
