// Living villagers: activity spots, clips and hand props, and the needs-based plan for farmers.
// See docs/living-villagers.md.
#include "Scene.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <glm/gtc/matrix_transform.hpp>

namespace {
const char* JobKey(JobType type) {
    switch (type) {
    case JobType::Water: return "Water";
    case JobType::Harvest: return "Harvest";
    case JobType::Plant: return "Plant";
    case JobType::Clear: return "Clear";
    case JobType::Till: return "Till";
    case JobType::Store: return "Store";
    case JobType::Rest: return "Rest";
    case JobType::Sleep: return "Sleep";
    case JobType::Chat: return "Chat";
    case JobType::FetchCrops: return "FetchCrops";
    case JobType::SellCrops: return "SellCrops";
    case JobType::BuySeeds: return "BuySeeds";
    case JobType::VisitTavern: return "VisitTavern";
    case JobType::Serve: return "Serve";
    case JobType::UseSpot: return "UseSpot";
    case JobType::Eat: return "Eat";
    case JobType::Chase: return "Chase";
    }
    return "";
}
// The talk clips vary so a long line isn't one loop. Jobs never talk on their own: villagers
// gesture only while they are the one speaking (Scene::Update).
bool Varied(const std::string& key) { return key == "talk"; }
// The nearest walkable, non-farm tile to a world point (-1 when none within 3 tiles).
glm::ivec2 WalkableTile(const Farm& farm, glm::vec3 w) {
    const auto& terrain = farm.GetTerrain();
    int tx, tz;
    if (!terrain.WorldToTile(w.x, w.z, tx, tz)) return glm::ivec2(-1);
    for (int r = 0; r <= 3; ++r) for (int dz = -r; dz <= r; ++dz) for (int dx = -r; dx <= r; ++dx) {
        if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
        const auto* tile = terrain.GetTile(tx + dx, tz + dz);
        if (tile && tile->IsWalkable() && !tile->IsFarm()) return {tx + dx, tz + dz};
    }
    return glm::ivec2(-1);
}
float Flat(glm::vec3 a, glm::vec3 b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }
std::mt19937& Random() { static std::mt19937 random{std::random_device{}()}; return random; }
}

std::string Scene::ClipFor(const NPC& npc, const std::string& key, bool randomPick) const {
    const auto* model = npc.GetModel();
    if (!model) return "";
    std::vector<std::string> available;
    for (const auto& clip : activities.Clips(key)) if (model->HasAnimation(clip)) available.push_back(clip);
    if (available.empty()) return "";
    if (!randomPick) return available.front();
    return available[std::uniform_int_distribution<size_t>(0, available.size() - 1)(Random())];
}

void Scene::DressJobs(const NPC& npc, std::vector<Job>& jobs) const {
    for (auto& job : jobs) {
        const std::string key = JobKey(job.type);
        if (job.type == JobType::UseSpot) {
            if (const auto* kind = activities.Find(job.kind))
                for (const auto& clip : kind->clips)
                    if (npc.GetModel() && npc.GetModel()->HasAnimation(clip)) { job.clip = clip; break; }
        } else job.clip = ClipFor(npc, key, Varied(key));
        if (job.prop.empty()) {
            const auto it = activities.jobProps.find(key);
            if (it != activities.jobProps.end()) job.prop = it->second;
        }
    }
}

void Scene::RebuildPropSpots() {
    spots.erase(std::remove_if(spots.begin(), spots.end(), [](const auto& s) { return s.fromProp; }), spots.end());
    int n = 0;
    const auto clear = [&](glm::vec3 w) { const auto p = Colliders().Resolve({w.x, w.z}, npcRadius + .05f); return glm::vec3(p.x, w.y, p.y); };
    for (const auto& prop : props) {
        const auto entry = std::find_if(propCatalog.begin(), propCatalog.end(), [&](const auto& e) { return e.model == prop.model; });
        if (entry == propCatalog.end()) continue;
        const float c = std::cos(prop.yaw), s = std::sin(prop.yaw);
        for (const auto& rule : entry->spots) {
            world::ActivitySpot spot;
            spot.id = "propspot_" + std::to_string(n++);
            spot.kind = rule.kind;
            spot.fromProp = true;
            // Same rotation as the prop's model matrix (glm::rotate about +y).
            spot.position = prop.position + glm::vec3(rule.at.x * c + rule.at.y * s, 0, -rule.at.x * s + rule.at.y * c);
            const auto* kind = activities.Find(rule.kind);
            if (!kind || !kind->seated) spot.position = clear(spot.position); // seats stay on the bench
            spot.position.y = farm.GetHeightAt(spot.position.x, spot.position.z);
            const glm::vec3 toProp = prop.position - spot.position;
            spot.yaw = rule.faceModel && glm::length(glm::vec2(toProp.x, toProp.z)) > .05f
                ? std::atan2(toProp.x, toProp.z) : prop.yaw + glm::radians(rule.yawDeg);
            spots.push_back(std::move(spot));
        }
    }
    // Fishing spots on the shore of each pond, on the side facing the village center.
    for (const auto& pond : farm.CaptureState().relief.ponds) {
        const glm::vec2 inward = glm::length(pond.center) > .1f ? -glm::normalize(pond.center) : glm::vec2(0, -1);
        const float base = std::atan2(inward.x, inward.y);
        for (int i = -1; i <= 1; ++i) {
            const float a = base + i * .7f;
            const glm::vec2 dir(std::sin(a), std::cos(a));
            world::ActivitySpot spot;
            spot.id = "propspot_" + std::to_string(n++);
            spot.kind = "fish";
            spot.fromProp = true;
            const glm::vec2 at = pond.center + dir * (pond.radius + 1.6f);
            spot.position = {at.x, farm.GetHeightAt(at.x, at.y), at.y};
            spot.yaw = std::atan2(-dir.x, -dir.y); // face the water
            spots.push_back(std::move(spot));
        }
    }
}

std::string Scene::AddSpot(const std::string& kind, glm::vec3 position, float yaw) {
    if (spots.size() >= 4096 || kind.empty() || kind.size() > 64 || !farm.IsInBounds(position.x, position.z)) return {};
    std::string id;
    std::random_device random;
    do { id = "spot_"; for (int i = 0; i < 16; ++i) id += "0123456789abcdef"[random() & 15]; }
    while (std::any_of(spots.begin(), spots.end(), [&](const auto& s) { return s.id == id; }));
    world::ActivitySpot spot;
    spot.id = id; spot.kind = kind; spot.yaw = yaw;
    spot.position = {position.x, farm.GetHeightAt(position.x, position.z), position.z};
    spots.push_back(spot);
    return id;
}

bool Scene::UpdateSpot(const std::string& id, const std::string& kind, glm::vec3 position, float yaw) {
    if (kind.empty() || kind.size() > 64 || !farm.IsInBounds(position.x, position.z) || !std::isfinite(yaw)) return false;
    for (auto& spot : spots) if (spot.id == id) {
        spot.kind = kind; spot.yaw = yaw;
        spot.position = {position.x, farm.GetHeightAt(position.x, position.z), position.z};
        return true;
    }
    return false;
}

bool Scene::RemoveSpot(const std::string& id) {
    const auto it = std::find_if(spots.begin(), spots.end(), [&](const auto& s) { return s.id == id; });
    if (it == spots.end()) return false;
    // Spot indices after this one shift down: villagers holding any of them plan again.
    const int removed = int(it - spots.begin());
    for (auto& npc : npcs)
        for (int i = removed; i < int(spots.size()); ++i) if (npc->HoldsSpot(i)) { npc->ClearJobs(); break; }
    spots.erase(it);
    for (auto& spot : spots) spot.owner.clear(); // reservations are re-made from the plans each frame
    return true;
}

PlanContext Scene::PlanContextFor(size_t index, int& seat) {
    NPC& npc = *npcs[index];
    PlanContext c;
    c.traits = &npc.GetTraits();
    c.farm = &farm;
    c.economy = &economy;
    c.library = &activities;
    c.needs = npc.GetNeeds();
    c.chores = npc.GetChores();
    c.drives = DrivesFor(npc.GetTraits());
    c.goal = npc.GetDailyGoal();
    c.position = npc.GetPosition();
    c.now = clock.totalHours;
    c.day.hour = clock.HourOfDay();
    c.day.storedCrops = npc.GetStoredCrops();
    c.day.day = clock.Day();
    c.day.id = unsigned(index);
    c.seed = unsigned(index) * 977u + unsigned(clock.totalHours * 4);
    c.places = index < routines.size() ? routines[index] : VillagePlaces{};
    // Trade only at the stall the merchant is standing at right now (none while he is away or closed).
    c.places.market = glm::ivec2(-1);
    if (const NPC* merchant = Merchant(); merchant && !marketTiles.empty() && economy.MarketOpen(c.day.hour)) {
        const Job* doing = merchant->CurrentActivity();
        for (size_t s = 0; s < merchantSpots.size() && s < marketTiles.size(); ++s)
            if (doing && doing->type == JobType::Serve && Flat(merchant->GetPosition(), merchantSpots[s]) < 2.5f) {
                c.places.market = marketTiles[s];
                c.places.marketLook = marketLooks[s];
            }
    }
    // Neighbours already at (or on their way to) the plaza chat circle.
    for (const auto& other : npcs) {
        if (other.get() == &npc || other->IsHidden()) continue;
        const Job* doing = other->CurrentActivity();
        if (!doing && !other->GetJobs().empty()) doing = &other->GetJobs().front();
        if (doing && doing->type == JobType::Chat && Flat(doing->spot, c.places.chatLook) < 3) ++c.plazaCompany;
    }
    // A tavern seat: the one this villager holds, else a free one.
    seat = -1;
    for (size_t i = 0; i < seatOwners.size() && seat < 0; ++i) if (seatOwners[i] == npc.GetId()) seat = int(i);
    for (size_t i = 0; i < seatOwners.size() && seat < 0; ++i) if (seatOwners[i].empty()) seat = int(i);
    int tx, tz;
    if (seat >= 0 && farm.GetTerrain().WorldToTile(tavernSeats[seat].spot.x, tavernSeats[seat].spot.z, tx, tz)) {
        c.places.seat = {tx, tz};
        c.places.seatSpot = tavernSeats[seat].spot;
        c.places.seatLook = tavernSeats[seat].table;
    } else seat = -1;
    // The nearest free spot of each kind.
    std::map<std::string, SpotOffer> nearest;
    for (size_t i = 0; i < spots.size(); ++i) {
        const auto& spot = spots[i];
        if (!spot.owner.empty() && spot.owner != npc.GetId()) continue;
        const float d = Flat(spot.position, npc.GetPosition());
        auto& best = nearest[spot.kind];
        if (best.index >= 0 && best.distance <= d) continue;
        const auto tile = WalkableTile(farm, spot.position);
        if (tile.x < 0) continue;
        best = {int(i), spot.kind, tile, spot.position, spot.Facing(), d};
    }
    for (auto& [kind, offer] : nearest) if (offer.index >= 0) c.spots.push_back(offer);
    // Friends to walk over to: awake villagers who aren't working the field.
    for (const auto& other : npcs) {
        if (other.get() == &npc || other->IsHidden()) continue;
        const Job* doing = other->CurrentActivity();
        const bool free = doing && (doing->type == JobType::Chat || doing->type == JobType::Rest ||
            (doing->type == JobType::UseSpot && doing->kind == "bench"));
        if (!free) continue;
        const auto tile = WalkableTile(farm, other->GetPosition());
        if (tile.x >= 0) c.friends.push_back({other->GetId(), other->GetTraits().name, tile, other->GetPosition(), Flat(other->GetPosition(), npc.GetPosition())});
    }
    glm::vec3 at; glm::ivec2 tile;
    if (events.RaidOn(npc.GetId(), at, tile)) { c.fieldRaided = true; c.raidAt = at; c.raidTile = tile; }
    return c;
}

std::vector<ScoredOption> Scene::PlanOptions(size_t index) {
    if (index >= npcs.size() || !npcs[index]->GetTraits().IsFarmer()) return {};
    int seat;
    return ScoreOptions(PlanContextFor(index, seat));
}

bool Scene::HandPropTransform(const NPC& npc, std::string& model, glm::mat4& transform) {
    std::string id = npc.GetHandProp();
    // Carrying the harvest home or to the market.
    if (id.empty() && npc.GetTraits().numCrops > 0 && npc.GetCurrentState() == CharacterState::Walking) id = "crops";
    const auto it = activities.props.find(id);
    if (id.empty() || it == activities.props.end()) return false;
    const HandProp& prop = it->second;
    const vendor::Model* mesh = propModels.Get(prop.model);
    glm::mat4 hand, index, thumb;
    if (!mesh || !npc.BoneTransform("Hand_" + prop.side, hand) || !npc.BoneTransform("Index_01_" + prop.side, index) ||
        !npc.BoneTransform("Thumb_01_" + prop.side, thumb)) return false;
    // The fist: fingers run from the wrist to the knuckles; the grip axis crosses the palm toward the thumb.
    const glm::vec3 wrist(hand[3]), knuckles(index[3]);
    const glm::vec3 fingers = glm::normalize(knuckles - wrist + glm::vec3(0, 1e-5f, 0));
    glm::vec3 across = glm::vec3(thumb[3]) - wrist;
    across -= fingers * glm::dot(across, fingers);
    across = glm::length(across) > 1e-5f ? glm::normalize(across) : glm::vec3(1, 0, 0);
    const glm::vec3 grip = wrist + (knuckles - wrist) * .8f;
    const float yaw = npc.GetRotation();
    const glm::vec3 forward(std::sin(yaw), 0, std::cos(yaw)), up(0, 1, 0);

    const glm::vec3 lo = mesh->GetModelMin(), hi = mesh->GetModelMax(), size = hi - lo;
    const glm::vec3 center = (lo + hi) * .5f;
    if (prop.grip == "shaft") {
        // Model shaft: given ends, or the longest side with the head at headEnd.
        glm::vec3 butt = prop.butt, tip = prop.tip;
        if (!prop.hasShaft) {
            const int k = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
            butt = tip = center;
            butt[k] = prop.headEnd > 0 ? lo[k] : hi[k];
            tip[k] = prop.headEnd > 0 ? hi[k] : lo[k];
        }
        const float shaft = std::max(glm::length(tip - butt), 1e-4f), scale = prop.length / shaft;
        // Model frame (a along the shaft) and world frame (u along the grip axis, head end toward `head`).
        const glm::vec3 a = (tip - butt) / shaft;
        glm::vec3 b = std::abs(a.y) < .9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        b = glm::normalize(b - a * glm::dot(b, a));
        const glm::mat3 model(a, b, glm::cross(a, b));
        const glm::vec3 toward = prop.head == "up" ? up : prop.head == "forward" ? forward
                               : prop.head == "forward-up" ? glm::normalize(forward + up) : -up;
        const glm::vec3 u = glm::dot(across, toward) >= 0 ? across : -across;
        glm::vec3 v = up - u * glm::dot(up, u);
        if (glm::length(v) < 1e-3f) v = forward - u * glm::dot(forward, u);
        v = glm::normalize(v);
        const float r = glm::radians(prop.roll);
        const glm::vec3 w = glm::cross(u, v), v2 = v * std::cos(r) + w * std::sin(r);
        const glm::mat3 rotation = glm::mat3(u, v2, glm::cross(u, v2)) * glm::transpose(model);
        const glm::vec3 held = butt + (tip - butt) * prop.gripAt; // the point of the shaft in the fist
        transform = glm::translate(glm::mat4(1), grip) * glm::mat4(rotation) * glm::scale(glm::mat4(1), glm::vec3(scale)) *
                    glm::translate(glm::mat4(1), -held);
    } else {
        // Upright, turned with the villager.
        const float longest = std::max({size.x, size.y, size.z, 1e-4f}), scale = prop.length / longest;
        const glm::mat3 rotation(glm::rotate(glm::mat4(1), yaw, up));
        const glm::vec3 pivot = prop.grip == "hang" ? glm::vec3(center.x, hi.y, center.z) : center; // handle top, or the middle
        const glm::vec3 at = prop.grip == "hang" ? grip - up * .02f : grip;
        transform = glm::translate(glm::mat4(1), at) * glm::mat4(rotation) * glm::scale(glm::mat4(1), glm::vec3(scale)) *
                    glm::translate(glm::mat4(1), -pivot);
    }
    model = prop.model;
    return true;
}
