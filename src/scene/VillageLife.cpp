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
    case JobType::Visit: return "Visit";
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
    if (npc.IsHidden()) return false; // asleep indoors
    std::string id = npc.GetHandProp();
    // Carrying the harvest to the barn or the market: a crate of the crop this villager grows.
    if ((id.empty() && npc.GetTraits().numCrops > 0) || id == "crate") {
        const auto& plot = npc.GetTraits().farm;
        const int crop = plot.width > 0 ? farm.CropTypeAt(plot.x + plot.width / 2, plot.z + plot.height / 2) : CropCorn;
        const std::string own = "crate_" + std::string(CropName(crop));
        id = activities.props.count(own) ? own : "crate";
    }
    const auto it = activities.props.find(id);
    if (id.empty() || it == activities.props.end()) return false;
    const HandProp& prop = it->second;
    const vendor::Model* mesh = propModels.Get(prop.model);
    if (mesh && prop.grip == "carry") {
        const glm::vec3 lo = mesh->GetModelMin(), hi = mesh->GetModelMax(), size = hi - lo, center = (lo + hi) * .5f;
        const float yaw = npc.GetRotation();
        const glm::vec3 up(0, 1, 0), forward(std::sin(yaw), 0, std::cos(yaw));
        glm::mat4 left, right;
        const bool walking = npc.GetCurrentState() == CharacterState::Walking;
        if (walking && npc.BoneTransform("Hand_L", left) && npc.BoneTransform("Hand_R", right)) {
            // Between the palms: as wide as the hands are apart, its sides in the hands, the bottom
            // resting a little below them.
            const glm::vec3 l(left[3]), r(right[3]);
            glm::vec3 across = r - l; across.y = 0;
            const float apart = glm::length(across);
            across = apart > 1e-3f ? across / apart : glm::vec3(std::cos(yaw), 0, -std::sin(yaw));
            glm::vec3 ahead = glm::cross(across, up);
            if (glm::dot(ahead, forward) < 0) { ahead = -ahead; across = -across; }
            const float width = std::clamp(apart * .92f, prop.length * .7f, prop.length * 1.2f);
            const float scale = width / std::max(size.x, 1e-4f);
            const glm::vec3 at = (l + r) * .5f;
            const glm::vec3 pivot(center.x, lo.y + size.y * .35f, center.z);
            transform = glm::translate(glm::mat4(1), at) * glm::mat4(glm::mat3(across, up, ahead)) *
                        glm::scale(glm::mat4(1), glm::vec3(scale)) * glm::translate(glm::mat4(1), -pivot);
        } else {
            // Set down on the ground in front of the villager (putting it in the barn, picking it up,
            // or just standing around).
            const glm::vec3 p = npc.GetPosition() + forward * .6f;
            const float scale = prop.length / std::max(size.x, 1e-4f);
            transform = glm::translate(glm::mat4(1), glm::vec3(p.x, farm.GetHeightAt(p.x, p.z), p.z)) *
                        glm::rotate(glm::mat4(1), yaw, up) * glm::scale(glm::mat4(1), glm::vec3(scale)) *
                        glm::translate(glm::mat4(1), -glm::vec3(center.x, lo.y, center.z));
        }
        model = prop.model;
        return true;
    }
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

// ---- Actions villagers agreed to in conversation (ai::Dialogue::requestedActions) ----

bool Scene::SendTo(NPC& npc, const std::string& target) {
    size_t index = 0;
    while (index < npcs.size() && npcs[index].get() != &npc) ++index;
    const VillagePlaces places = index < routines.size() ? routines[index] : VillagePlaces{};
    const float hour = clock.HourOfDay();
    Job job;
    job.type = JobType::Visit;
    job.hours = .75f;
    glm::ivec2 tile{-1};
    int seat = -1;
    if (target == "tavern") {
        // A seat and a drink when it's open and they can pay; otherwise wait at the door.
        if (economy.TavernOpen(hour) && npc.GetTraits().money >= economy.drinkPrice && !npc.GetTraits().IsKeeper()) {
            for (size_t i = 0; i < seatOwners.size() && seat < 0; ++i) if (seatOwners[i] == npc.GetId()) seat = int(i);
            for (size_t i = 0; i < seatOwners.size() && seat < 0; ++i) if (seatOwners[i].empty()) seat = int(i);
        }
        if (seat >= 0) {
            job.type = JobType::VisitTavern;
            job.hours = 1;
            job.spot = tavernSeats[seat].spot;
            job.lookAt = tavernSeats[seat].table;
            tile = WalkableTile(farm, job.spot);
            if (tile.x < 0) seat = -1;
        }
        if (seat < 0) {
            job = Job{};
            job.type = JobType::Visit;
            job.lookAt = tavern;
            tile = WalkableTile(farm, tavernDoor);
            if (!economy.TavernOpen(hour) && hour < economy.tavernOpen && economy.tavernOpen - hour <= 3) job.endHour = economy.tavernOpen;
            else job.hours = .5f;
        }
    } else if (target == "market") {
        float best = 1e9f;
        for (size_t i = 0; i < marketSpots.size() && i < marketTiles.size(); ++i) {
            const float d = Flat(marketSpots[i], npc.GetPosition());
            if (d >= best || marketTiles[i].x < 0) continue;
            best = d; tile = marketTiles[i]; job.lookAt = marketLooks[i];
        }
        job.hours = .5f;
    } else if (target == "plaza") {
        if (places.chatSpot != glm::vec3(0)) {
            job.type = JobType::Chat;
            job.spot = places.chatSpot;
            job.lookAt = places.chatLook;
            tile = WalkableTile(farm, job.spot);
        } else {
            tile = WalkableTile(farm, {0, 0, 6});
            job.lookAt = glm::vec3(0);
        }
    } else if (target == "home") {
        job.type = JobType::Rest;
        job.hours = 1;
        tile = places.home;
        job.lookAt = places.homeLook;
    } else if (target == "barn") {
        job.type = JobType::Store;
        job.hours = .25f;
        tile = places.store;
        job.lookAt = places.storeLook;
    } else if (target == "field") {
        const auto& plot = npc.GetTraits().farm;
        if (npc.GetTraits().IsFarmer() && plot.width > 0) tile = {plot.x + plot.width / 2, plot.z + plot.height / 2};
        job.hours = .5f;
    }
    if (tile.x < 0) {
        Log(npc.GetTraits().name + " agreed to go to the " + target + " but there is no way there.");
        return false;
    }
    job.x = tile.x;
    job.z = tile.y;
    job.label = "Go to the " + target + " (agreed in conversation)";
    std::vector<Job> jobs{job};
    npc.ClearJobs();
    dialogue.LeaveChat(*this, npc.GetId());
    DressJobs(npc, jobs);
    for (const auto& j : jobs) npc.QueueJob(j);
    if (seat >= 0) seatOwners[seat] = npc.GetId();
    npc.errand = "go to the " + target;
    npc.SetPlanNote("agreed in conversation: go to the " + target);
    Log(npc.GetTraits().name + " heads to the " + target + (job.endHour >= 0 ? " to wait for it to open" : ""));
    return true;
}

namespace {
// A good named in conversation: "coins", "drink", or seeds/crops of one crop type (-1: unnamed).
struct Good { std::string base; int crop = -1; };
Good ParseGood(const std::string& text) {
    Good g{text, FindCrop(text)};
    if (text.find("seed") != std::string::npos) g.base = "seeds";
    else if (text == "coins" || text == "drink") g.base = text;
    else g.base = "crops";
    return g;
}
// The crop a villager grows (their seeds and harvest are of this kind); corn for those without a field.
int VillagerCrop(Scene& scene, const NPC& npc) {
    if (npc.GetTraits().IsMerchant()) return scene.SeedsOnSale().front(); // the first seed on his stall today
    const auto& plot = npc.GetTraits().farm;
    if (!npc.GetTraits().IsFarmer() || plot.width <= 0) return CropCorn;
    return scene.farm.CropTypeAt(plot.x + plot.width / 2, plot.z + plot.height / 2);
}
// Coins and goods of a villager, or of the player (npc null). Crops: carried first, then the barn.
// A villager's seeds and crops count as the crop they grow; the player's are kept per type.
int Have(Scene& scene, NPC* npc, const Good& good) {
    if (!npc) {
        if (good.base == "coins") return scene.purse.money;
        if (good.base == "drink") return 0;
        const CropStock& stock = good.base == "seeds" ? scene.purse.seeds : scene.purse.crops;
        return good.crop >= 0 ? stock[good.crop] : stock.Total();
    }
    const auto& t = npc->GetTraits();
    if (good.base == "coins") return t.money;
    if (good.base == "drink") return 0;
    if (t.IsMerchant() && good.base == "seeds") { // his stall: the seeds on sale today, as many as anyone wants
        const auto sale = scene.SeedsOnSale();
        return std::find(sale.begin(), sale.end(), good.crop < 0 ? sale.front() : good.crop) != sale.end() ? 99 : 0;
    }
    if (good.crop >= 0 && good.crop != VillagerCrop(scene, *npc)) return 0; // they don't grow that
    return good.base == "seeds" ? t.seeds : t.numCrops + npc->GetStoredCrops();
}
void Add(Scene& scene, NPC* npc, const Good& good, int n) {
    if (!npc) {
        if (good.base == "coins") { scene.purse.money = std::max(0, scene.purse.money + n); return; }
        CropStock& stock = good.base == "seeds" ? scene.purse.seeds : scene.purse.crops;
        if (n >= 0) {
            stock[good.crop >= 0 ? good.crop : CropCorn] += n;
            if (good.base == "seeds" && scene.purse.seeds[scene.purse.selected] == 0) scene.purse.selected = good.crop >= 0 ? good.crop : CropCorn;
        }
        else stock.Take(-n, good.crop);
        return;
    }
    auto& t = npc->EditTraits();
    if (t.IsMerchant() && good.base == "seeds") return; // the stall never runs out
    if (good.base == "coins") t.money = std::max(0, t.money + n);
    else if (good.base == "seeds") t.seeds = std::max(0, t.seeds + n);
    else if (n >= 0) t.numCrops += n;
    else {
        const int carried = std::min(t.numCrops, -n);
        t.numCrops -= carried;
        npc->SetStoredCrops(npc->GetStoredCrops() - (-n - carried));
    }
}
std::string Kind(const Good& good) {
    if (good.base == "coins" || good.base == "drink") return good.base;
    if (good.base == "seeds") return good.crop >= 0 ? std::string(CropName(good.crop)) + " seeds" : "seeds";
    return good.crop >= 0 ? CropPlural(good.crop) : "crops";
}
std::string Count(int n, const Good& good) {
    if (good.base == "coins") return std::to_string(n) + (n == 1 ? " coin" : " coins");
    if (good.base == "drink") return n == 1 ? "a drink" : std::to_string(n) + " drinks";
    if (good.base == "seeds") return std::to_string(n) + (good.crop >= 0 ? " " + std::string(CropName(good.crop)) : "") + (n == 1 ? " seed" : " seeds");
    if (good.crop >= 0) return std::to_string(n) + " " + (n == 1 ? CropName(good.crop) : CropPlural(good.crop));
    return std::to_string(n) + (n == 1 ? " crop" : " crops");
}
}

Scene::ExchangeResult Scene::Exchange(NPC& npc, const std::string& kind, const std::string& goodName, int amount, NPC* other) {
    const std::string name = npc.GetTraits().name, otherName = other ? other->GetTraits().name : "you";
    const std::string otherForVillager = other ? otherName : "the traveller"; // the villager's view: "you" is the villager
    Good good = ParseGood(goodName);
    // Unnamed seeds or crops: a villager hands over what they grow; the player, their biggest pile.
    NPC* giver = kind == "buy" ? other : &npc;
    if (good.crop < 0 && (good.base == "seeds" || good.base == "crops")) {
        if (giver) good.crop = VillagerCrop(*this, *giver);
        else good.crop = good.base == "seeds" ? (purse.seeds[purse.selected] > 0 ? purse.selected : purse.seeds.Most()) : purse.crops.Most();
    }
    const int price = good.base == "seeds" ? SeedPrice(good.crop) : good.base == "crops" ? CropPrice(good.crop)
                    : good.base == "drink" ? economy.drinkPrice : 0;
    const Good coins{"coins", -1};
    amount = std::clamp(amount, 1, 20);
    ExchangeResult r;
    const auto failed = [&](const std::string& shown, const std::string& forVillager) { r.shown = shown; r.forVillager = forVillager; };
    if (good.base == "drink") {
        // Only the keeper pours; a drink isn't kept, it is paid for (sell) or on the house (give).
        if (!npc.GetTraits().IsKeeper() || kind == "buy") failed(name + " has no drink to pour", "You have no drink to pour");
        else if (kind == "give") {
            r.ok = true;
            r.shown = name + " pours " + otherName + " " + Count(amount, good) + " on the house";
            r.forVillager = "You pour " + otherForVillager + " " + Count(amount, good) + " on the house";
        } else {
            const int n = std::min(amount, Have(*this, other, coins) / price);
            if (n > 0) {
                Add(*this, other, coins, -n * price); Add(*this, &npc, coins, n * price);
                r.ok = true;
                r.shown = name + " pours " + otherName + " " + Count(n, good) + " for " + Count(n * price, coins);
                r.forVillager = "You pour " + otherForVillager + " " + Count(n, good) + " and get " + Count(n * price, coins);
            } else failed(otherName + " can't pay for a drink", otherForVillager + " can't pay for a drink");
        }
    } else if (kind == "give") {
        const int n = std::min(amount, Have(*this, &npc, good));
        if (n > 0) {
            Add(*this, &npc, good, -n); Add(*this, other, good, n);
            r.ok = true;
            r.shown = name + " gives " + otherName + " " + Count(n, good);
            r.forVillager = "You hand " + otherForVillager + " " + Count(n, good) + (n < amount ? " (all you had)" : "");
        } else failed(name + " has no " + Kind(good) + " to give", "You have no " + Kind(good) + " to give");
    } else if (good.base != "coins") {
        NPC* seller = kind == "sell" ? &npc : other;
        NPC* buyer = kind == "sell" ? other : &npc;
        const int n = std::min({amount, Have(*this, seller, good), Have(*this, buyer, coins) / price});
        if (n > 0) {
            Add(*this, seller, good, -n); Add(*this, buyer, good, n);
            Add(*this, buyer, coins, -n * price); Add(*this, seller, coins, n * price);
            r.ok = true;
            r.shown = kind == "sell" ? name + " sells " + otherName + " " + Count(n, good) + " for " + Count(n * price, coins)
                                     : name + " buys " + Count(n, good) + " from " + otherName + " for " + Count(n * price, coins);
            r.forVillager = kind == "sell" ? "You sell " + otherForVillager + " " + Count(n, good) + " for " + Count(n * price, coins)
                                           : "You buy " + Count(n, good) + " from " + otherForVillager + " for " + Count(n * price, coins);
        } else if (Have(*this, seller, good) <= 0) {
            const std::string who = seller ? seller->GetTraits().name : "you";
            failed(who + (seller ? " has" : " have") + " no " + Kind(good) + " to sell",
                   seller == &npc ? "You have no " + Kind(good) + " to sell" : otherForVillager + " has no " + Kind(good) + " to sell");
        } else {
            const std::string who = buyer ? buyer->GetTraits().name : "you";
            failed(who + " can't pay " + Count(price, coins) + " a piece",
                   buyer == &npc ? "You can't pay for it" : otherForVillager + " can't pay for it");
        }
    } else failed(name + " can't " + kind + " coins", "");
    if (!r.ok) { Log(name + " agreed to " + kind + " " + goodName + " but couldn't: " + r.shown); return r; }
    Log(r.shown);
    if (!other) { interactionMessage = r.shown; messageTimer = 3; }
    return r;
}

bool Scene::AnswerOffer(NPC& npc, const std::string& said) {
    if (offer.npcId != npc.GetId()) return false;
    if (clock.totalHours > offer.until) { offer = {}; return false; }
    const std::string name = npc.GetTraits().name;
    if (ai::TakesOffer(said)) {
        const auto r = Exchange(npc, offer.kind, offer.good, offer.amount, nullptr);
        dialogue.Outcome(npc.GetId(), r.shown, r.ok ? "The traveller took your offer. " + r.forVillager
                                                    : "The traveller took your offer, but it fell through: " + r.forVillager);
    } else if (ai::SaysNo(said)) {
        Log("You turn down " + name + "'s offer");
        dialogue.Outcome(npc.GetId(), "You turn down " + name + "'s offer", "The traveller turned down your offer");
    } else return false; // still on the table
    offer = {};
    return true;
}

void Scene::StopFollowing(const std::string& why) {
    if (NPC* f = FindNPC(followerId)) {
        if (f->errand == "walk with the traveller") f->ClearJobs(); // back to the day's plan
        if (!why.empty()) Log(f->GetTraits().name + " " + why);
    }
    followerId.clear();
}

void Scene::CarryOutActions() {
    if (clock.totalHours > offer.until) offer = {}; // a deal stays on the table for a quarter of an hour
    auto& pending = dialogue.requestedActions;
    for (const auto& request : pending) {
        NPC* npc = FindNPC(request.npcId);
        if (!npc) continue;
        NPC* other = request.other.empty() ? nullptr : FindNPC(request.other);
        if (!request.other.empty() && !other) continue;
        ai::NpcAction a = request.action;
        // "seeds" or "crops" without a kind: take the crop the player named ("sell me 3 carrot seeds").
        if ((a.target == "seeds" || a.target == "crops") && FindCrop(request.said) >= 0) {
            const int crop = FindCrop(request.said);
            a.target = a.target == "seeds" ? std::string(CropName(crop)) + " seeds" : CropPlural(crop);
        }
        const std::string name = npc->GetTraits().name;
        const bool toPlayer = request.other.empty();
        if (toPlayer && !request.said.empty()) QuestAnswer(*npc, request.said);
        // The player's answer to a deal on the table (in a live talk Dialogue::Send has settled it already,
        // before the villager answered; this catches answers that come another way).
        if (toPlayer && !request.said.empty() && a.action != "sell" && a.action != "buy") AnswerOffer(*npc, request.said);
        if (a.action == "say_only" || a.action == "refuse" || a.action == "report" || a.action == "steal") continue;
        // One thing at a time: whatever was agreed last replaces what came before.
        if (followerId == npc->GetId() && a.action != "follow_player")
            StopFollowing(a.action == "stop" ? "stops following you" : "");
        if (a.action == "stop") {
            if (!npc->errand.empty()) { npc->ClearJobs(); Log(name + " gives up and goes back to the day's work"); }
        } else if (a.action == "go_to") SendTo(*npc, a.target);
        else if (a.action == "follow_player" && toPlayer) {
            if (!followerId.empty() && followerId != npc->GetId()) StopFollowing("goes back to the day's work");
            // Interest fades: an hour or so for a friend, half an hour for someone they barely know.
            followerId = npc->GetId();
            followUntil = clock.totalHours + .5 + std::max(0.0f, dialogue.Relationship(npc->GetId()));
            npc->ClearJobs();
            dialogue.LeaveChat(*this, npc->GetId());
            npc->errand = "walk with the traveller";
            npc->SetPlanNote("agreed in conversation: walk with the traveller");
            Log(name + " walks with you for a while");
        } else if ((a.action == "sell" || a.action == "buy") && toPlayer) {
            offer = {npc->GetId(), a.action, a.target, a.amount, clock.totalHours + .25}; // nothing changes hands until the player says yes
            // The deal at the game's price, so what the player agrees to is what happens.
            Good good = ParseGood(a.target);
            NPC* giver = a.action == "sell" ? npc : nullptr;
            if (good.crop < 0 && (good.base == "seeds" || good.base == "crops"))
                good.crop = giver ? VillagerCrop(*this, *giver) : good.base == "seeds" ? purse.seeds.Most() : purse.crops.Most();
            offer.good = Kind(good);
            const int each = good.base == "seeds" ? SeedPrice(good.crop) : good.base == "crops" ? CropPrice(good.crop) : economy.drinkPrice;
            const int n = std::clamp(a.amount, 1, 20);
            const std::string deal = Count(n, good) + " for " + Count(n * each, Good{"coins", -1});
            dialogue.Outcome(npc->GetId(), a.action == "sell" ? name + " offers to sell you " + deal + ". Say yes to take it"
                                                              : name + " offers to buy " + deal + " from you. Say yes to take it",
                             "Your offer stands at the market price: " + std::string(a.action == "sell" ? "you sell " : "you buy ") + deal);
        } else if (a.action == "give" || a.action == "sell" || a.action == "buy") {
            const auto r = Exchange(*npc, a.action, a.target, a.amount, other);
            if (toPlayer) dialogue.Outcome(npc->GetId(), r.shown, r.forVillager); // what really changed hands
        }
    }
    pending.clear();
    // The villager walking with the player keeps a step or two away and turns to face them.
    if (followerId.empty()) return;
    NPC* f = FindNPC(followerId);
    if (!f || f->IsHidden() || (f->IsBusy() && !f->OnErrand())) { followerId.clear(); return; }
    if (clock.totalHours > followUntil) { StopFollowing("loses interest and goes back to the day's work"); return; }
    if (Flat(f->GetPosition(), player.GetPosition()) > 20) { StopFollowing("gives up following you"); return; }
    const glm::vec3 p = player.GetPosition();
    const glm::vec3 at = f->GetPosition();
    glm::vec2 away(at.x - p.x, at.z - p.z);
    away = glm::length(away) > .01f ? glm::normalize(away) : glm::vec2(1, 0);
    const glm::vec3 spot{p.x + away.x * 1.8f, 0, p.z + away.y * 1.8f};
    const Job* now = f->CurrentActivity();
    if (!now && !f->GetJobs().empty()) now = &f->GetJobs().front();
    if (now && Flat(now->spot, spot) < 2.5f) return; // still heading to (or standing at) a good place
    const auto tile = WalkableTile(farm, spot);
    if (tile.x < 0) return;
    Job job;
    job.type = JobType::Visit;
    job.x = tile.x; job.z = tile.y;
    job.spot = spot;
    job.lookAt = p;
    job.hours = .25f;
    job.label = "Walk with the traveller";
    std::vector<Job> jobs{job};
    f->ClearJobs();
    DressJobs(*f, jobs);
    f->QueueJob(jobs[0]);
    f->errand = "walk with the traveller";
}
