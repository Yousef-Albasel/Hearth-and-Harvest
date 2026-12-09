#include "UtilityPlanner.h"
#include "environment/Farm.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

Drives DrivesFor(const NPCTraits& traits) {
    Drives d;
    const auto& p = traits.personality;
    d.weight[NeedHunger] = 1;
    d.weight[NeedEnergy] = 1;
    d.weight[NeedSocial] = .6f + p.friendliness * .8f;
    d.weight[NeedFun] = .8f + (1 - p.greed) * .3f;
    d.weight[DriveMoney] = .5f + p.greed * 1.0f;
    const char* names[] = {"hunger", "energy", "social", "fun", "money"};
    for (int i = 0; i <= NeedCount; ++i) {
        const auto it = traits.drives.find(names[i]);
        if (it != traits.drives.end()) d.weight[i] = it->second;
    }
    for (const auto& like : traits.likes) d.likes[like] += .3f;
    if (traits.leisure == "tavern") d.likes["tavern"] += .25f;
    if (traits.leisure == "plaza") d.likes["chat"] += .25f;
    if (traits.leisure == "home") d.likes["rest"] += .25f;
    return d;
}

float FarmUrgency(const NPCTraits& traits, const Farm& farm) {
    const auto& terrain = farm.GetTerrain();
    float weight = 0;
    for (int z = traits.farm.z; z < traits.farm.z + traits.farm.height; ++z)
    for (int x = traits.farm.x; x < traits.farm.x + traits.farm.width; ++x) {
        const Tile* tile = terrain.GetTile(x, z);
        if (!tile) continue;
        switch (tile->type) {
        case TileType::Growing: weight += tile->crop.waterLevel <= .25f ? 1.0f : 0; break;
        case TileType::Seeded: weight += .8f; break;
        case TileType::Grown: weight += .6f; break;
        case TileType::Withered: weight += .3f; break;
        case TileType::Plot: weight += traits.seeds > 0 ? .25f : 0; break;
        case TileType::Grass: weight += .15f; break;
        default: break;
        }
    }
    return std::clamp(weight / 6.0f, 0.0f, 1.0f);
}

namespace {
float Jitter(unsigned seed, unsigned salt) {
    uint32_t h = (seed + 1) * 2654435761u ^ (salt + 7) * 40503u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return float(h % 1000) / 1000.0f * .12f;
}
Job Stay(JobType type, glm::ivec2 tile, float hours, glm::vec3 look, float endHour = -1) {
    Job job;
    job.type = type; job.x = tile.x; job.z = tile.y;
    job.hours = std::max(hours, .05f); job.endHour = endHour; job.lookAt = look;
    return job;
}
bool InWindow(float hour, float from, float until) { return hour >= from && hour < until; }
}

std::vector<ScoredOption> ScoreOptions(const PlanContext& c) {
    std::vector<ScoredOption> options;
    const NPCTraits& traits = *c.traits;
    const Economy& economy = *c.economy;
    const float hour = c.day.hour;
    const auto& places = c.places;
    const auto urge = [&](int need) {
        const float deficit = 1 - c.needs.value[need];
        return deficit * std::sqrt(deficit) * c.drives.weight[need];
    };
    // On top of urge: 0 while a need is fine, rising steeply to 1 as it empties (Needs::Critical).
    // Weighted so an empty need outscores any errand, the farm or the tavern (about 1.9 at most).
    const auto crit = [&](int need) { return c.needs.Critical(need) * c.drives.weight[need]; };
    const float exhausted = c.needs.Exhaustion(); // hungry or worn out: work can wait
    const auto like = [&](const std::string& id) {
        const auto it = c.drives.likes.find(id);
        return it == c.drives.likes.end() ? 0.0f : it->second;
    };
    const auto add = [&](std::string id, std::string label, float score, std::vector<Job> jobs) {
        if (jobs.empty()) return;
        for (auto& job : jobs) if (job.label.empty()) job.label = label;
        options.push_back({std::move(id), std::move(label), score, std::move(jobs)});
    };
    const bool home = places.home.x >= 0;

    // Sleep: forced late at night, likely in the evening when tired.
    if (home && (hour >= 22 || hour < 6))
        add("sleep", "Sleep", 10, {Stay(JobType::Sleep, places.home, 0, places.homeLook, 6)});
    else if (home && (hour >= 20 || (hour >= 18 && c.needs.value[NeedEnergy] < .15f)))
        add("sleep", "Go to bed early", .3f + urge(NeedEnergy) * 1.6f + crit(NeedEnergy) * 2.0f,
            {Stay(JobType::Sleep, places.home, 0, places.homeLook, 6)});

    // Eat (and drink): the tavern, or a meal at home.
    const bool night = hour >= 22 || hour < 6;
    if (!night && places.seat.x >= 0 && economy.TavernOpen(hour) && traits.money >= economy.drinkPrice) {
        Job job = Stay(JobType::VisitTavern, places.seat, hour >= 19 ? 0 : 1.0f, places.seatLook, hour >= 19 ? 21.5f : -1);
        job.spot = places.seatSpot; // sit exactly on the stool
        job.price = economy.drinkPrice;
        job.seated = true;
        job.prop = "mug";
        job.fills[NeedHunger] = .55f; job.fills[NeedSocial] = .2f; job.fills[NeedFun] = .25f;
        const float evening = InWindow(hour, 18, 21.5f) ? .3f : 0;
        add("tavern", "Eat and drink at the tavern",
            urge(NeedHunger) * 1.6f + urge(NeedSocial) * .35f + urge(NeedFun) * .35f + like("tavern") + evening +
            crit(NeedHunger) * 2.0f + (crit(NeedSocial) + crit(NeedFun)) * .5f - crit(NeedEnergy) * .8f, {job});
    }
    if (!night && home) {
        Job meal = Stay(JobType::Eat, places.home, .5f, places.homeLook);
        meal.fills[NeedHunger] = .45f;
        add("eat", "Eat at home", urge(NeedHunger) * 1.3f + crit(NeedHunger) * 2.2f, {meal});
    }

    // Company: the plaza or a friend.
    if (!night && places.chat.x >= 0) {
        Job chat = Stay(JobType::Chat, places.chat, .75f, places.chatLook);
        chat.spot = places.chatSpot; // its own place in the circle, facing the middle
        chat.fills[NeedSocial] = .35f; chat.fills[NeedFun] = .1f;
        const float evening = InWindow(hour, 17, 21) ? .25f : 0;
        // Worth going when someone is there to talk to; alone it is just a wait.
        const float company = c.plazaCompany > 0 ? .25f + .1f * float(std::min(c.plazaCompany, 3)) : -.15f;
        add("chat", "Chat at the plaza", urge(NeedSocial) * 1.2f + like("chat") + evening + company +
            crit(NeedSocial) * 1.5f - crit(NeedEnergy) * .8f, {chat});
    }
    if (!night && !c.friends.empty()) {
        const auto& f = *std::min_element(c.friends.begin(), c.friends.end(),
            [](const FriendOffer& a, const FriendOffer& b) { return a.distance < b.distance; });
        if (f.tile.x >= 0 && f.distance < 45) {
            Job visit = Stay(JobType::Chat, f.tile, .5f, f.position);
            glm::vec3 away = c.position - f.position; away.y = 0;
            away = glm::length(away) > .01f ? glm::normalize(away) : glm::vec3(1, 0, 0);
            visit.spot = f.position + away * 1.3f; // stand beside the friend, facing them
            visit.spot.y = 0;
            visit.fills[NeedSocial] = .3f;
            add("visit:" + f.id, "Visit " + f.name, urge(NeedSocial) * 1.3f + like("visit") - f.distance / 80 +
                crit(NeedSocial) * 1.5f - crit(NeedEnergy) * .8f, {visit});
        }
    }

    // Farm work, while it is light.
    if (InWindow(hour, 6, 19.5f) && !traits.farm.Empty()) {
        auto jobs = PlanJobs(traits, *c.farm, c.position);
        // A harvest goes into a crate, and the crate goes to the barn at the end of the round.
        const bool harvesting = std::any_of(jobs.begin(), jobs.end(), [](const Job& j) { return j.type == JobType::Harvest; });
        if (!jobs.empty() && (harvesting || traits.numCrops > 0) && places.store.x >= 0)
            jobs.push_back(Stay(JobType::Store, places.store, .25f, places.storeLook));
        if (!jobs.empty())
            add("farm", "Tend the farm", (.35f + FarmUrgency(traits, *c.farm) * 1.5f + like("farm")) * (1 - .6f * exhausted), jobs);
    }
    // Carrying a crate: take it to the barn; the more it holds, the sooner.
    if (!night && traits.numCrops > 0 && places.store.x >= 0)
        add("store", "Store crops in the barn", .45f + std::min(1.0f, traits.numCrops / 5.0f) * 1.2f,
            {Stay(JobType::Store, places.store, .25f, places.storeLook)});

    // Money: sell crops, buy seeds.
    if (places.market.x >= 0 && economy.MarketOpen(hour)) {
        // Prices of the crop this farmer grows.
        const int kind = traits.farm.Empty() ? CropCorn
            : c.farm->CropTypeAt(traits.farm.x + traits.farm.width / 2, traits.farm.z + traits.farm.height / 2);
        const CropInfo& info = economy.crops[std::clamp(kind, 0, CropTypeCount - 1)];
        const int crops = traits.numCrops + c.day.storedCrops;
        const float wealth = traits.money / (traits.money + 25.0f);
        if (crops > 0) {
            std::vector<Job> jobs;
            if (c.day.storedCrops > 0) jobs.push_back(Stay(JobType::FetchCrops, places.store, .2f, places.storeLook));
            Job sell = Stay(JobType::SellCrops, places.market, .25f, places.marketLook);
            sell.price = info.sellPrice > 0 ? info.sellPrice : economy.cropPrice;
            jobs.push_back(sell);
            add("sell", "Sell crops at the market",
                (1 - wealth) * c.drives.weight[DriveMoney] + std::min(1.0f, crops / float(economy.sellWhenHolding)) * .8f +
                (hour >= economy.sellAfterHour ? .3f : 0) + like("sell"), jobs);
        }
        const int missing = traits.farm.Empty() ? 0 : SeedsNeeded(traits, *c.farm) - traits.seeds;
        const int budget = std::max(0, traits.money - economy.drinkPrice);
        const int seedPrice = info.seedPrice > 0 ? info.seedPrice : economy.seedPrice;
        const int affordable = seedPrice > 0 ? budget / seedPrice : missing;
        if (missing > 0 && affordable > 0) {
            Job buy = Stay(JobType::BuySeeds, places.market, .25f, places.marketLook);
            buy.count = std::min(missing, affordable); buy.price = seedPrice;
            add("buy", "Buy seeds at the market", .55f + std::min(1.0f, missing / 8.0f) * .6f, {buy});
        }
    }

    // Activity spots.
    if (c.library)
        for (const auto& offer : c.spots) {
            const ActivityKind* kind = c.library->Find(offer.kind);
            if (!kind || offer.tile.x < 0 || !InWindow(hour, kind->openFrom, kind->openUntil)) continue;
            float score = .1f + like(kind->id) - offer.distance / 90;
            for (int n = 0; n < NeedCount; ++n) {
                if (kind->fills[n] > 0) score += urge(n) * kind->fills[n] * 3 + crit(n) * kind->fills[n] * 6;
                else if (kind->fills[n] < 0) score -= crit(n) * 1.0f; // chopping wood while worn out
            }
            if (kind->money > 0 || !kind->chore.empty()) score *= 1 - .5f * exhausted;
            if (!kind->chore.empty()) score += c.chores.Due(kind->chore, kind->choreEvery, c.now) * .9f;
            Job job = Stay(JobType::UseSpot, offer.tile, kind->hours, offer.look);
            job.spot = offer.spot; job.spotIndex = offer.index; job.kind = kind->id; job.label = kind->label;
            for (int n = 0; n < NeedCount; ++n) job.fills[n] = kind->fills[n];
            job.chore = kind->chore; job.earn = int(kind->money); job.seated = kind->seated;
            job.prop = kind->prop;
            add(kind->id, kind->label, score, {job});
        }

    // Crows or a fox on the field: run at them.
    if (c.fieldRaided && c.raidTile.x >= 0 && !night)
    {
        Job chase = Stay(JobType::Chase, c.raidTile, .05f, c.raidAt);
        chase.spot = c.raidAt;
        add("protect", "Chase the crows off the field", 2.5f, {chase});
    }

    // Rest at home: the longer the more tired (half an hour to two), and it refills for real.
    if (home && !night) {
        const float hours = std::clamp((1 - c.needs.value[NeedEnergy]) * 2.0f, .5f, 2.0f);
        Job rest = Stay(JobType::Rest, places.home, hours, places.homeLook);
        rest.fills[NeedEnergy] = .1f + .25f * hours;
        add("rest", "Rest at home", .15f + like("rest") + urge(NeedEnergy) * 1.0f + crit(NeedEnergy) * 2.6f, {rest});
    }

    // Nobody walks around with a crate of crops: whatever else they do, they drop it at the barn first.
    if (traits.numCrops > 0 && places.store.x >= 0)
        for (auto& o : options) {
            if (o.id == "store" || o.id == "sell" || o.id == "farm" || o.id == "protect") continue;
            if (!o.jobs.empty() && o.jobs.front().type == JobType::Store) continue;
            Job drop = Stay(JobType::Store, places.store, .25f, places.storeLook);
            drop.label = "Store crops in the barn";
            o.jobs.insert(o.jobs.begin(), drop);
        }

    for (size_t i = 0; i < options.size(); ++i) {
        auto& o = options[i];
        o.score += Jitter(c.seed, unsigned(i) * 31u + unsigned(o.id.size()));
        if (c.goal.day == c.day.day && !c.goal.option.empty() && c.goal.option == o.id) o.score += c.goal.bonus;
    }
    std::stable_sort(options.begin(), options.end(), [](const ScoredOption& a, const ScoredOption& b) { return a.score > b.score; });
    return options;
}
