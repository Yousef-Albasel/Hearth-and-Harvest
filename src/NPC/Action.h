#pragma once
#include <deque>
#include <string>
#include <glm/glm.hpp>

// One unit of work on one tile. The engine plans jobs and rechecks the tile on arrival.
// Farm jobs (Water..Till) act on a plot tile and play the tool animation.
// Activities (Store onward) walk to a place and stay there for `hours` of game time.
// UseSpot: an activity spot (bench, chopping block, fishing spot...); Eat: a meal at home;
// Chase: run at crows or a thief to scare them off; Visit: go somewhere and stay (agreed in conversation).
enum class JobType { Water, Harvest, Plant, Clear, Till, Store, Rest, Sleep, Chat,
    FetchCrops, SellCrops, BuySeeds, VisitTavern, Serve, UseSpot, Eat, Chase, Visit };

struct Job {
    JobType type = JobType::Water;
    int x = 0, z = 0;      // tile coordinates
    float hours = 0;       // activities: game hours to stay (Sleep hides the NPC indoors)
    float endHour = -1;    // activities: when >= 0, stay until this hour of day instead (counted from arrival)
    glm::vec3 lookAt{0};   // activities: what to face on arrival (the barn, the plaza, a stall)
    glm::vec3 spot{0};     // activities: exact place to stand (a tavern seat) instead of the tile center
    int count = 0, price = 0; // market and tavern: how many to buy, coins each (fixed when planned)
    // Needs-based planning (see UtilityPlanner.h):
    std::string label;     // what the villager is doing, for people ("Fish at the pond"); "" uses JobName
    std::string kind;      // UseSpot: the activity kind id
    int spotIndex = -1;    // UseSpot: index into Scene::spots (reserved while held)
    float fills[4] = {};   // need gains when the activity ends (NeedCount entries, see Needs.h)
    std::string chore;     // chore marked done when the activity ends
    int earn = 0;          // coins earned when the activity ends
    bool seated = false;   // sit down for the activity
    // Set by the scene from activities.json, for the villager's model:
    std::string clip;      // clip to play while working or staying ("" = the state's clip)
    std::string prop;      // hand prop id ("" = empty hands)
};

inline const char* JobName(JobType type) {
    switch(type) {
    case JobType::Water: return "Water";
    case JobType::Harvest: return "Harvest";
    case JobType::Plant: return "Plant";
    case JobType::Clear: return "Clear";
    case JobType::Till: return "Till";
    case JobType::Store: return "Store crops";
    case JobType::Rest: return "Rest at home";
    case JobType::Sleep: return "Sleep";
    case JobType::Chat: return "Chat at the plaza";
    case JobType::FetchCrops: return "Fetch crops from the barn";
    case JobType::SellCrops: return "Sell crops at the market";
    case JobType::BuySeeds: return "Buy seeds at the market";
    case JobType::VisitTavern: return "Visit the tavern";
    case JobType::Serve: return "Serve customers";
    case JobType::UseSpot: return "Activity";
    case JobType::Eat: return "Eat at home";
    case JobType::Chase: return "Chase off";
    case JobType::Visit: return "Go somewhere";
    }
    return "?";
}

inline bool IsActivity(JobType type) { return type >= JobType::Store; }

using JobQueue = std::deque<Job>;
