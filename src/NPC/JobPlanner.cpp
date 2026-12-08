#include "JobPlanner.h"
#include "environment/Farm.h"
#include "Vendor/nlohmann/json.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <stdexcept>

glm::vec3 TileCenter(const Farm& farm, int x, int z) {
    const auto& terrain = farm.GetTerrain();
    const float size = terrain.GetTileSize(), half = terrain.GetHalfSize();
    return {-half + (x + .5f) * size, 0, -half + (z + .5f) * size};
}

static int Priority(const Tile& tile, const NPCTraits& traits, JobType& job) {
    switch(tile.type) {
    case TileType::Growing: if(tile.crop.waterLevel <= .25f) { job = JobType::Water; return 0; } break;
    case TileType::Seeded: job = JobType::Water; return 1;
    case TileType::Grown: job = JobType::Harvest; return 2;
    case TileType::Withered: job = JobType::Clear; return 3;
    case TileType::Plot: if(traits.seeds > 0) { job = JobType::Plant; return 4; } break;
    case TileType::Grass: job = JobType::Till; return 5;
    default: break;
    }
    return -1;
}

std::vector<Job> PlanJobs(const NPCTraits& traits, const Farm& farm, glm::vec3 position, size_t maxJobs) {
    const auto& terrain = farm.GetTerrain();
    const int n = terrain.GetNumTiles();
    int best = 6;
    std::vector<Job> jobs;
    const auto reachable = farm.ReachableFrom(position); // jobs on tiles nobody can walk to are skipped
    for(int z = std::max(0, traits.farm.z); z < std::min(n, traits.farm.z + traits.farm.height); ++z)
    for(int x = std::max(0, traits.farm.x); x < std::min(n, traits.farm.x + traits.farm.width); ++x) {
        const Tile* tile = terrain.GetTile(x, z);
        JobType type;
        const int priority = tile ? Priority(*tile, traits, type) : -1;
        if(priority < 0 || priority > best) continue;
        if(!reachable[size_t(z) * n + x]) continue;
        if(priority < best) { best = priority; jobs.clear(); }
        jobs.push_back({type, x, z});
    }
    const auto distance = [&](const Job& j) {
        const auto c = TileCenter(farm, j.x, j.z);
        return (c.x - position.x) * (c.x - position.x) + (c.z - position.z) * (c.z - position.z);
    };
    std::sort(jobs.begin(), jobs.end(), [&](const Job& a, const Job& b) {
        const float da = distance(a), db = distance(b);
        if(da != db) return da < db;
        return a.z != b.z ? a.z < b.z : a.x < b.x;
    });
    // Planting several tiles needs that many seeds.
    if(!jobs.empty() && jobs.front().type == JobType::Plant) maxJobs = std::min<size_t>(maxJobs, traits.seeds);
    if(jobs.size() > maxJobs) jobs.resize(maxJobs);
    return jobs;
}

Economy LoadEconomy(const std::filesystem::path& file, std::string& error) {
    Economy e;
    try {
        std::ifstream in(file);
        if(!in) throw std::runtime_error("cannot open " + file.string());
        const auto j = nlohmann::json::parse(in);
        const auto price = [&](const nlohmann::json& o, const char* key, int fallback) {
            return std::clamp(o.value(key, fallback), 0, 1000);
        };
        const auto hours = [](const nlohmann::json& o, float& open, float& close) {
            if(!o.contains("open")) return;
            open = std::clamp(o.at("open").at(0).get<float>(), 0.0f, 24.0f);
            close = std::clamp(o.at("open").at(1).get<float>(), open, 24.0f);
        };
        e.seedPrice = price(j, "seedPrice", e.seedPrice);
        e.cropPrice = price(j, "cropPrice", e.cropPrice);
        e.sellWhenHolding = std::max(1, price(j, "sellWhenHolding", e.sellWhenHolding));
        e.sellAfterHour = std::clamp(j.value("sellAfterHour", e.sellAfterHour), 0.0f, 24.0f);
        hours(j, e.marketOpen, e.marketClose);
        if(j.contains("crops")) for(int i=0;i<CropTypeCount;++i) {
            if(!j.at("crops").contains(CropName(i))) continue;
            const auto& c=j.at("crops").at(CropName(i));
            auto& info=e.crops[i];
            info.seedPrice=std::max(1,price(c,"seed",info.seedPrice));
            info.sellPrice=std::max(1,price(c,"sell",info.sellPrice));
            info.stageHours=std::clamp(c.value("stageHours",info.stageHours),.5f,48.0f);
        }
        if(j.contains("tavern")) {
            e.drinkPrice = price(j.at("tavern"), "drinkPrice", e.drinkPrice);
            hours(j.at("tavern"), e.tavernOpen, e.tavernClose);
        }
    } catch(const std::exception& ex) { error = ex.what(); e = Economy{}; }
    return e;
}

Leisure EveningChoice(const NPCTraits& traits, int day, unsigned id) {
    const Leisure options[] = {Leisure::Plaza, Leisure::Tavern, Leisure::Home};
    const char* names[] = {"plaza", "tavern", "home"};
    int weights[3], total = 0;
    for(int i = 0; i < 3; ++i) total += weights[i] = traits.leisure == names[i] ? 3 : 1;
    uint32_t h = uint32_t(day) * 2654435761u ^ (id + 1) * 40503u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    int pick = int(h % uint32_t(total));
    for(int i = 0; i < 3; ++i) { if(pick < weights[i]) return options[i]; pick -= weights[i]; }
    return Leisure::Plaza;
}

int SeedsNeeded(const NPCTraits& traits, const Farm& farm) {
    const auto& terrain = farm.GetTerrain();
    int needed = 0;
    for(int z = traits.farm.z; z < traits.farm.z + traits.farm.height; ++z)
    for(int x = traits.farm.x; x < traits.farm.x + traits.farm.width; ++x) {
        const Tile* tile = terrain.GetTile(x, z);
        if(tile && (tile->type == TileType::Plot || tile->type == TileType::Grass)) ++needed;
    }
    return needed;
}

// hours: how long to stay; endHour >= 0 instead stays until that hour, however long the walk took.
static std::vector<Job> Activity(JobType type, glm::ivec2 tile, float hours, glm::vec3 look, float endHour = -1) {
    std::vector<Job> jobs;
    if(tile.x >= 0) jobs.push_back({type, tile.x, tile.y, std::max(hours, .05f), endHour, look});
    return jobs;
}

std::vector<Job> PlanDay(const NPCTraits& traits, const Farm& farm, glm::vec3 position,
    const VillagePlaces& places, const DayState& day, const Economy& economy) {
    const float hour = day.hour;
    if(hour >= 21 || hour < 6)
        return Activity(JobType::Sleep, places.home, 0, places.homeLook, 6);
    if(hour >= 19) {
        const Leisure choice = EveningChoice(traits, day.day, day.id);
        if(choice == Leisure::Tavern && places.seat.x >= 0 && economy.TavernOpen(hour) && traits.money >= economy.drinkPrice) {
            auto jobs = Activity(JobType::VisitTavern, places.seat, 0, places.seatLook, 21);
            jobs[0].spot = places.seatSpot;
            jobs[0].price = economy.drinkPrice;
            return jobs;
        }
        if(choice == Leisure::Home) return Activity(JobType::Rest, places.home, 0, places.homeLook, 21);
        return Activity(JobType::Chat, places.chat, 0, places.chatLook, 21);
    }
    if(places.market.x >= 0 && economy.MarketOpen(hour)) {
        const int crops = traits.numCrops + day.storedCrops;
        if(crops > 0 && (crops >= economy.sellWhenHolding || hour >= economy.sellAfterHour)) {
            std::vector<Job> jobs;
            if(day.storedCrops > 0) jobs = Activity(JobType::FetchCrops, places.store, .2f, places.storeLook);
            auto sell = Activity(JobType::SellCrops, places.market, .25f, places.marketLook);
            for(auto& job : sell) { job.price = economy.cropPrice; jobs.push_back(job); }
            return jobs;
        }
        const int missing = SeedsNeeded(traits, farm) - traits.seeds;
        // Keep the price of a drink for the evening.
        const int budget = std::max(0, traits.money - economy.drinkPrice);
        const int affordable = economy.seedPrice > 0 ? budget / economy.seedPrice : missing;
        if(missing > 0 && affordable > 0) {
            auto jobs = Activity(JobType::BuySeeds, places.market, .25f, places.marketLook);
            for(auto& job : jobs) { job.count = std::min(missing, affordable); job.price = economy.seedPrice; }
            return jobs;
        }
    }
    auto jobs = PlanJobs(traits, farm, position);
    if(!jobs.empty()) return jobs;
    if(traits.numCrops > 0)
        return Activity(JobType::Store, places.store, .25f, places.storeLook);
    return Activity(JobType::Rest, places.home, std::min(1.0f, 19 - hour), places.homeLook);
}

size_t MerchantStall(float hour, size_t stalls) {
    return stalls == 0 ? 0 : size_t(std::max(hour, 0.0f) / 2) % stalls;
}

std::vector<Job> PlanMerchantDay(const VillagePlaces& places, const DayState& day, const Economy& economy) {
    const float hour = day.hour;
    if(hour >= 21 || hour < 7 || places.serveTiles.empty())
        return Activity(JobType::Sleep, places.home, 0, places.homeLook, 7);
    if(hour >= economy.marketClose)
        return Activity(JobType::Rest, places.home, 0, places.homeLook, 21);
    const size_t i = MerchantStall(std::max(hour, economy.marketOpen), places.serveTiles.size());
    auto jobs = Activity(JobType::Serve, places.serveTiles[i], 0, places.serveLooks[i],
        economy.MarketOpen(hour) ? std::min(economy.marketClose, std::floor(hour / 2) * 2 + 2) : economy.marketOpen);
    if(!jobs.empty()) jobs[0].spot = places.serveSpots[i];
    return jobs;
}

std::vector<Job> PlanKeeperDay(const VillagePlaces& places, const DayState& day, const Economy& economy) {
    const float hour = day.hour;
    if(hour >= economy.tavernClose || hour < 7)
        return Activity(JobType::Sleep, places.home, 0, places.homeLook, 7);
    if(!economy.TavernOpen(hour))
        return Activity(JobType::Rest, places.home, 0, places.homeLook, economy.tavernOpen);
    std::vector<Job> jobs;
    if(!places.serveTiles.empty()) {
        // A different table every half hour, then back to the door.
        const size_t i = size_t(hour * 2) % places.serveTiles.size();
        jobs = Activity(JobType::Serve, places.serveTiles[i], .25f, places.serveLooks[i]);
        if(!jobs.empty()) jobs[0].spot = places.serveSpots[i];
    }
    for(auto& job : Activity(JobType::Serve, places.home, .5f, places.homeLook)) jobs.push_back(job);
    return jobs;
}
