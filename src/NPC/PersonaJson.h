#pragma once
#include "Persona.h"
#include "Vendor/nlohmann/json.hpp"
#include <limits>
#include <stdexcept>

inline void to_json(nlohmann::json& j, const NPCTraits& t) {
    j = {{"name",t.name},{"persona",t.persona},{"money",t.money},{"numCrops",t.numCrops},{"seeds",t.seeds},
        {"model",t.model},{"role",t.role},{"leisure",t.leisure},{"farm",{{"x",t.farm.x},{"z",t.farm.z},{"width",t.farm.width},{"height",t.farm.height}}},
        {"traits",{{"greed",t.personality.greed},{"honesty",t.personality.honesty},{"friendliness",t.personality.friendliness},{"courage",t.personality.courage}}}};
    if(!t.backstory.empty()) j["backstory"]=t.backstory;
    if(!t.speech.empty()) j["speech"]=t.speech;
    if(!t.drives.empty()) j["drives"]=t.drives;
    if(!t.likes.empty()) j["likes"]=t.likes;
    if(!t.examples.empty()) {
        j["examples"]=nlohmann::json::array();
        for(const auto& e:t.examples) {
            nlohmann::json x={{"player",e.player},{"reply",e.say},{"action",e.action}};
            if(!e.target.empty()) x["target"]=e.target;
            if(e.amount) x["amount"]=e.amount;
            j["examples"].push_back(x);
        }
    }
}
// name and persona are required; every other field falls back to its default.
inline void from_json(const nlohmann::json& j, NPCTraits& t) {
    const auto count = [](const nlohmann::json& obj, const char* field, int fallback) {
        if(!obj.contains(field)) return fallback;
        const auto& v = obj.at(field);
        if(!v.is_number_integer() || v.get<double>() < 0 || v.get<double>() > std::numeric_limits<int>::max())
            throw std::invalid_argument(std::string(field) + " must be a non-negative 32-bit integer");
        return v.get<int>();
    };
    NPCTraits parsed;
    parsed.name = j.at("name").get<std::string>();
    parsed.persona = j.at("persona").get<std::string>();
    parsed.money = count(j, "money", parsed.money);
    parsed.numCrops = count(j, "numCrops", parsed.numCrops);
    parsed.seeds = count(j, "seeds", parsed.seeds);
    parsed.model = j.value("model", parsed.model);
    parsed.role = j.value("role", parsed.role);
    parsed.leisure = j.value("leisure", parsed.leisure);
    if(j.contains("farm")) {
        const auto& f = j.at("farm");
        parsed.farm = {count(f,"x",0), count(f,"z",0), count(f,"width",0), count(f,"height",0)};
    }
    if(j.contains("traits")) {
        const auto& p = j.at("traits");
        const auto unit = [&](const char* field, float fallback) {
            if(!p.contains(field)) return fallback;
            const auto& v = p.at(field);
            if(!v.is_number() || v.get<double>() < 0 || v.get<double>() > 1)
                throw std::invalid_argument(std::string("traits.") + field + " must be a number from 0 to 1");
            return v.get<float>();
        };
        parsed.personality = {unit("greed", parsed.personality.greed), unit("honesty", parsed.personality.honesty),
            unit("friendliness", parsed.personality.friendliness), unit("courage", parsed.personality.courage)};
    }
    parsed.backstory = j.value("backstory", parsed.backstory);
    parsed.speech = j.value("speech", parsed.speech);
    if(j.contains("drives"))
        for(const auto& [need, weight] : j.at("drives").items()) {
            if(need!="hunger" && need!="energy" && need!="social" && need!="fun" && need!="money")
                throw std::invalid_argument("drives." + need + " is not a need (hunger, energy, social, fun, money)");
            parsed.drives[need] = weight.get<float>();
        }
    if(j.contains("likes")) parsed.likes = j.at("likes").get<std::vector<std::string>>();
    if(j.contains("examples"))
        for(const auto& e : j.at("examples"))
            parsed.examples.push_back({e.at("player").get<std::string>(), e.at("reply").get<std::string>(),
                e.value("action", std::string("say_only")), e.value("target", std::string()), e.value("amount", 0)});
    if(!parsed.Valid()) throw std::invalid_argument("NPC needs a name (1-128 bytes), persona (1-2048 bytes), a model id, a valid farm, role farmer|tavern_keeper|merchant and leisure plaza|tavern|home, drives 0.2-3");
    t = std::move(parsed);
}
