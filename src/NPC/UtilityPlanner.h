#pragma once
#include "JobPlanner.h"
#include "Activities.h"
#include "Needs.h"
#include <string>
#include <vector>

// Needs-based planning (utility AI) for farmers. Every option the villager could take right now
// gets a score from its needs, its persona drives, the time of day and the state of its farm;
// the best one becomes the plan and the job queue carries it out. No randomness except a small
// per-plan jitter (from `seed`) so villagers with the same needs don't move in lockstep.
//
//   sleep    energy and the hour (forced 22:00-06:00)
//   eat      hunger: the tavern when open, affordable and a seat is free; otherwise a meal at home
//   chat     social: the plaza, or walk over to a friend who is idle
//   farm     the urgency of the farm (dry crops first, then ripe ones, withered, sowing, tilling)
//   sell/buy money: sell when holding crops, buy seeds when plots wait for them
//   spots    each activity kind with a free spot (bench, fishing, chopping wood...): need fills,
//            overdue chores, persona likes, minus the walk
//   protect  crows or a fox on the villager's own field
//   rest     rest at home, longer the more tired; an empty energy bar makes it win over work
//   store    carrying crops: take the crate to the barn (other plans drop it there first)
// Each need adds urge (grows as it drains) and, below 0.3, a steep "critical" bonus
// (Needs::Critical), so a starving or exhausted villager always looks after itself first.
// The daily goal (an LLM hook, see Needs.h) adds its bonus to the matching option.

struct SpotOffer {        // the nearest free spot of one kind
    int index = -1;
    std::string kind;
    glm::ivec2 tile{-1};
    glm::vec3 spot{0}, look{0};
    float distance = 0;   // world units
};
struct FriendOffer {      // an awake villager this one could walk over to
    std::string id, name;
    glm::ivec2 tile{-1};
    glm::vec3 position{0};
    float distance = 0;
};

struct PlanContext {
    const NPCTraits* traits = nullptr;
    const Farm* farm = nullptr;
    const Economy* economy = nullptr;
    const ActivityLibrary* library = nullptr;
    Needs needs;
    Chores chores;
    Drives drives;
    DailyGoal goal;
    glm::vec3 position{0};
    VillagePlaces places;     // home, barn, plaza, the stall the merchant keeps, a free tavern seat (or none)
    DayState day;
    double now = 0;           // GameClock::totalHours
    std::vector<SpotOffer> spots;
    std::vector<FriendOffer> friends;
    int plazaCompany = 0;     // neighbours at, or walking to, the plaza chat circle
    bool fieldRaided = false; // crows or a fox on this villager's plot
    glm::ivec2 raidTile{-1};
    glm::vec3 raidAt{0};
    unsigned seed = 0;
};

struct ScoredOption {
    std::string id, label;    // "fish", "Fish at the pond"
    float score = 0;
    std::vector<Job> jobs;
};

// Feasible options, best first. Never empty when the villager has a home.
std::vector<ScoredOption> ScoreOptions(const PlanContext& context);

// Persona drives: the optional "drives"/"likes" of the persona, else derived from its traits
// (friendliness -> social, greed -> money, leisure favourite -> its option).
Drives DrivesFor(const NPCTraits& traits);

// 0..1: how much the farm needs its farmer now (dry crops weigh most).
float FarmUrgency(const NPCTraits& traits, const Farm& farm);
