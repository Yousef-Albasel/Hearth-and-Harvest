#pragma once
#include "Action.h"
#include "Persona.h"
#include "environment/Goods.h"
#include <glm/glm.hpp>
#include <filesystem>
#include <string>
#include <vector>

class Farm;

// Rule-based planner: the first nonempty priority row inside the NPC's farm,
// nearest tiles first. A language model can later choose among these instead.
//   1. Water a dry growing crop   2. Water new seeds   3. Harvest
//   4. Clear withered crops        5. Plant (needs seeds)       6. Till grass inside the plot
std::vector<Job> PlanJobs(const NPCTraits& traits, const Farm& farm, glm::vec3 position, size_t maxJobs = 3);

// Village prices (coins) and opening hours, from assets/world/market.json. One crop type for now.
struct Economy {
    int seedPrice = 2, cropPrice = 5, drinkPrice = 3; // villagers' average prices (their planners)
    // Per crop: seed and sale price, growth speed. market.json "crops": {"carrot": {"seed": 3, "sell": 7, "stageHours": 7}}.
    CropInfo crops[CropTypeCount] = {{1, 3, 4}, {2, 5, 6}, {3, 7, 7}, {5, 12, 10}, {2, 6, 5}, {4, 10, 9}, {3, 8, 8}};
    int sellWhenHolding = 6;       // carried + barn crops that send a farmer to the market
    float sellAfterHour = 16;      // ...or any crops at all from this hour on
    float marketOpen = 8, marketClose = 18, tavernOpen = 10, tavernClose = 23;
    bool MarketOpen(float hour) const { return hour >= marketOpen && hour < marketClose; }
    bool TavernOpen(float hour) const { return hour >= tavernOpen && hour < tavernClose; }
};
// Defaults (and a message in error) when the file is missing or invalid.
Economy LoadEconomy(const std::filesystem::path& file, std::string& error);

// Places an NPC's day revolves around (tile coordinates, plus a point to face on arrival).
struct VillagePlaces {
    glm::ivec2 home{-1}, store{-1}, chat{-1}, market{-1};
    glm::vec3 homeLook{0}, storeLook{0}, chatLook{0}, marketLook{0};
    glm::vec3 chatSpot{0};      // exact place in the plaza chat circle (chatLook: its middle)
    // A tavern seat the scene reserved for this NPC tonight (tile -1: none).
    glm::ivec2 seat{-1};
    glm::vec3 seatSpot{0}, seatLook{0};
    // Tavern keeper: spots between the tables to tend. Merchant: his post at each market stall.
    std::vector<glm::ivec2> serveTiles;
    std::vector<glm::vec3> serveSpots, serveLooks; // where to stand, the table to face
};

// What the planner needs to know about the NPC's day besides its traits.
struct DayState {
    float hour = 8;            // hour of day
    int storedCrops = 0;       // crops this farmer keeps in the barn
    int day = 0;               // game day (evening choice changes daily)
    unsigned id = 0;           // stable per NPC (evening choice differs between NPCs)
};

enum class Leisure { Plaza, Tavern, Home };
// Tonight's evening for a farmer: a weighted pick, the persona's favourite three times as likely,
// the same all evening (deterministic per NPC and day).
Leisure EveningChoice(const NPCTraits& traits, int day, unsigned id);

// Plot tiles still waiting for a seed (tilled plots and grass the farmer will till).
int SeedsNeeded(const NPCTraits& traits, const Farm& farm);

// The daily routine of a farmer, by game hour, on top of PlanJobs:
//   21:00-06:00 sleep at home
//   19:00-21:00 the evening choice: chat at the plaza, sit at the reserved tavern seat
//               (open, affordable), or rest at home; the plaza when the tavern isn't possible
//   06:00-19:00 work:
//     market (open hours): sell when carried + barn crops >= sellWhenHolding or after sellAfterHour
//       (fetching barn crops first); buy seeds when seeds < SeedsNeeded and money allows
//       (keeping the price of a drink)
//     farm jobs; with nothing to farm, carry crops to the barn, otherwise rest at home up to an hour.
std::vector<Job> PlanDay(const NPCTraits& traits, const Farm& farm, glm::vec3 position,
    const VillagePlaces& places, const DayState& day, const Economy& economy);

// The tavern keeper: sleeps in the tavern until 07:00, waits at the door until opening,
// then tends the outdoor tables (a short stop at a table, then back to the door) until closing.
std::vector<Job> PlanKeeperDay(const VillagePlaces& places, const DayState& day, const Economy& economy);

// The merchant: sleeps at the inn 21:00-07:00, walks to his stall and waits for opening, then
// keeps one stall at a time (switching every two hours) until closing, then rests at the inn.
std::vector<Job> PlanMerchantDay(const VillagePlaces& places, const DayState& day, const Economy& economy);
// Which stall the merchant keeps at this hour (farmers go there to trade with him).
size_t MerchantStall(float hour, size_t stalls);

// World-space center of a tile, on the ground plane.
glm::vec3 TileCenter(const Farm& farm, int x, int z);
