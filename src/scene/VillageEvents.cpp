#include "VillageEvents.h"
#include "Scene.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace {
std::mt19937& Random() { static std::mt19937 random{std::random_device{}()}; return random; }
float Uniform(float a, float b) { return std::uniform_real_distribution<float>(a, b)(Random()); }
float Flat(glm::vec3 a, glm::vec3 b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }
bool IsCrop(TileType t) { return t == TileType::Seeded || t == TileType::Watered || t == TileType::Growing || t == TileType::Grown; }
std::string DayLabel(double totalHours) {
    const float hour = float(std::fmod(totalHours, 24.0));
    const char* period = hour < 5 ? "night" : hour < 12 ? "morning" : hour < 17 ? "afternoon" : hour < 21 ? "evening" : "night";
    return "Day " + std::to_string(int(std::floor(totalHours / 24.0)) + 1) + " " + period;
}
NPC* Owner(Scene& scene, const std::string& id) { return id.empty() ? nullptr : scene.FindNPC(id); }
std::vector<glm::ivec2> TilesOf(const Scene& scene, const FarmPlot& plot, bool (*want)(TileType)) {
    std::vector<glm::ivec2> out;
    const auto& terrain = scene.farm.GetTerrain();
    for (int z = plot.z; z < plot.z + plot.height; ++z)
        for (int x = plot.x; x < plot.x + plot.width; ++x)
            if (const Tile* t = terrain.GetTile(x, z); t && want(t->type)) out.push_back({x, z});
    return out;
}
bool IsGrown(TileType t) { return t == TileType::Grown; }
const char* kGrumbles[] = {"Hmph. You again.", "I know what you did. Keep walking.", "Don't you have somewhere else to be?",
                           "Stay away from my field, traveller.", "Not you. Not today."};
const char* kGreetings[] = {"Good day to you!", "Ah, there's my friend!", "Lovely day, isn't it?", "Hello there!"};
}

VillageEvents::VillageEvents() = default;
VillageEvents::~VillageEvents() = default;

void VillageEvents::Reset() {
    raiders.clear();
    thief.reset();
    nextRaidAt = -1; thiefNight = -1; thiefAt = -1;
    stolen = 0; victim.clear(); thiefRoute.clear();
    chatPairs.clear(); greetedAt.clear();
    status.clear();
}

float VillageEvents::Liking(const Scene& scene, const std::string& npcId) const { return scene.dialogue.Relationship(npcId); }

void VillageEvents::Deed(Scene& scene, const std::string& npcId, float delta, const std::string& memory, int importance) {
    if (npcId.empty()) return;
    scene.dialogue.AdjustRelationship(npcId, delta);
    if (memory.empty() || !scene.dialogue.db.IsOpen()) return;
    ai::Memory m;
    m.npcId = npcId;
    m.gameTime = scene.clock.totalHours;
    m.type = ai::MemoryType::Saw;
    m.about = "player";
    m.importance = importance;
    m.text = DayLabel(m.gameTime) + ": " + memory;
    scene.dialogue.db.AddMemory(std::move(m)); // importance >= 3 is news the chatter passes on
}

float VillageEvents::SeedPriceFactor(const Scene& scene) const {
    const NPC* merchant = scene.Merchant();
    if (!merchant) return 1;
    const float r = Liking(scene, merchant->GetId());
    return 1 + std::max(0.0f, -r) * .8f - std::max(0.0f, r - .4f) * .25f;
}
float VillageEvents::CropPriceFactor(const Scene& scene) const {
    const NPC* merchant = scene.Merchant();
    if (!merchant) return 1;
    const float r = Liking(scene, merchant->GetId());
    return 1 - std::max(0.0f, -r) * .5f + std::max(0.0f, r - .4f) * .25f;
}
bool VillageEvents::MerchantRefuses(const Scene& scene) const {
    const NPC* merchant = scene.Merchant();
    return merchant && Liking(scene, merchant->GetId()) < -.6f;
}

void VillageEvents::PlayerHarvested(Scene& scene, int tileX, int tileZ) {
    NPC* owner = nullptr;
    for (auto& npc : scene.npcs) if (npc->GetTraits().IsFarmer() && npc->GetTraits().farm.Contains(tileX, tileZ)) owner = npc.get();
    if (!owner) return; // not anyone's field
    const glm::vec3 p = scene.player.GetPosition();
    const std::string name = owner->GetTraits().name;
    std::vector<NPC*> witnesses;
    for (auto& npc : scene.npcs) if (!npc->IsHidden() && Flat(npc->GetPosition(), p) < 18) witnesses.push_back(npc.get());
    if (witnesses.empty()) { scene.Log("You took a crop from " + name + "'s field. Nobody saw."); return; }
    const bool ownerSaw = std::find(witnesses.begin(), witnesses.end(), owner) != witnesses.end();
    Deed(scene, owner->GetId(), ownerSaw ? -.3f : -.2f,
         ownerSaw ? "you caught the traveller taking a crop from your field" : "the traveller took a crop from your field behind your back", 4);
    for (NPC* w : witnesses) if (w != owner) {
        Deed(scene, w->GetId(), -.08f, "you saw the traveller take a crop from " + name + "'s field", 3);
        scene.dialogue.ShowBubble(w->GetId(), "Hey! That's " + name + "'s!", 4);
    }
    if (ownerSaw) { scene.dialogue.ShowBubble(owner->GetId(), "Thief! Those are my crops!", 4); owner->Emote(scene.ClipFor(*owner, "argue"), 3); }
    scene.interactionMessage = witnesses.front()->GetTraits().name + " saw you take that.";
    scene.messageTimer = 3;
    scene.Log("Player took a crop from " + name + "'s field in sight of " + std::to_string(witnesses.size()) + " villagers.");
}

bool VillageEvents::RaidOn(const std::string& ownerId, glm::vec3& at, glm::ivec2& tile) const {
    for (const auto& r : raiders)
        if (r.owner == ownerId && r.landed && !r.fleeing) { at = r.position; tile = {r.tileX, r.tileZ}; return true; }
    return false;
}

void VillageEvents::SendCrows(Scene& scene, const std::string& ownerId, bool fox) {
    // The farmer with the most crops (or the one asked for).
    NPC* owner = nullptr;
    size_t most = 0;
    for (auto& npc : scene.npcs) {
        if (!npc->GetTraits().IsFarmer() || (!ownerId.empty() && npc->GetId() != ownerId)) continue;
        const size_t crops = TilesOf(scene, npc->GetTraits().farm, IsCrop).size();
        if (crops > most) { most = crops; owner = npc.get(); }
    }
    if (!owner) { scene.Log("No field has crops for the crows."); return; }
    const auto tiles = TilesOf(scene, owner->GetTraits().farm, IsCrop);
    const int count = fox ? 1 : 3 + int(Random()() % 2);
    const float from = Uniform(0, 6.28f);
    for (int i = 0; i < count; ++i) {
        Raider r;
        r.kind = fox ? "fox" : "crow";
        r.owner = owner->GetId();
        const auto tile = tiles[Random()() % tiles.size()];
        r.tileX = tile.x; r.tileZ = tile.y;
        r.target = TileCenter(scene.farm, tile.x, tile.y) + glm::vec3(Uniform(-.6f, .6f), 0, Uniform(-.6f, .6f));
        r.target.y = scene.farm.GetHeightAt(r.target.x, r.target.z);
        const float a = from + Uniform(-.4f, .4f);
        r.position = r.target + glm::vec3(std::sin(a), 0, std::cos(a)) * (fox ? 28.0f : 30.0f) + glm::vec3(0, fox ? 0 : 14 + i, 0);
        if (fox) r.position.y = scene.farm.GetHeightAt(r.position.x, r.position.z);
        raiders.push_back(r);
    }
    scene.Log(std::string(fox ? "A fox is sneaking" : "Crows are flying") + " to " + owner->GetTraits().name + "'s field.");
}

void VillageEvents::ScareRaiders(Scene& scene, const std::string& owner, const std::string& by) {
    bool any = false;
    for (auto& r : raiders) if (r.owner == owner && !r.fleeing) {
        r.fleeing = true; r.fleeTime = 0; any = true;
        const glm::vec3 from = by == "player" ? scene.player.GetPosition() : (Owner(scene, by) ? Owner(scene, by)->GetPosition() : r.position);
        glm::vec3 away = r.position - from; away.y = 0;
        away = glm::length(away) > .01f ? glm::normalize(away) : glm::vec3(1, 0, 0);
        r.target = r.position + away * 40.0f + glm::vec3(0, r.kind == "crow" ? 20 : 0, 0);
    }
    if (!any) return;
    NPC* farmer = Owner(scene, owner);
    const std::string name = farmer ? farmer->GetTraits().name : "the";
    if (by == "player") {
        Deed(scene, owner, .07f, "the traveller chased the crows and foxes off your field", 3);
        scene.interactionMessage = "You scared them off " + name + "'s field.";
        scene.messageTimer = 3;
        if (farmer && !farmer->IsHidden() && Flat(farmer->GetPosition(), scene.player.GetPosition()) < 25)
            scene.dialogue.ShowBubble(owner, "Thank you, friend!", 4);
    } else if (Owner(scene, by)) {
        scene.dialogue.ShowBubble(by, "Shoo! Get away!", 3);
    }
    scene.Log("Raiders scared off " + name + "'s field by " + (by == "player" ? std::string("the player") : by) + ".");
}

void VillageEvents::UpdateRaiders(Scene& scene, float dt, double gameHours) {
    const double now = scene.clock.totalHours;
    const float hour = scene.clock.HourOfDay();
    if (nextRaidAt < 0) nextRaidAt = now + Uniform(2.5f, 5.0f);
    if (raiders.empty() && now >= nextRaidAt) {
        if (hour >= 7 && hour < 17.5f) SendCrows(scene);
        else if (hour >= 18 && hour < 20.5f && Random()() % 3 == 0) SendCrows(scene, "", true);
        nextRaidAt = now + Uniform(5.0f, 10.0f);
    }
    const glm::vec3 player = scene.player.GetPosition();
    for (auto& r : raiders) {
        const bool crow = r.kind == "crow";
        if (r.fleeing) {
            r.fleeTime += dt;
            glm::vec3 d = r.target - r.position;
            const float len = glm::length(d);
            if (len > .01f) r.position += d / len * std::min(len, (crow ? 9.0f : 6.0f) * dt);
            r.yaw = std::atan2(d.x, d.z);
            continue;
        }
        if (!r.landed) {
            glm::vec3 d = r.target - r.position;
            const float len = glm::length(d);
            const float step = (crow ? 7.0f : 3.5f) * dt;
            if (len <= step) { r.position = r.target; r.landed = true; }
            else r.position += d / len * step;
            if (!crow) r.position.y = scene.farm.GetHeightAt(r.position.x, r.position.z);
            r.yaw = std::atan2(d.x, d.z);
            continue;
        }
        // Eating: after a while the crop is gone and it hops to the next one.
        r.eat += float(gameHours);
        if (r.eat >= (crow ? 1.2f : .7f)) {
            r.eat = 0;
            const Tile* t = scene.farm.GetTerrain().GetTile(r.tileX, r.tileZ);
            if (t && IsCrop(t->type) && scene.farm.SetTile(r.tileX, r.tileZ, TileType::Plot))
                scene.Log("A " + r.kind + " ate a crop on " + (Owner(scene, r.owner) ? Owner(scene, r.owner)->GetTraits().name : r.owner) + "'s field.");
            const NPC* farmer = Owner(scene, r.owner);
            const auto tiles = farmer ? TilesOf(scene, farmer->GetTraits().farm, IsCrop) : std::vector<glm::ivec2>{};
            if (tiles.empty()) { r.fleeing = true; r.target = r.position + glm::vec3(30, crow ? 20 : 0, 30); continue; }
            const auto tile = tiles[Random()() % tiles.size()];
            r.tileX = tile.x; r.tileZ = tile.y; r.landed = false;
            r.target = TileCenter(scene.farm, tile.x, tile.y) + glm::vec3(Uniform(-.6f, .6f), 0, Uniform(-.6f, .6f));
            r.target.y = scene.farm.GetHeightAt(r.target.x, r.target.z);
        }
    }
    // Scared by the player walking up, or by any villager close by (the farmer runs at them).
    std::vector<std::pair<std::string, std::string>> scares;
    for (const auto& r : raiders) {
        if (!r.landed || r.fleeing) continue;
        if (Flat(player, r.position) < (r.kind == "crow" ? 4.5f : 5.0f)) { scares.push_back({r.owner, "player"}); continue; }
        for (const auto& npc : scene.npcs)
            if (!npc->IsHidden() && Flat(npc->GetPosition(), r.position) < (npc->IsChasing() ? 3.0f : 2.0f)) { scares.push_back({r.owner, npc->GetId()}); break; }
    }
    for (const auto& [owner, by] : scares) ScareRaiders(scene, owner, by);
    raiders.erase(std::remove_if(raiders.begin(), raiders.end(), [](const Raider& r) { return r.fleeing && r.fleeTime > 6; }), raiders.end());
}

void VillageEvents::SendThief(Scene& scene) {
    if (thief) return;
    // The field with the most ripe crops.
    NPC* target = nullptr;
    size_t most = 0;
    for (auto& npc : scene.npcs) {
        if (!npc->GetTraits().IsFarmer()) continue;
        const size_t grown = TilesOf(scene, npc->GetTraits().farm, IsGrown).size();
        if (grown > most) { most = grown; target = npc.get(); }
    }
    if (!target) { scene.Log("A thief looked around, but no field had ripe crops."); return; }
    const auto tiles = TilesOf(scene, target->GetTraits().farm, IsGrown);
    // Come in along the nearest road from the edge of the map.
    const float edge = scene.farm.GetWorldSize() * .5f - 6;
    const glm::vec3 field = TileCenter(scene.farm, tiles.front().x, tiles.front().y);
    const glm::vec3 ends[] = {{0, 0, -edge}, {edge, 0, 0}, {0, 0, edge}, {-edge, 0, 0}};
    thiefExit = *std::min_element(std::begin(ends), std::end(ends), [&](glm::vec3 a, glm::vec3 b) { return Flat(a, field) < Flat(b, field); });
    thiefExit.y = scene.farm.GetHeightAt(thiefExit.x, thiefExit.z);
    auto npc = std::make_unique<NPC>();
    npc->SetId("thief");
    NPCTraits traits; traits.name = "Thief"; traits.persona = "A stranger in a dark coat."; traits.role = "merchant";
    npc->SetTraits(traits);
    npc->Init(ModelType::CityDweller2);
    npc->SetTransform(thiefExit + glm::vec3(0, npc->GetGroundOffset(), 0), 0, 1);
    thiefRoute = scene.farm.FindPath(npc->GetPosition(), field, .3f);
    if (thiefRoute.empty()) { scene.Log("The thief found no way in."); return; }
    thief = std::move(npc);
    victim = target->GetId();
    thiefTile = tiles.front();
    phase = ThiefPhase::Approach;
    stolen = 0; stealTimer = 0;
    scene.Log("A thief is sneaking toward " + target->GetTraits().name + "'s field.");
}

void VillageEvents::UpdateThief(Scene& scene, float dt, double gameHours) {
    const double now = scene.clock.totalHours;
    const int day = scene.clock.Day();
    // Decide each evening whether a thief comes tonight (not on the first night).
    if (day != thiefNight) {
        thiefNight = day;
        thiefAt = day >= 2 && Random()() % 100 < 35 ? (day - 1) * 24.0 + Uniform(21.5f, 26.0f) : -1;
    }
    if (!thief && thiefAt >= 0 && now >= thiefAt) { thiefAt = -1; SendThief(scene); }
    if (!thief) return;
    NPC& t = *thief;
    NPC* farmer = Owner(scene, victim);
    const std::string name = farmer ? farmer->GetTraits().name : "a farmer";
    const auto follow = [&](float speed) {
        if (thiefRoute.empty()) return true;
        glm::vec3 w = thiefRoute.front(); w.y = t.GetPosition().y;
        if (Flat(w, t.GetPosition()) < .2f) { thiefRoute.erase(thiefRoute.begin()); return thiefRoute.empty(); }
        t.Move(w, speed, dt);
        return false;
    };
    const auto flee = [&](const std::string& by) {
        phase = ThiefPhase::Flee;
        thiefRoute = scene.farm.FindPath(t.GetPosition(), thiefExit, .3f);
        if (farmer && stolen > 0) farmer->SetStoredCrops(farmer->GetStoredCrops() + stolen); // dropped while running
        if (by == "player") {
            Deed(scene, victim, .2f, "the traveller chased a thief off your field in the night and saved " + std::to_string(stolen) + " crops", 4);
            for (auto& npc : scene.npcs) if (npc->GetId() != victim && npc->GetTraits().IsFarmer()) scene.dialogue.AdjustRelationship(npc->GetId(), .04f);
            scene.interactionMessage = "You chased the thief off " + name + "'s field!";
            scene.messageTimer = 3.5f;
        } else if (NPC* hero = Owner(scene, by)) {
            scene.Log(hero->GetTraits().name + " chased the thief off.");
        }
        scene.Log("The thief runs" + std::string(stolen ? ", dropping " + std::to_string(stolen) + " crops" : "") + ".");
        stolen = 0;
    };
    // Spotted?
    if (phase != ThiefPhase::Flee) {
        if (Flat(scene.player.GetPosition(), t.GetPosition()) < 7) flee("player");
        else for (auto& npc : scene.npcs) {
            if (npc->IsHidden()) continue;
            const float d = Flat(npc->GetPosition(), t.GetPosition());
            if (d < 4) { flee(npc->GetId()); break; }
            if (d < 12 && npc->GetTraits().personality.courage >= .5f && !npc->IsChasing() && npc->GetTraits().IsFarmer()) {
                int tx, tz;
                if (scene.farm.GetTerrain().WorldToTile(t.GetPosition().x, t.GetPosition().z, tx, tz)) {
                    npc->ClearJobs();
                    Job chase; chase.type = JobType::Chase; chase.x = tx; chase.z = tz; chase.hours = .05f;
                    chase.spot = t.GetPosition(); chase.spot.y = 0; chase.lookAt = t.GetPosition(); chase.label = "Chase the thief";
                    npc->QueueJob(chase);
                    scene.dialogue.ShowBubble(npc->GetId(), "Stop, thief!", 3);
                }
            }
        }
    }
    switch (phase) {
    case ThiefPhase::Approach:
        status = "Thief: sneaking to " + name + "'s field";
        if (follow(2.4f)) { phase = ThiefPhase::Steal; t.SetState(CharacterState::UsingTool); }
        break;
    case ThiefPhase::Steal: {
        status = "Thief: stealing from " + name + "'s field (" + std::to_string(stolen) + ")";
        stealTimer += float(gameHours);
        if (stealTimer < .35f) break;
        stealTimer = 0;
        if (scene.farm.SetTile(thiefTile.x, thiefTile.y, TileType::Plot)) ++stolen;
        const auto tiles = farmer ? TilesOf(scene, farmer->GetTraits().farm, IsGrown) : std::vector<glm::ivec2>{};
        if (stolen >= 4 || tiles.empty()) { phase = ThiefPhase::Leave; thiefRoute = scene.farm.FindPath(t.GetPosition(), thiefExit, .3f); t.Idle(); break; }
        thiefTile = tiles.front();
        thiefRoute = scene.farm.FindPath(t.GetPosition(), TileCenter(scene.farm, thiefTile.x, thiefTile.y), .3f);
        phase = ThiefPhase::Approach;
        break;
    }
    case ThiefPhase::Leave:
    case ThiefPhase::Flee: {
        status = phase == ThiefPhase::Flee ? "Thief: running away" : "Thief: leaving with " + std::to_string(stolen) + " crops";
        const bool running = phase == ThiefPhase::Flee;
        if (follow(running ? 5.5f : 2.6f) || Flat(t.GetPosition(), thiefExit) < 1.5f) {
            if (stolen > 0 && farmer) {
                ai::Memory m;
                m.npcId = victim; m.gameTime = now; m.type = ai::MemoryType::Saw; m.importance = 4;
                m.text = DayLabel(now) + ": someone stole " + std::to_string(stolen) + " ripe crops from your field in the night";
                if (scene.dialogue.db.IsOpen()) scene.dialogue.db.AddMemory(std::move(m));
                farmer->GetNeeds().value[NeedFun] = std::max(0.0f, farmer->GetNeeds().value[NeedFun] - .25f);
                scene.Log("The thief got away with " + std::to_string(stolen) + " of " + name + "'s crops.");
            }
            thief.reset();
            status.clear();
            return;
        }
        break;
    }
    }
    t.Update(dt);
    t.ResolveGround(scene.farm);
}

void VillageEvents::UpdateSocial(Scene& scene, float dt) {
    (void)dt;
    const glm::vec3 player = scene.player.GetPosition();
    for (auto& npc : scene.npcs) {
        if (npc->IsHidden()) continue;
        const std::string& id = npc->GetId();
        // Gossip: a new chat pulls a milder opinion of the player toward the partner's stronger one
        // (stories spread; a grudge doesn't fade just from talking to someone who has no view).
        const std::string partner = scene.dialogue.ChatPartner(id);
        if (partner.empty()) chatPairs.erase(id);
        else if (chatPairs[id] != partner) {
            chatPairs[id] = partner;
            const float mine = Liking(scene, id), theirs = Liking(scene, partner);
            if (std::abs(theirs) > std::abs(mine)) scene.dialogue.AdjustRelationship(id, (theirs - mine) * .15f);
        }
        if (scene.dialogue.IsOpen() && scene.dialogue.TalkingTo() == id) continue;
        if (!partner.empty() || npc->IsSeated()) continue;
        const float r = Liking(scene, id);
        const float d = Flat(npc->GetPosition(), player);
        double& last = greetedAt[id];
        if (r < -.3f && d < 3.2f && realTime - last > 50) {
            last = realTime;
            scene.dialogue.ShowBubble(id, kGrumbles[Random()() % std::size(kGrumbles)], 3.5);
            npc->Emote(scene.ClipFor(*npc, "argue"), 3);
        } else if (r > .45f && d > 2.5f && d < 7 && realTime - last > 120) {
            last = realTime;
            npc->Emote(scene.ClipFor(*npc, "wave"), 2.5f);
            if (Random()() % 2) scene.dialogue.ShowBubble(id, kGreetings[Random()() % std::size(kGreetings)], 3);
        }
    }
}

void VillageEvents::Update(Scene& scene, float dt, double gameHours) {
    realTime += dt;
    UpdateRaiders(scene, dt, gameHours);
    UpdateThief(scene, dt, gameHours);
    UpdateSocial(scene, dt);
    if (!thief) {
        status.clear();
        for (const auto& r : raiders) if (!r.fleeing) { status = (r.kind == "crow" ? "Crows on " : "A fox on ") + r.owner + "'s field"; break; }
    }
}
