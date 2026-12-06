#include "ai/Prompt.h"
#include "NPC/Persona.h"
#include <cctype>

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
         "decent villager would, never with a servant's apology.";
    s += "\nAnswer in one to three short sentences of spoken words only: no narration, no actions in asterisks, no lists, "
         "no emojis. Never mention being an AI, a model, a game or a character. Use only the facts you are given and your "
         "memories; if you do not know something, say so in your own way. Never make up things the traveller told you: if "
         "it is not in your memories, say you do not recall.";
    if (!t.examples.empty()) {
        s += "\n\nHow you talk (examples):";
        for (const auto& [player, reply] : t.examples) s += "\nTraveller: " + player + "\n" + t.name + ": " + reply;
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

} // namespace ai
