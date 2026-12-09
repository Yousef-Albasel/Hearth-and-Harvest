#pragma once
#include <algorithm>
#include <map>
#include <string>

// What a villager wants right now. Each need is 0 (desperate) .. 1 (satisfied) and drains over
// game hours; activities fill them. Money is not stored here: it is read from the purse.
enum NeedIndex { NeedHunger, NeedEnergy, NeedSocial, NeedFun, NeedCount };
inline const char* NeedName(int need) {
    static const char* names[NeedCount] = {"hunger", "energy", "social", "fun"};
    return need >= 0 && need < NeedCount ? names[need] : "?";
}
inline int FindNeed(const std::string& name) {
    for (int i = 0; i < NeedCount; ++i) if (name == NeedName(i)) return i;
    return -1;
}

struct Needs {
    float value[NeedCount] = {.75f, .9f, .6f, .6f};
    // Drain per game hour while awake. Asleep: hunger drains slower and energy refills.
    // Sitting or resting: energy holds (the rest itself adds energy when it ends).
    static constexpr float drain[NeedCount] = {1 / 14.0f, 1 / 20.0f, 1 / 20.0f, 1 / 22.0f};
    void Pass(float hours, bool asleep, bool resting = false) {
        for (int i = 0; i < NeedCount; ++i) {
            float rate = -drain[i];
            if (asleep) rate = i == NeedEnergy ? 1 / 7.0f : i == NeedHunger ? -drain[i] * .4f : 0.0f;
            else if (resting && i == NeedEnergy) rate = 0;
            value[i] = std::clamp(value[i] + rate * hours, 0.0f, 1.0f);
        }
    }
    void Fill(const float amount[NeedCount]) {
        for (int i = 0; i < NeedCount; ++i) value[i] = std::clamp(value[i] + amount[i], 0.0f, 1.0f);
    }
    // 0 while the need is comfortable (at or above `low`) .. 1 when it is empty, smooth in between.
    // The planner adds this on top of the ordinary urge so an empty need beats any errand.
    float Critical(int need, float low = .3f) const {
        const float t = std::clamp((low - value[need]) / low, 0.0f, 1.0f);
        return t * t * (3 - 2 * t);
    }
    // The most desperate of hunger and energy (the needs that stop a villager working).
    float Exhaustion() const { return std::max(Critical(NeedHunger), Critical(NeedEnergy)); }
};

// Household chores come due again some hours after they were done (firewood, water).
struct Chores {
    std::map<std::string, double> lastDone; // chore -> game hours (GameClock::totalHours); missing: never
    // 0 just done .. 1 overdue.
    float Due(const std::string& chore, float everyHours, double now) const {
        const auto it = lastDone.find(chore);
        if (everyHours <= 0) return 0;
        const double since = it == lastDone.end() ? everyHours : now - it->second;
        return std::clamp(float(since / everyHours), 0.0f, 1.0f);
    }
};

// How much each need matters to this villager (persona): 1 average, 0.5 hardly, 2 a lot.
// Index NeedCount is money.
struct Drives {
    float weight[NeedCount + 1] = {1, 1, 1, 1, 1};
    std::map<std::string, float> likes; // activity kind or option id -> bonus (e.g. "fish": 0.3)
};
constexpr int DriveMoney = NeedCount;

// A goal for today that a language model may pick once a day ("go fishing", "visit Bram").
// The planner adds `bonus` to the option whose id (or activity kind) is `option`. Nothing sets
// this yet: it is the hook for the LLM's daily plan.
struct DailyGoal {
    std::string option;  // option id: "fish", "tavern", "chat", "farm", "sell", "visit:npc_03"...
    float bonus = 0;     // added to that option's score (0.5 makes it likely, 2 almost certain)
    std::string why;     // shown in the inspector
    int day = -1;        // GameClock::Day() it applies to; other days ignore it
};
