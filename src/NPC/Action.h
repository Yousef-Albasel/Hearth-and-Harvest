#pragma once
#include <deque>
#include <glm/glm.hpp>

// One unit of work on one tile. The engine plans jobs and rechecks the tile on arrival.
// Farm jobs (Water..Till) act on a plot tile and play the tool animation.
// Activities (VisitWell..Serve) walk to a place and stay there for `hours` of game time.
enum class JobType { Water, Harvest, Plant, Clear, Till, VisitWell, Store, Rest, Sleep, Chat,
    FetchCrops, SellCrops, BuySeeds, VisitTavern, Serve };

struct Job {
    JobType type = JobType::Water;
    int x = 0, z = 0;      // tile coordinates
    float hours = 0;       // activities: game hours to stay (Sleep hides the NPC indoors)
    float endHour = -1;    // activities: when >= 0, stay until this hour of day instead (counted from arrival)
    glm::vec3 lookAt{0};   // activities: what to face on arrival (the well, the barn, the plaza)
    glm::vec3 spot{0};     // activities: exact place to stand (a tavern seat) instead of the tile center
    int count = 0, price = 0; // market and tavern: how many to buy, coins each (fixed when planned)
};

inline const char* JobName(JobType type) {
    switch(type) {
    case JobType::Water: return "Water";
    case JobType::Harvest: return "Harvest";
    case JobType::Plant: return "Plant";
    case JobType::Clear: return "Clear";
    case JobType::Till: return "Till";
    case JobType::VisitWell: return "Visit the well";
    case JobType::Store: return "Store crops";
    case JobType::Rest: return "Rest at home";
    case JobType::Sleep: return "Sleep";
    case JobType::Chat: return "Chat at the plaza";
    case JobType::FetchCrops: return "Fetch crops from the barn";
    case JobType::SellCrops: return "Sell crops at the market";
    case JobType::BuySeeds: return "Buy seeds at the market";
    case JobType::VisitTavern: return "Visit the tavern";
    case JobType::Serve: return "Serve at the tavern";
    }
    return "?";
}

inline bool IsActivity(JobType type) { return type >= JobType::VisitWell; }

using JobQueue = std::deque<Job>;
