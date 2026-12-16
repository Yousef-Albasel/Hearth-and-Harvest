#include "Scene.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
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
std::string Scene::AddProp(const std::string& model, glm::vec3 position, float yaw, float scale, float lift) {
    if(props.size()>=8192 || !world::ValidPropModel(model) || !farm.IsInBounds(position.x,position.z) ||
        !(scale>0) || !propModels.Get(model)) return {};
    position.y=farm.GetHeightAt(position.x,position.z)+std::clamp(lift,0.0f,20.0f);
    const auto id=NewId(*this,"prop_");
    props.push_back({id,model,position,yaw,scale,PropFootprint(model,scale)});
    farm.SetOccupancy(props); collidersDirty=true; ++propsRevision;
    return id;
}
bool Scene::UpdateProp(const std::string& id, glm::vec3 position, float yaw, float scale) {
    if(!farm.IsInBounds(position.x,position.z) || !(scale>0) || !std::isfinite(yaw)) return false;
    for(auto& prop:props) if(prop.id==id) {
        const float lift=std::max(0.0f,prop.position.y-farm.GetHeightAt(prop.position.x,prop.position.z)); // on a counter stays on it
        prop.position={position.x,farm.GetHeightAt(position.x,position.z)+lift,position.z};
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
        const bool walkIn=entry!=propCatalog.end() && !entry->walkIn.door.empty(); // its walls collide instead (Doors)
        if(blocks=="footprint" && !walkIn) colliders.Add({at,prop.footprint,prop.yaw,0});
        else if(blocks=="trunk") colliders.Add({at,{},0,.35f});
        else if(blocks=="circle") { // barrels, crates, rocks: round enough
            const auto half=propModels.HalfExtents(prop.model,prop.scale);
            colliders.Add({at,{},0,std::max(half.x,half.y)*.8f});
        }
    }
    doors.Sync(props,propCatalog,propModels,propsRevision);
    doors.AddColliders(colliders);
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
    // Benches, rocks, barrels, bushes: the tiles they stand on are baked unwalkable too, so paths never
    // aim through them (a seat on a bench is still reached: FindPath stops beside it, then steps on).
    if(entry->blocks=="circle") return glm::max(propModels.HalfExtents(model,scale)*.8f,glm::vec2(.05f));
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
// Farmers take the farmsteads in order; the tavern keeper and the merchant have no farm and
// start at the tavern door.
static void PlaceVillagers(Scene& scene, const VillageLayout& village) {
    const auto& farmsteads=village.farmsteads;
    auto& terrain=scene.farm.GetTerrain();
    size_t farmer=0;
    scene.farm.cropAreas.clear();
    for(size_t n=0; n<scene.npcs.size(); ++n) {
        auto& npc=scene.npcs[n];
        ModelType type=ModelType::Peasant1;
        if(!FindModelById(npc->GetTraits().model, type)) scene.Log("Unknown model for " + npc->GetId());
        npc->Init(type);
        if(!npc->GetTraits().IsFarmer()) {
            auto traits=npc->GetTraits(); traits.farm={}; npc->SetTraits(traits);
            glm::vec3 start=village.tavernDoor; // both lodge at the inn
            start.y=scene.farm.GetHeightAt(start.x,start.z)+npc->GetGroundOffset();
            npc->SetTransform(start, 0, 1);
            continue;
        }
        const size_t i=farmer++;
        if(i<farmsteads.size()) { // the village layout decides where each farm is
            auto traits=npc->GetTraits();
            traits.farm=farmsteads[i].plot; // the layout owns plots; personas don't carry one
            npc->SetTraits(traits);
            const auto& plot=farmsteads[i].plot;
            scene.farm.cropAreas.push_back({plot.x,plot.z,plot.width,plot.height,farmsteads[i].crop});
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
        for(const auto& npc:npcs) if(npc->GetTraits().IsFarmer()) names.push_back(npc->GetTraits().name);
        village=BuildVillage(villageFile,names,propModels);
        farm.Init(village.farm);
    } catch(const std::exception& e) {
        Log(std::string("Village layout unavailable, using an empty field: ") + e.what());
        village=VillageLayout{}; village.playerStart={0,0,6};
        farm.Init(32, 2);
    }
    PlaceVillagers(*this, village);
    playerPlots=village.playerPlots;
    std::string activityError;
    activities=LoadActivities("../assets/world/activities.json", activityError);
    if(!activityError.empty()) Log("Activities unavailable, using defaults: " + activityError);
    std::string economyError;
    economy=LoadEconomy("../assets/world/market.json", economyError);
    if(!economyError.empty()) Log("Market prices unavailable, using defaults: " + economyError);
    for(int i=0;i<CropTypeCount;++i) farm.cropInfo[i]=economy.crops[i];
    for(const auto& prop:village.props) {
        if(AddProp(prop.model,prop.position,prop.yaw,prop.scale,prop.position.y).empty()) Log("Skipped prop: " + prop.model);
    }
    for(const auto& label:village.labels) AddLabel(label.name,label.center);
    // Navigation check: every villager should reach every tile of its own plot.
    int occupied=0;
    auto& terrain=farm.GetTerrain();
    const int n=terrain.GetNumTiles();
    for(int z=0;z<n;++z) for(int x=0;x<n;++x) occupied+=terrain.GetTile(x,z)->occupied;
    Log("Navigation: " + std::to_string(occupied) + " tiles blocked by buildings, fences, trees and other props.");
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
    // Standing spots at the stalls, pushed clear of the stall colliders so walkers can reach them.
    const auto clear=[&](glm::vec3 w) { const auto p=Colliders().Resolve({w.x,w.z},npcRadius+.05f); return glm::vec3(p.x,w.y,p.y); };
    marketSpots=village.marketSpots;
    merchantSpots=village.merchantSpots;
    for(auto& spot:marketSpots) spot=clear(spot);
    for(auto& spot:merchantSpots) spot=clear(spot);
    marketTiles.clear(); marketLooks=village.marketLooks;
    for(const auto& spot:marketSpots) marketTiles.push_back(walkable(spot));
    tavernSeats=village.tavernSeats;
    tavern=village.tavern; tavernDoor=village.tavernDoor;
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
        if(npcs[i]->GetTraits().IsMerchant()) {
            // Sleeps at home (or the inn); by day keeps one stall at a time, facing his customers.
            if(village.hasMerchantHome) { r.home=walkable(village.merchantDoor); r.homeLook=village.merchantHouse; }
            else { r.home=walkable(village.tavernDoor); r.homeLook=village.tavernDoor*2.0f-village.tavern; }
            for(size_t s=0;s<merchantSpots.size();++s) {
                r.serveTiles.push_back(walkable(merchantSpots[s]));
                r.serveSpots.push_back(merchantSpots[s]); r.serveLooks.push_back(village.merchantLooks[s]);
            }
            continue;
        }
        const size_t k=farmer++;
        if(k<village.farmsteads.size()) { r.home=walkable(village.farmsteads[k].door); r.homeLook=village.farmsteads[k].house; }
        r.store=walkable(village.storeSpot); r.storeLook=village.store;
        if(!village.chatSpots.empty()) {
            // A tight circle, so neighbours who meet there are close enough to talk; each faces its middle.
            r.chatSpot=village.chatSpots[k%village.chatSpots.size()];
            r.chat=walkable(r.chatSpot);
            r.chatLook=glm::vec3(0);
            for(const auto& c:village.chatSpots) r.chatLook+=c/float(village.chatSpots.size());
        }
        if(!village.marketSpots.empty()) {
            r.market=walkable(village.marketSpots[k%village.marketSpots.size()]);
            r.marketLook=village.marketLooks[k%village.marketSpots.size()];
        }
    }
    // Navigation check: every villager should reach each place of its routine.
    for(size_t i=0;i<npcs.size();++i) {
        const auto reach=farm.ReachableFrom(npcs[i]->GetPosition());
        const auto& r=routines[i];
        std::vector<std::pair<std::string,glm::ivec2>> places{{"home",r.home},{"barn",r.store},{"plaza",r.chat}};
        if(npcs[i]->GetTraits().IsFarmer()) {
            for(size_t s=0;s<marketTiles.size();++s) places.push_back({"stall "+std::to_string(s+1),marketTiles[s]});
            for(size_t s=0;s<tavernSeats.size();++s) {
                int tx,tz;
                if(terrain.WorldToTile(tavernSeats[s].spot.x,tavernSeats[s].spot.z,tx,tz)) places.push_back({"seat "+std::to_string(s+1),walkable(tavernSeats[s].spot)});
            }
        }
        for(size_t s=0;s<r.serveTiles.size();++s) places.push_back({"post "+std::to_string(s+1),r.serveTiles[s]});
        std::string missing;
        for(const auto& [name,tile]:places)
            if(npcs[i]->GetTraits().IsFarmer() || name!="barn" && name!="plaza") // keeper and merchant have no barn or plaza spot
                if(tile.x<0 || !reach[size_t(tile.y)*n+tile.x]) missing+=(missing.empty()?"":", ")+name;
        if(!missing.empty()) Log(npcs[i]->GetTraits().name+" can't reach: "+missing);
    }
    RebuildPropSpots();
    events.Reset();
    Log("Activity spots: " + std::to_string(spots.size()) + ".");
    const auto start=village.playerStart;
    player.Restore({start.x, farm.GetHeightAt(start.x, start.z), start.z}, {village.playerYaw, 0});
    player.Update(0, farm.GetHeightAt(start.x, start.z));
    dialogue.Init(*this); // village.db and the language model (starts in the background)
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
            // A seated villager stays on its seat; whoever bumps into it does the moving.
            if(!walkers[i]->IsSeated()) walkers[i]->SetTransform({a.x,pa.y,a.y},walkers[i]->GetRotation(),walkers[i]->GetScale());
            if(!walkers[j]->IsSeated()) walkers[j]->SetTransform({b.x,pb.y,b.y},walkers[j]->GetRotation(),walkers[j]->GetScale());
        }
        if(includePlayer) {
            auto p=flat(scene.player.GetPosition()), n=flat(walkers[i]->GetPosition());
            auto pn=walkers[i]->GetPosition();
            SeparateWalkers(p,Scene::playerRadius,n,Scene::npcRadius,.8f);
            if(walkers[i]->IsSeated()) n=flat(walkers[i]->GetPosition()); // the player is pushed instead
            const auto pp=scene.player.GetPosition();
            const auto solved=scene.Colliders().Resolve(p,Scene::playerRadius);
            scene.player.SetPosition({solved.x,pp.y,solved.y});
            // Seated villagers stay on their bench (benches are solid to walkers).
            const auto npcSolved=walkers[i]->IsSeated() || walkers[i]->ApproachingSeat() ? n : scene.Colliders().Resolve(n,Scene::npcRadius);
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
    day.storedCrops = npc.GetStoredCrops();
    day.day = scene.clock.Day();
    day.id = unsigned(index);
    if (npc.GetTraits().IsKeeper()) {
        auto jobs = PlanKeeperDay(scene.routines[index], day, scene.economy);
        scene.DressJobs(npc, jobs);
        for (const auto& job : jobs) npc.QueueJob(job);
        return;
    }
    if (npc.GetTraits().IsMerchant()) {
        auto jobs = PlanMerchantDay(scene.routines[index], day, scene.economy);
        scene.DressJobs(npc, jobs);
        for (const auto& job : jobs) npc.QueueJob(job);
        return;
    }
    if (npc.GetTraits().IsFarmer()) {
        // Needs-based plan (UtilityPlanner.h): the best-scoring option becomes the queue.
        int seat = -1;
        auto options = ScoreOptions(scene.PlanContextFor(index, seat));
        if (options.empty()) return;
        std::string note;
        for (size_t i = 0; i < options.size() && i < 4; ++i) {
            char line[96];
            std::snprintf(line, sizeof line, "%s%s %.2f", i ? ", " : "", options[i].id.c_str(), options[i].score);
            note += line;
        }
        npc.SetPlanNote(note);
        auto jobs = options.front().jobs;
        scene.DressJobs(npc, jobs);
        for (const auto& job : jobs) {
            npc.QueueJob(job);
            if (job.type == JobType::VisitTavern && seat >= 0) scene.seatOwners[seat] = npc.GetId();
            if (job.spotIndex >= 0 && job.spotIndex < int(scene.spots.size())) scene.spots[job.spotIndex].owner = npc.GetId();
        }
        return;
    }
    VillagePlaces places = scene.routines[index];
    // Trade at the stall the merchant keeps right now.
    if (scene.Merchant() && !scene.marketTiles.empty()) {
        const size_t stall = MerchantStall(std::max(day.hour, scene.economy.marketOpen), scene.marketTiles.size());
        places.market = scene.marketTiles[stall];
        places.marketLook = scene.marketLooks[stall];
    }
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
    dialogue.Update(*this);
    CarryOutActions();
    UpdateQuests();
    if (dialogue.IsOpen()) {
        // The conversation ends when the player walks off or the villager goes indoors.
        const NPC* partner = FindNPC(dialogue.TalkingTo());
        if (!partner || partner->IsHidden() ||
            glm::length(glm::vec2(partner->GetPosition().x - player.GetPosition().x, partner->GetPosition().z - player.GetPosition().z)) > talkReach + 2.5f)
            dialogue.Close(*this);
    }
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
    doors.Sync(props,propCatalog,propModels,propsRevision);
    if (doors.Update(dt)) collidersDirty = true; // a swinging door moves its collider
    if (doors.layoutRevision != bedsAssigned) AssignBeds();
    // No grass or flowers on house floors. Sent again when the farm's foliage is replaced (loading a
    // world swaps in a new farm, which starts with no clearings).
    if (doors.TakeInteriorsChanged() || farm.GetGrassManager() != clearedGrass) {
        clearedGrass = farm.GetGrassManager();
        std::vector<glm::vec4> areas;
        std::vector<float> yaws;
        for (const auto& area : doors.Interiors()) { areas.push_back({area.center, area.half}); yaws.push_back(area.yaw); }
        farm.SetGrassClearings(areas, yaws);
    }
    messageTimer = std::max(0.0f, messageTimer - dt);
    if (tradeOpen && !(PlayerNearMerchant() && MerchantAtStall())) tradeOpen = false; // walked off, or closing time
    if (messageTimer == 0) interactionMessage.clear();
    if (updatePlayer) {
        auto p = player.GetPosition();
        player.Update(dt, farm.GetHeightAt(p.x, p.z));
    }
    for (auto& npcPtr : npcs) {
        NPC& npc=*npcPtr;
        const size_t index=&npcPtr-npcs.data();
        npc.PassTime(float(hours), clock.totalHours);
        if (!npc.GetTraits().IsFarmer()) npc.GetNeeds() = {}; // keeper and merchant run a fixed routine, no planner
        if (npc.GetModel())
            npc.SetMovementClips({ClipFor(npc,"run"),ClipFor(npc,"walk_carry"),ClipFor(npc,"walk_tired"),ClipFor(npc,"sit_down"),ClipFor(npc,"stand_up")});
        // Stops and faces whoever it is talking to: the player, or a neighbour (ai/Chatter.cpp).
        const std::string chatPartner = dialogue.ChatPartner(npc.GetId());
        const NPC* neighbour = chatPartner.empty() ? nullptr : FindNPC(chatPartner);
        const bool listening = (dialogue.IsOpen() && dialogue.TalkingTo() == npc.GetId()) || neighbour;
        // Gesture while its speech bubble shows (a chat with a neighbour, or a reply to the player).
        if (listening && dialogue.Bubbles().count(npc.GetId()) && dialogue.Bubbles().at(npc.GetId()).until > ai::Dialogue::Now() && !npc.IsEmoting())
            npc.Emote(ClipFor(npc,"talk",true), 3);
        if (dialogue.IsOpen() && dialogue.TalkingTo() == npc.GetId() && dialogue.Replying() && !npc.IsEmoting())
            npc.Emote(ClipFor(npc,"talk",true), 3);
        if (!listening && npc.ReadyToPlan(dt)) PlanNPC(*this, index);
        const auto previousPosition=npc.GetPosition();
        if (listening) npc.Listen(neighbour ? neighbour->GetPosition() : player.GetPosition(), dt);
        else npc.UpdateJobs(farm, dt, float(hours), float(clock.HourOfDay()));
        auto moved=npc.GetPosition();
        const glm::vec2 intended{moved.x-previousPosition.x,moved.z-previousPosition.z};
        if(intended!=glm::vec2(0) && !npc.IsHidden()) {
            // Slide along anything solid; an NPC that keeps pushing without getting anywhere gives up.
            // The last steps onto a bench seat go through the bench's own collider.
            const auto solved=npc.ApproachingSeat() ? glm::vec2(moved.x,moved.z) : Colliders().Resolve({moved.x,moved.z},npcRadius*npc.GetScale());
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
    // Activity spots are held by whoever is at one or heading there.
    for (auto& spot : spots) spot.owner.clear();
    for (const auto& npc : npcs) {
        const int held = npc->HeldSpot();
        if (held >= 0 && held < int(spots.size())) spots[held].owner = npc->GetId();
    }
    events.Update(*this, dt, hours);
    // A seat stays reserved while its owner is on the way or sitting.
    for (auto& owner : seatOwners) {
        const NPC* holder = owner.empty() ? nullptr : FindNPC(owner);
        if (!holder || !holder->Holds(JobType::VisitTavern)) owner.clear();
    }
    SeparateWalkersPass(*this, updatePlayer);
}
float Scene::NightLights() const {
    const float h=clock.HourOfDay();
    // Smootherstep: starts and ends with no visible jump, so the lights warm up and die down gently.
    const auto ramp=[](float a,float b,float x) { const float t=std::clamp((x-a)/(b-a),0.0f,1.0f); return t*t*t*(t*(t*6-15)+10); };
    return h>=12 ? ramp(17.75f,19.25f,h) : 1.0f-ramp(5.5f,6.75f,h);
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
const NPC* Scene::Merchant() const {
    for (const auto& npc : npcs) if (npc->GetTraits().IsMerchant()) return npc.get();
    return nullptr;
}
bool Scene::MerchantAtStall() const {
    const NPC* merchant = Merchant();
    if (!merchant || merchant->IsHidden() || !economy.MarketOpen(clock.HourOfDay())) return false;
    const auto m = merchant->GetPosition();
    for (const auto& spot : merchantSpots)
        if (glm::length(glm::vec2(spot.x - m.x, spot.z - m.z)) < 1.5f) return true;
    return false;
}
static float FlatDistance(glm::vec3 a, glm::vec3 b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }
bool Scene::PlayerNearMerchant() const {
    const NPC* merchant = Merchant();
    return merchant && !merchant->IsHidden() && FlatDistance(merchant->GetPosition(), player.GetPosition()) < tradeReach;
}
bool Scene::PlayerAtMarket() const {
    const auto p = player.GetPosition();
    if (PlayerNearMerchant()) return true;
    for (const auto* spots : {&marketSpots, &merchantSpots})
        for (const auto& spot : *spots) if (FlatDistance(spot, p) < tradeReach) return true;
    return false;
}
static std::string Hour(float hour) {
    char text[8]; std::snprintf(text, sizeof(text), "%02d:00", int(hour)); return text;
}
std::string Scene::TradeHint() const {
    if (tradeOpen || !PlayerAtMarket()) return "";
    const NPC* merchant = Merchant();
    if (!economy.MarketOpen(clock.HourOfDay()) || !merchant)
        return "Market closed (opens " + Hour(economy.marketOpen) + ")";
    const std::string& name = merchant->GetTraits().name;
    if (PlayerNearMerchant() && MerchantAtStall() && events.MerchantRefuses(*this)) return name + " won't trade with you   [T] Talk";
    if (PlayerNearMerchant() && MerchantAtStall()) return "[E] Trade with " + name + "   [T] Talk";
    if (FlatDistance(merchant->GetPosition(), player.GetPosition()) < 8) return "Walk up to " + name + " to trade";
    return name + " is at the other stall";
}
int Scene::CropPrice(int type) const {
    return std::max(1, int(std::round(economy.crops[std::clamp(type, 0, CropTypeCount - 1)].sellPrice * events.CropPriceFactor(*this))));
}
int Scene::SeedPrice(int type) const {
    return std::max(1, int(std::round(economy.crops[std::clamp(type, 0, CropTypeCount - 1)].seedPrice * events.SeedPriceFactor(*this))));
}
std::vector<int> Scene::SeedsOnSale() const {
    // Three of the crop types each day, a different mix from one day to the next.
    const int day = clock.Day();
    const int a = (day * 3) % CropTypeCount;
    int b = (a + 1 + day % 3) % CropTypeCount;
    if (b == a) b = (a + 1) % CropTypeCount;
    int c = (b + 2 + day % 2) % CropTypeCount;
    while (c == a || c == b) c = (c + 1) % CropTypeCount;
    return {a, b, c};
}
std::string Scene::SeedLine() const {
    return CropLabel(purse.selected) + " seeds: " + std::to_string(purse.seeds[purse.selected]);
}
std::string Scene::CropLine() const {
    std::string line;
    for (int i = 0; i < CropTypeCount; ++i) {
        if (purse.crops[i] <= 0) continue;
        line += (line.empty() ? "" : ", ") + std::to_string(purse.crops[i]) + " " + (purse.crops[i] == 1 ? CropName(i) : CropPlural(i));
    }
    return line;
}
void Scene::NextSeed(int direction) {
    const int step = direction < 0 ? CropTypeCount - 1 : 1;
    // The next type the player has seeds of (every type in turn when they have none).
    for (int i = 1; i <= CropTypeCount; ++i) {
        const int type = (purse.selected + step * i) % CropTypeCount;
        if (purse.seeds[type] > 0 || purse.seeds.Total() == 0) { purse.selected = type; break; }
    }
    interactionMessage = SeedLine(); messageTimer = 1.5f;
}
std::vector<Scene::Deal> Scene::TradeDeals() const {
    int value = 0;
    for (int i = 0; i < CropTypeCount; ++i) value += purse.crops[i] * CropPrice(i);
    const std::string line = CropLine();
    std::vector<Deal> deals{{"Sell all crops" + (line.empty() ? std::string() : " (" + line + ")"), value, purse.crops.Total() > 0, -1, -1, 0}};
    // Or one kind at a time (keep the pumpkins for a request, sell the wheat).
    int kinds = 0;
    for (int i = 0; i < CropTypeCount; ++i) kinds += purse.crops[i] > 0;
    if (kinds > 1)
        for (int i = 0; i < CropTypeCount; ++i) {
            const int n = purse.crops[i];
            if (n > 0) deals.push_back({"Sell " + std::to_string(n) + " " + (n == 1 ? CropName(i) : CropPlural(i)), n * CropPrice(i), true, i, n, 0});
        }
    for (int type : SeedsOnSale()) {
        const int seed = SeedPrice(type);
        deals.push_back({"Buy 1 " + std::string(CropName(type)) + " seed", -seed, purse.money >= seed, type, 0, 1});
        deals.push_back({"Buy 5 " + std::string(CropName(type)) + " seeds", -5 * seed, purse.money >= 5 * seed, type, 0, 5});
    }
    return deals;
}
void Scene::Trade(int deal) {
    const auto deals = TradeDeals();
    if (!tradeOpen || deal < 0 || deal >= int(deals.size()) || !deals[deal].possible) return;
    const Deal& d = deals[deal];
    purse.money += d.coins;
    if (d.sell < 0) {
        interactionMessage = "Sold " + CropLine() + " for " + std::to_string(d.coins) + " coins";
        purse.crops = {};
    } else if (d.sell > 0) {
        purse.crops[d.kind] -= std::min(d.sell, purse.crops[d.kind]);
        interactionMessage = "Sold " + std::to_string(d.sell) + " " + (d.sell == 1 ? CropName(d.kind) : CropPlural(d.kind)) + " for " + std::to_string(d.coins) + " coins";
    } else {
        purse.seeds[d.kind] += d.buy;
        if (purse.seeds[purse.selected] == 0 || purse.seeds.Total() == d.buy) purse.selected = d.kind; // hold what was just bought
        interactionMessage = "Bought " + std::to_string(d.buy) + " " + CropName(d.kind) + (d.buy == 1 ? " seed" : " seeds") + " for " + std::to_string(-d.coins) + " coins";
    }
    messageTimer = 2.5f; Log(interactionMessage);
}
void Scene::Interact() {
    auto p = player.GetPosition();
    const auto say = [&](const std::string& message) {
        interactionMessage = message; messageTimer = 2.5f; Log(message);
    };
    // The merchant comes first, so E at the market never tills or plants by accident.
    if (PlayerNearMerchant() && MerchantAtStall()) {
        if (events.MerchantRefuses(*this)) { say(Merchant()->GetTraits().name + " turns away. He won't trade with you."); return; }
        tradeOpen = !tradeOpen; return;
    }
    if (sleeping) return;
    if (NPC* npc = TalkTarget(false)) { dialogue.Open(*this, *npc); return; }
    if (PlayerBed()) { Sleep(); return; }
    if (doors.Toggle(player.GetPosition(), player.GetLookAngles().x)) return;
    if (PlayerAtMarket()) { say(TradeHint()); return; }
    // Farming acts on the tile the player looks at.
    int tx = -1, tz = -1;
    if (!FarmTarget(tx, tz)) return;
    {
        const glm::vec3 c = TileCenter(farm, tx, tz);
        p.x = c.x; p.z = c.z;
    }
    const TileType before = farm.GetTileTypeAt(p.x, p.z);
    if (before == TileType::Plot && farm.IsOnFarmPlot(p.x, p.z) && purse.seeds[purse.selected] <= 0) {
        say(purse.seeds.Total() > 0 ? "No " + std::string(CropName(purse.selected)) + " seeds. [Q] picks another kind."
                                    : "No seeds. Buy some at the market stalls.");
        return;
    }
    const int harvested = tx >= 0 ? farm.CropTypeAt(tx, tz) : CropCorn; // before the harvest clears the tile
    const auto result = farm.Interact(p.x, p.z, purse.selected);
    if (result.success && before == TileType::Plot) --purse.seeds[purse.selected];
    if (result.success && before == TileType::Grown) {
        ++purse.crops[harvested];
        say(std::string("Harvested ") + (CropCountable(harvested) ? "a " : "some ") + CropName(harvested) + "!");
        if (tx >= 0) events.PlayerHarvested(*this, tx, tz);
        return;
    }
    if (!result.message.empty()) say(result.message);
}
bool Scene::FarmTarget(int& x, int& z) const {
    const auto& terrain = farm.GetTerrain();
    const glm::vec3 feet = player.GetPosition(), eye = player.GetEyePosition();
    const float yaw = glm::radians(player.GetLookAngles().x), pitch = glm::radians(player.GetLookAngles().y);
    const glm::vec3 dir{std::cos(yaw) * std::cos(pitch), std::sin(pitch), std::sin(yaw) * std::cos(pitch)};
    bool found = false;
    glm::vec3 hit{0};
    // March the view ray until it dips under the ground, no further than farmReach from the feet.
    for (float t = .2f; t < 8.0f; t += .05f) {
        const glm::vec3 q = eye + dir * t;
        if (glm::length(glm::vec2(q.x - feet.x, q.z - feet.z)) > farmReach) break;
        if (q.y <= farm.GetHeightAt(q.x, q.z)) { hit = q; found = true; break; }
    }
    if (!found) { // looking up or far off: the tile just ahead
        const glm::vec2 ahead = glm::vec2(feet.x, feet.z) + glm::vec2(std::cos(yaw), std::sin(yaw)) * 1.2f;
        hit = {ahead.x, 0, ahead.y};
    }
    if (!terrain.WorldToTile(hit.x, hit.z, x, z)) return false;
    const Tile* tile = terrain.GetTile(x, z);
    return tile && tile->IsFarm();
}
std::string Scene::FarmOwner(int x, int z) const {
    const auto inside = [&](const PlotBounds& p) { return x >= p.x && z >= p.z && x < p.x + p.width && z < p.z + p.height; };
    for (const auto& p : playerPlots) if (inside(p)) return "Your field";
    for (const auto& npc : npcs) {
        const auto& t = npc->GetTraits();
        if (t.IsFarmer() && t.farm.Contains(x, z)) return t.name + "\u2019s farm";
    }
    return "Field";
}
std::string Scene::FarmHint() const {
    if (sleeping) return "";
    int x, z;
    if (!FarmTarget(x, z)) return "";
    const glm::vec3 c = TileCenter(farm, x, z);
    return farm.GetInteractionHint(c.x, c.z);
}
const Doors::Bed* Scene::PlayerBed() const {
    const auto p = player.GetPosition();
    const Doors::Bed* bed = doors.BedNear(p, 2.4f);
    if (!bed || bed->model.find("/player/") == std::string::npos) return nullptr; // only your own bed
    return bed;
}
void Scene::Sleep() {
    const Doors::Bed* bed = PlayerBed();
    if (!bed || sleeping) return;
    sleeping = true;
    tradeOpen = false;
    sleepReturn = player.GetPosition();
    sleepLook = player.GetLookAngles();
    sleptAt = clock.totalHours;
    awakeMinutesPerDay = clock.minutesPerDay;
    clock.minutesPerDay = sleepMinutesPerDay;
    // Lie on the bed: the eye near the pillow, looking along the bed toward its foot and up a little.
    const glm::vec2 foot = -bed->head;
    player.Restore({bed->spot.x + bed->head.x * .6f, farm.GetHeightAt(bed->spot.x, bed->spot.z), bed->spot.z + bed->head.y * .6f},
                   {glm::degrees(std::atan2(foot.y, foot.x)), 20.0f});
    interactionMessage.clear();
    Log("The player went to sleep at " + clock.Label());
}
void Scene::WakeUp() {
    if (!sleeping) return;
    sleeping = false;
    clock.minutesPerDay = awakeMinutesPerDay;
    player.Restore(sleepReturn, sleepLook);
    const int hours = int(std::round(clock.totalHours - sleptAt));
    interactionMessage = "You slept " + std::to_string(hours) + (hours == 1 ? " hour. " : " hours. ") + clock.Label();
    messageTimer = 3.5f;
    Log(interactionMessage);
}
void Scene::AssignBeds() {
    bedsAssigned = doors.layoutRevision;
    const auto& beds = doors.Beds();
    std::vector<bool> taken(beds.size(), false);
    for (size_t i = 0; i < npcs.size(); ++i) {
        auto& npc = *npcs[i];
        npc.ClearBed();
        if (!npc.GetTraits().IsFarmer() || i >= routines.size() || routines[i].home.x < 0) continue;
        const glm::vec3 home = TileCenter(farm, routines[i].home.x, routines[i].home.y);
        int best = -1;
        float bestDistance = 14; // the house stands a few tiles from the yard spot
        for (size_t b = 0; b < beds.size(); ++b) {
            if (taken[b] || beds[b].model.find("/player/") != std::string::npos) continue;
            const float d = glm::length(glm::vec2(beds[b].spot.x - home.x, beds[b].spot.z - home.z));
            if (d < bestDistance) { bestDistance = d; best = int(b); }
        }
        if (best < 0) continue;
        taken[best] = true;
        npc.SetBed(beds[best].spot, beds[best].head);
    }
}
NPC* Scene::TalkTarget(bool includeMerchant) {
    const auto p = player.GetPosition();
    const float yaw = glm::radians(player.GetLookAngles().x);
    const glm::vec2 forward(std::cos(yaw), std::sin(yaw));
    NPC* best = nullptr;
    float bestScore = 1e9f;
    for (auto& npc : npcs) {
        if (npc->IsHidden() || (!includeMerchant && npc->GetTraits().IsMerchant())) continue;
        const glm::vec2 d(npc->GetPosition().x - p.x, npc->GetPosition().z - p.z);
        const float distance = glm::length(d);
        if (distance > talkReach) continue;
        const float facing = distance > .01f ? glm::dot(d / distance, forward) : 1.0f;
        if (facing < .2f && distance > 1.0f) continue; // behind the player
        const float score = distance - facing;           // close and in front wins
        if (score < bestScore) { bestScore = score; best = npc.get(); }
    }
    return best;
}
void Scene::Talk() {
    if (dialogue.IsOpen()) return;
    if (NPC* npc = TalkTarget(true)) { tradeOpen = false; dialogue.Open(*this, *npc); }
}
std::string Scene::TalkHint() {
    if (dialogue.IsOpen() || tradeOpen) return "";
    if (NPC* npc = TalkTarget(false)) return "[E] Talk to " + npc->GetTraits().name;
    return "";
}
void Scene::Log(const std::string& message) {
    std::cout << "[Scene] " << message << std::endl; // also in the editor Console
    if (messages.size() >= 200) messages.pop_front();
    messages.push_back(message);
}
