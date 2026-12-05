#include "Scene.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <iterator>
#include "persistence/ScenePersistence.h"
#include "persistence/WorldStore.h"
#include <random>
#include "NPC/JobPlanner.h"

world::WorldSnapshot Scene::CaptureWorld() const { return world::ScenePersistence::Capture(*this); }
world::WorldQuery Scene::ObserveWorld() const { return world::WorldQuery(CaptureWorld()); }
world::Result Scene::SaveWorld(const std::filesystem::path& path) {
    auto result=world::WorldStore::Write(path,CaptureWorld());
    Log(result ? "Saved world: " + path.string() : "Save failed: " + result.error);
    return result;
}
world::Result Scene::LoadWorld(const std::filesystem::path& path) {
    auto loaded=world::WorldStore::Read(path);
    world::Result result=loaded ? world::ScenePersistence::Restore(*this,*loaded.snapshot) : world::Result{false,loaded.error};
    Log(result ? "Loaded world: " + path.string() : "Load failed: " + result.error);
    return result;
}
bool Scene::PaintFarmTile(int x, int z, bool add) { return farm.PaintTile(x,z,add); }
bool Scene::SetTileBlocked(int x, int z, bool blocked) {
    const auto* tile=farm.GetTerrain().GetTile(x,z);
    if(!tile || (!blocked && tile->type!=TileType::Blocked)) return false;
    collidersDirty=true;
    return farm.SetTile(x,z,blocked ? TileType::Blocked : TileType::Grass);
}
const world::MapLabel* Scene::FindLabel(const std::string& id) const {
    for(const auto& label:labels) if(label.id==id) return &label;
    return nullptr;
}
// Random persistent IDs survive renames, reordering and save/load without a counter.
static std::string NewId(Scene& scene, const char* prefix) {
    std::random_device random;
    std::string id;
    do {
        id=prefix;
        for(int i=0;i<32;++i) id += "0123456789abcdef"[random() & 15];
    } while(scene.FindLabel(id) || scene.FindNPC(id) || scene.FindProp(id) || id==scene.playerId);
    return id;
}
std::string Scene::AddLabel(const std::string& name, glm::vec3 center) {
    if(labels.size()>=4096 || !world::ValidLabelContent(name,center,farm.GetWorldSize()*.5f)) return {};
    const auto id=NewId(*this,"label_");
    labels.push_back({id,name,center});
    return id;
}
const world::Prop* Scene::FindProp(const std::string& id) const {
    for(const auto& prop:props) if(prop.id==id) return &prop;
    return nullptr;
}
std::string Scene::AddProp(const std::string& model, glm::vec3 position, float yaw, float scale) {
    if(props.size()>=8192 || !world::ValidPropModel(model) || !farm.IsInBounds(position.x,position.z) ||
        !(scale>0) || !propModels.Get(model)) return {};
    position.y=farm.GetHeightAt(position.x,position.z);
    const auto id=NewId(*this,"prop_");
    props.push_back({id,model,position,yaw,scale,PropFootprint(model,scale)});
    farm.SetOccupancy(props); collidersDirty=true; ++propsRevision;
    return id;
}
bool Scene::UpdateProp(const std::string& id, glm::vec3 position, float yaw, float scale) {
    if(!farm.IsInBounds(position.x,position.z) || !(scale>0) || !std::isfinite(yaw)) return false;
    for(auto& prop:props) if(prop.id==id) {
        prop.position={position.x,farm.GetHeightAt(position.x,position.z),position.z};
        if(prop.scale>0) prop.footprint*=scale/prop.scale;
        prop.yaw=yaw; prop.scale=scale;
        farm.SetOccupancy(props); collidersDirty=true; ++propsRevision;
        return true;
    }
    return false;
}
bool Scene::RemoveProp(const std::string& id) {
    const auto it=std::find_if(props.begin(),props.end(),[&](const auto& prop) { return prop.id==id; });
    if(it==props.end()) return false;
    props.erase(it);
    farm.SetOccupancy(props); collidersDirty=true; ++propsRevision;
    return true;
}
const ColliderWorld& Scene::Colliders() {
    if(!collidersDirty) return colliders;
    collidersDirty=false;
    colliders.Clear();
    for(const auto& prop:props) {
        const auto entry=std::find_if(propCatalog.begin(),propCatalog.end(),[&](const auto& e) { return e.model==prop.model; });
        const std::string blocks=entry!=propCatalog.end() ? entry->blocks : (prop.footprint.x>0 ? "footprint" : "");
        const glm::vec2 at{prop.position.x,prop.position.z};
        if(blocks=="footprint") colliders.Add({at,prop.footprint,prop.yaw,0});
        else if(blocks=="trunk") colliders.Add({at,{},0,.35f});
        else if(blocks=="circle") { // barrels, crates, rocks: round enough
            const auto half=propModels.HalfExtents(prop.model,prop.scale);
            colliders.Add({at,{},0,std::max(half.x,half.y)*.8f});
        }
    }
    // Painted Blocked tiles and water: square tiles.
    const auto& terrain=farm.GetTerrain();
    const int n=terrain.GetNumTiles();
    const float size=terrain.GetTileSize(), half=terrain.GetHalfSize();
    for(int z=0;z<n;++z) for(int x=0;x<n;++x)
        if(terrain.GetTile(x,z)->type==TileType::Blocked)
            colliders.Add({{-half+(x+.5f)*size,-half+(z+.5f)*size},glm::vec2(size*.5f),0,0});
    return colliders;
}
glm::vec2 Scene::PropFootprint(const std::string& model, float scale) {
    const auto entry=std::find_if(propCatalog.begin(),propCatalog.end(),[&](const auto& e) { return e.model==model; });
    if(entry==propCatalog.end() || entry->blocks.empty()) return glm::vec2(0);
    if(entry->blocks=="trunk") return glm::vec2(.35f); // only the trunk's own tile
    if(entry->blocks=="circle") return glm::vec2(0);   // small round decor: collides but never blocks a tile
    return propModels.HalfExtents(model,scale)*.9f;     // slightly inside the walls so gates stay open
}
bool Scene::UpdateLabel(const std::string& id, const std::string& name, glm::vec3 center) {
    if(!world::ValidLabelContent(name,center,farm.GetWorldSize()*.5f)) return false;
    for(auto& label:labels) if(label.id==id) { label.name=name; label.center=center; return true; }
    return false;
}
bool Scene::RemoveLabel(const std::string& id) {
    const auto it=std::find_if(labels.begin(),labels.end(),[&](const auto& label) { return label.id==id; });
    if(it==labels.end()) return false;
    labels.erase(it); return true;
}

NPC* Scene::FindNPC(const std::string& id) {
    for(auto& npc:npcs) if(npc->GetId()==id) return npc.get();
    return nullptr;
}

// Spawn one NPC per persona file and till its farm plot.
static void SpawnVillagers(Scene& scene) {
    namespace fs = std::filesystem;
    std::vector<fs::path> files;
    std::error_code error;
    for(const auto& entry : fs::directory_iterator("../assets/personas", error))
        if(entry.path().extension()==".json") files.push_back(entry.path());
    std::sort(files.begin(), files.end());
    for(const auto& file : files) {
        try {
            auto npc=std::make_unique<NPC>();
            npc->SetId(file.stem().string());
            npc->SetTraits(LoadNPCPersona(file));
            scene.npcs.push_back(std::move(npc));
        } catch(const std::exception& e) { scene.Log(std::string("Skipped persona: ") + e.what()); }
    }
    if(scene.npcs.empty()) {
        scene.Log("No personas found; using a default farmer.");
        auto npc=std::make_unique<NPC>();
        NPCTraits traits; traits.farm={14,14,4,4};
        npc->SetTraits(traits);
        scene.npcs.push_back(std::move(npc));
    }
}

// Load each NPC's model, till its plot and stand it at home (the farmstead gate, or in front of the plot).
// Farmers take the farmsteads in order; the tavern keeper has no farm and starts at the tavern door.
static void PlaceVillagers(Scene& scene, const VillageLayout& village) {
    const auto& farmsteads=village.farmsteads;
    auto& terrain=scene.farm.GetTerrain();
    size_t farmer=0;
    for(size_t n=0; n<scene.npcs.size(); ++n) {
        auto& npc=scene.npcs[n];
        ModelType type=ModelType::Peasant1;
        if(!FindModelById(npc->GetTraits().model, type)) scene.Log("Unknown model for " + npc->GetId());
        npc->Init(type);
        if(npc->GetTraits().IsKeeper()) {
            auto traits=npc->GetTraits(); traits.farm={}; npc->SetTraits(traits);
            glm::vec3 door=village.tavernDoor;
            door.y=scene.farm.GetHeightAt(door.x,door.z)+npc->GetGroundOffset();
            npc->SetTransform(door, 0, 1);
            continue;
        }
        const size_t i=farmer++;
        if(i<farmsteads.size()) { // the village layout decides where each farm is
            auto traits=npc->GetTraits();
            traits.farm=farmsteads[i].plot; // the layout owns plots; personas don't carry one
            npc->SetTraits(traits);
        }
        const auto& plot=npc->GetTraits().farm;
        for(int z=plot.z; z<plot.z+plot.height; ++z) for(int x=plot.x; x<plot.x+plot.width; ++x) {
            const auto* tile=terrain.GetTile(x,z);
            if(tile && !tile->IsFarm()) scene.farm.PaintTile(x,z,true);
        }
        glm::vec3 home=i<farmsteads.size() ? farmsteads[i].home :
            TileCenter(scene.farm, plot.x + plot.width/2, std::min(plot.z + plot.height, terrain.GetNumTiles()-1));
        home.y=scene.farm.GetHeightAt(home.x,home.z)+npc->GetGroundOffset();
        npc->SetTransform(home, 0, 1);
    }
}

// Sky gradient keyframes by hour, blended linearly: night, dawn, day, dusk, night.
static SkyColors SkyColorsAt(float hour) {
    struct Key { float hour; glm::vec3 zenith, horizon; float night; };
    static const Key keys[] = {
        { 0.0f, {0.02f, 0.03f, 0.08f}, {0.05f, 0.07f, 0.15f}, 1},
        { 4.5f, {0.02f, 0.03f, 0.08f}, {0.05f, 0.07f, 0.15f}, 1},
        { 5.5f, {0.10f, 0.12f, 0.30f}, {0.55f, 0.32f, 0.38f}, .6f}, // first light: pink horizon
        { 6.5f, {0.28f, 0.40f, 0.70f}, {0.98f, 0.62f, 0.38f}, 0},   // dawn: orange horizon, light blue above
        { 8.0f, {0.25f, 0.45f, 0.90f}, {0.70f, 0.82f, 0.95f}, 0},   // day
        {17.0f, {0.25f, 0.45f, 0.90f}, {0.70f, 0.82f, 0.95f}, 0},
        {18.2f, {0.22f, 0.25f, 0.52f}, {0.98f, 0.48f, 0.28f}, 0},   // dusk: orange horizon
        {19.3f, {0.08f, 0.07f, 0.22f}, {0.42f, 0.22f, 0.40f}, .6f}, // purple afterglow
        {20.5f, {0.02f, 0.03f, 0.08f}, {0.05f, 0.07f, 0.15f}, 1},
        {24.0f, {0.02f, 0.03f, 0.08f}, {0.05f, 0.07f, 0.15f}, 1},
    };
    int i = 0;
    while (i + 2 < int(std::size(keys)) && hour >= keys[i + 1].hour) ++i;
    const auto& a = keys[i]; const auto& b = keys[i + 1];
    const float t = std::clamp((hour - a.hour) / (b.hour - a.hour), 0.0f, 1.0f);
    return {glm::mix(a.zenith, b.zenith, t), glm::mix(a.horizon, b.horizon, t), a.night + (b.night - a.night) * t};
}

void Scene::Init() {
    sky.Init();
    SpawnVillagers(*this);
    const std::filesystem::path villageFile="../assets/world/village.json";
    propCatalog=LoadPropCatalog(villageFile);
    for(const auto& entry:propCatalog) {
        propModels.SetSway(entry.model,entry.sway);
        if(entry.light.radius>0) propModels.SetGlow(entry.model,entry.light.glow);
    }
    VillageLayout village;
    try {
        std::vector<std::string> names;
        for(const auto& npc:npcs) if(!npc->GetTraits().IsKeeper()) names.push_back(npc->GetTraits().name);
        village=BuildVillage(villageFile,names,propModels);
        farm.Init(village.farm);
    } catch(const std::exception& e) {
        Log(std::string("Village layout unavailable, using an empty field: ") + e.what());
        village=VillageLayout{}; village.playerStart={0,0,6};
        farm.Init(32, 2);
    }
    PlaceVillagers(*this, village);
    std::string economyError;
    economy=LoadEconomy("../assets/world/market.json", economyError);
    if(!economyError.empty()) Log("Market prices unavailable, using defaults: " + economyError);
    for(const auto& prop:village.props) {
        if(AddProp(prop.model,prop.position,prop.yaw,prop.scale).empty()) Log("Skipped prop: " + prop.model);
    }
    for(const auto& label:village.labels) AddLabel(label.name,label.center);
    // Navigation check: every villager should reach every tile of its own plot.
    int occupied=0;
    auto& terrain=farm.GetTerrain();
    const int n=terrain.GetNumTiles();
    for(int z=0;z<n;++z) for(int x=0;x<n;++x) occupied+=terrain.GetTile(x,z)->occupied;
    Log("Navigation: " + std::to_string(occupied) + " tiles blocked by buildings, fences and trees.");
    for(const auto& npc:npcs) {
        const auto reach=farm.ReachableFrom(npc->GetPosition());
        const auto& p=npc->GetTraits().farm;
        int missing=0;
        for(int z=p.z;z<p.z+p.height;++z) for(int x=p.x;x<p.x+p.width;++x) missing+=!reach[size_t(z)*n+x];
        if(missing) Log(npc->GetId() + ": " + std::to_string(missing) + " plot tiles unreachable from home.");
    }
    // Daily routine places, snapped to the nearest walkable tile.
    const auto walkable=[&](glm::vec3 w) {
        int tx, tz;
        if(w==glm::vec3(0) || !terrain.WorldToTile(w.x,w.z,tx,tz)) return glm::ivec2(-1);
        for(int r=0;r<=3;++r) for(int dz=-r;dz<=r;++dz) for(int dx=-r;dx<=r;++dx) {
            if(std::max(std::abs(dx),std::abs(dz))!=r) continue;
            const auto* tile=terrain.GetTile(tx+dx,tz+dz);
            if(tile && tile->IsWalkable() && !tile->IsFarm()) return glm::ivec2(tx+dx,tz+dz);
        }
        return glm::ivec2(-1);
    };
    routines.assign(npcs.size(), {});
    marketSpots=village.marketSpots;
    tavernSeats=village.tavernSeats;
    seatOwners.assign(tavernSeats.size(), {});
    size_t farmer=0;
    for(size_t i=0;i<npcs.size();++i) {
        auto& r=routines[i];
        if(npcs[i]->GetTraits().IsKeeper()) {
            // Home is the tavern; the keeper tends a spot beside each table, between two seats.
            r.home=walkable(village.tavernDoor); r.homeLook=village.tavernDoor*2.0f-village.tavern; // face the garden
            for(size_t t=0;t<village.tavernTables.size() && 4*t+2<village.tavernSeats.size();++t) {
                const auto table=village.tavernTables[t];
                const auto spot=table+(village.tavernSeats[4*t].spot-table+village.tavernSeats[4*t+2].spot-table)*.75f;
                int tx, tz;
                if(!terrain.WorldToTile(spot.x,spot.z,tx,tz)) continue;
                r.serveTiles.push_back({tx,tz}); r.serveSpots.push_back(spot); r.serveLooks.push_back(table);
            }
            continue;
        }
        const size_t k=farmer++;
        if(k<village.farmsteads.size()) { r.home=walkable(village.farmsteads[k].door); r.homeLook=village.farmsteads[k].house; }
        // Side by side at the well instead of on top of each other.
        r.well=walkable(village.wellSpot+glm::vec3(float(int(k%3)-1)*1.6f,0,0)); r.wellLook=village.well;
        r.store=walkable(village.storeSpot); r.storeLook=village.store;
        if(!village.chatSpots.empty()) r.chat=walkable(village.chatSpots[k%village.chatSpots.size()]);
        r.chatLook=village.plaza;
        if(!village.marketSpots.empty()) {
            r.market=walkable(village.marketSpots[k%village.marketSpots.size()]);
            r.marketLook=village.marketLooks[k%village.marketSpots.size()];
        }
    }
    const auto start=village.playerStart;
    player.Restore({start.x, farm.GetHeightAt(start.x, start.z), start.z}, {village.playerYaw, 0});
    player.Update(0, farm.GetHeightAt(start.x, start.z));
    Log("Scene ready. F1 opens the editor.");
}
// Player and NPCs gently push each other apart (NPCs asleep indoors don't count),
// then get pushed back out of anything solid.
static void SeparateWalkersPass(Scene& scene, bool includePlayer) {
    std::vector<NPC*> walkers;
    for(auto& npc:scene.npcs) if(!npc->IsHidden()) walkers.push_back(npc.get());
    const auto flat=[](glm::vec3 p) { return glm::vec2(p.x,p.z); };
    for(size_t i=0;i<walkers.size();++i) {
        for(size_t j=i+1;j<walkers.size();++j) {
            auto a=flat(walkers[i]->GetPosition()), b=flat(walkers[j]->GetPosition());
            SeparateWalkers(a,Scene::npcRadius,b,Scene::npcRadius);
            auto pa=walkers[i]->GetPosition(), pb=walkers[j]->GetPosition();
            walkers[i]->SetTransform({a.x,pa.y,a.y},walkers[i]->GetRotation(),walkers[i]->GetScale());
            walkers[j]->SetTransform({b.x,pb.y,b.y},walkers[j]->GetRotation(),walkers[j]->GetScale());
        }
        if(includePlayer) {
            auto p=flat(scene.player.GetPosition()), n=flat(walkers[i]->GetPosition());
            auto pn=walkers[i]->GetPosition();
            SeparateWalkers(p,Scene::playerRadius,n,Scene::npcRadius,.8f);
            const auto pp=scene.player.GetPosition();
            const auto solved=scene.Colliders().Resolve(p,Scene::playerRadius);
            scene.player.SetPosition({solved.x,pp.y,solved.y});
            const auto npcSolved=scene.Colliders().Resolve(n,Scene::npcRadius);
            walkers[i]->SetTransform({npcSolved.x,pn.y,npcSolved.y},walkers[i]->GetRotation(),walkers[i]->GetScale());
        }
    }
}
// The coins a villager paid at the end of a tavern visit go to the keeper.
static void PayKeeper(Scene& scene, NPC& guest) {
    for (auto& npc : scene.npcs) {
        if (!npc->GetTraits().IsKeeper()) continue;
        auto traits = npc->GetTraits();
        traits.money += guest.tavernPayment;
        npc->SetTraits(traits);
        scene.Log(guest.GetTraits().name + " paid " + std::to_string(guest.tavernPayment) + " coins to " + traits.name + ".");
        break;
    }
    guest.tavernPayment = 0;
}
// Ask the day planner for the NPC's next jobs. A farmer heading to the tavern tonight first
// reserves a free garden seat, so two villagers never share one.
static void PlanNPC(Scene& scene, size_t index) {
    NPC& npc = *scene.npcs[index];
    if (index >= scene.routines.size()) {
        for (const auto& job : PlanJobs(npc.GetTraits(), scene.farm, npc.GetPosition())) npc.QueueJob(job);
        return;
    }
    DayState day;
    day.hour = scene.clock.HourOfDay();
    day.hoursSinceWell = npc.hoursSinceWell;
    day.storedCrops = npc.GetStoredCrops();
    day.day = scene.clock.Day();
    day.id = unsigned(index);
    if (npc.GetTraits().IsKeeper()) {
        for (const auto& job : PlanKeeperDay(scene.routines[index], day, scene.economy)) npc.QueueJob(job);
        return;
    }
    VillagePlaces places = scene.routines[index];
    int seat = -1;
    if (day.hour >= 19 && day.hour < 21 && EveningChoice(npc.GetTraits(), day.day, day.id) == Leisure::Tavern) {
        for (size_t i = 0; i < scene.seatOwners.size() && seat < 0; ++i) if (scene.seatOwners[i] == npc.GetId()) seat = int(i);
        for (size_t i = 0; i < scene.seatOwners.size() && seat < 0; ++i) if (scene.seatOwners[i].empty()) seat = int(i);
        int tx, tz;
        if (seat >= 0 && scene.farm.GetTerrain().WorldToTile(scene.tavernSeats[seat].spot.x, scene.tavernSeats[seat].spot.z, tx, tz)) {
            places.seat = {tx, tz};
            places.seatSpot = scene.tavernSeats[seat].spot;
            places.seatLook = scene.tavernSeats[seat].table;
        }
    }
    const auto jobs = PlanDay(npc.GetTraits(), scene.farm, npc.GetPosition(), places, day, scene.economy);
    for (const auto& job : jobs) {
        npc.QueueJob(job);
        if (job.type == JobType::VisitTavern && seat >= 0) scene.seatOwners[seat] = npc.GetId();
    }
}
void Scene::Update(float dt, bool updatePlayer) {
    dt = std::clamp(dt, 0.0f, 0.1f);
    time += dt;
    const double hours = clock.Advance(dt); // elapsed game hours this frame
    sky.Update(dt); // cloud animation stays in real seconds
    skyColors = SkyColorsAt(clock.HourOfDay());
    if (!clock.paused) { // a paused clock leaves the editor's manual sun controls in charge
        // Sun rises in the east (+x) at 06:00, is overhead at 12:00 and sets in the west at 18:00.
        const float angle = (clock.HourOfDay() - 6.0f) / 12.0f * 3.14159265f;
        sunDirection = glm::normalize(glm::vec3(std::cos(angle), std::sin(angle), -0.35f));
        const float t = std::clamp((std::sin(angle) + 0.1f) / 0.35f, 0.0f, 1.0f);
        const float day = t * t * (3.0f - 2.0f * t); // smooth dusk/dawn blend
        sunColor = daySunColor * day;
        // Night falls back to a cool moonlight ambient so the village stays readable.
        ambientColor = glm::mix(glm::vec3(0.2f, 0.24f, 0.38f), dayAmbientColor, day);
    }
    farm.Update(float(hours));
    messageTimer = std::max(0.0f, messageTimer - dt);
    if (messageTimer == 0) interactionMessage.clear();
    if (updatePlayer) {
        auto p = player.GetPosition();
        player.Update(dt, farm.GetHeightAt(p.x, p.z));
    }
    for (auto& npcPtr : npcs) {
        NPC& npc=*npcPtr;
        const size_t index=&npcPtr-npcs.data();
        if (npc.ReadyToPlan(dt)) PlanNPC(*this, index);
        const auto previousPosition=npc.GetPosition();
        npc.UpdateJobs(farm, dt, float(hours), float(clock.HourOfDay()));
        auto moved=npc.GetPosition();
        const glm::vec2 intended{moved.x-previousPosition.x,moved.z-previousPosition.z};
        if(intended!=glm::vec2(0) && !npc.IsHidden()) {
            // Slide along anything solid; an NPC that keeps pushing without getting anywhere gives up.
            const auto solved=Colliders().Resolve({moved.x,moved.z},npcRadius*npc.GetScale());
            moved.x=solved.x; moved.z=solved.y;
            npc.SetTransform(moved,npc.GetRotation(),npc.GetScale());
            const glm::vec2 actual{moved.x-previousPosition.x,moved.z-previousPosition.z};
            npc.stuckTime=glm::length(actual)<.2f*glm::length(intended) ? npc.stuckTime+dt : 0.0f;
            if(npc.stuckTime>2) { npc.stuckTime=0; npc.FailJob("stuck"); }
        }
        npc.Update(dt);
        npc.ResolveGround(farm);
        if (npc.tavernPayment > 0) PayKeeper(*this, npc);
    }
    // A seat stays reserved while its owner is on the way or sitting.
    for (auto& owner : seatOwners) {
        const NPC* holder = owner.empty() ? nullptr : FindNPC(owner);
        if (!holder || !holder->Holds(JobType::VisitTavern)) owner.clear();
    }
    SeparateWalkersPass(*this, updatePlayer);
}
float Scene::NightLights() const {
    const float h=clock.HourOfDay();
    const auto ramp=[](float a,float b,float x) { const float t=std::clamp((x-a)/(b-a),0.0f,1.0f); return t*t*(3-2*t); };
    return h>=12 ? ramp(18.0f,19.0f,h) : 1.0f-ramp(5.75f,6.5f,h);
}
void Scene::StopNPCs() {
    for (auto& npc : npcs) npc->ClearJobs();
    Log("NPC jobs cleared.");
}
void Scene::LoadNPCModel(ModelType type) {
    auto& npc=ActiveNPC();
    npc.LoadModel(type);
    Log(std::string(npc.GetModel() ? "Loaded model: " : "Model unavailable: ") + GetModelTypeName(type));
}
void Scene::PreviewAnimation(const std::string& clip) {
    auto& npc=ActiveNPC();
    npc.ClearJobs();
    npc.StartPreview(clip);
    Log("Animation preview: " + clip);
}
void Scene::ReloadAnimations() {
    auto& npc=ActiveNPC();
    if (auto* model = npc.GetModel()) {
        model->ReloadAnimations();
        if (!model->HasAnimation(npc.GetPreviewClip())) npc.StopPreview();
        npc.SetPreviewTime(0);
        Log("Animation files reloaded.");
    }
}
bool Scene::PlayerAtMarket() const {
    const auto p = player.GetPosition();
    for (const auto& spot : marketSpots)
        if (glm::length(glm::vec2(spot.x - p.x, spot.z - p.z)) < tradeReach) return true;
    return false;
}
// At a stall the player sells every crop first; with none left, buys up to 5 seeds.
static int SeedsToBuy(const Scene& scene) {
    const int price = std::max(1, scene.economy.seedPrice);
    return std::min(5, scene.purse.money / price);
}
std::string Scene::TradeHint() const {
    if (!PlayerAtMarket()) return "";
    if (!economy.MarketOpen(clock.HourOfDay())) return "The market is closed";
    if (purse.crops > 0)
        return "[E] Sell " + std::to_string(purse.crops) + " crops (+" + std::to_string(purse.crops * economy.cropPrice) + " coins)";
    const int seeds = SeedsToBuy(*this);
    if (seeds > 0) return "[E] Buy " + std::to_string(seeds) + " seeds (-" + std::to_string(seeds * economy.seedPrice) + " coins)";
    return "Nothing to sell, and no coins for seeds";
}
void Scene::Interact() {
    auto p = player.GetPosition();
    const auto say = [&](const std::string& message) {
        interactionMessage = message; messageTimer = 2.5f; Log(message);
    };
    if (PlayerAtMarket()) {
        if (!economy.MarketOpen(clock.HourOfDay())) { say("The market is closed"); return; }
        if (purse.crops > 0) {
            const int earned = purse.crops * economy.cropPrice;
            say("Sold " + std::to_string(purse.crops) + " crops for " + std::to_string(earned) + " coins");
            purse.money += earned; purse.crops = 0;
            return;
        }
        if (const int seeds = SeedsToBuy(*this); seeds > 0) {
            purse.money -= seeds * economy.seedPrice; purse.seeds += seeds;
            say("Bought " + std::to_string(seeds) + " seeds for " + std::to_string(seeds * economy.seedPrice) + " coins");
        }
        return;
    }
    const TileType before = farm.GetTileTypeAt(p.x, p.z);
    if (before == TileType::Plot && farm.IsOnFarmPlot(p.x, p.z) && purse.seeds <= 0) {
        say("No seeds. Buy some at the market stalls.");
        return;
    }
    const auto result = farm.Interact(p.x, p.z);
    if (result.success && before == TileType::Plot) --purse.seeds;
    if (result.success && before == TileType::Grown) ++purse.crops;
    if (!result.message.empty()) say(result.message);
}
void Scene::Log(const std::string& message) {
    std::cout << "[Scene] " << message << std::endl; // also in the editor Console
    if (messages.size() >= 200) messages.pop_front();
    messages.push_back(message);
}
