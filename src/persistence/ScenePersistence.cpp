#include "ScenePersistence.h"
#include "WorldSerializer.h"
#include "scene/Scene.h"
#include <algorithm>
#include <stdexcept>

namespace world {
WorldSnapshot ScenePersistence::Capture(const Scene& scene) {
    WorldSnapshot s;
    s.id=scene.worldId; s.farm=scene.farm.CaptureState(); s.labels=scene.labels; s.props=scene.props; s.spots=scene.spots;
    s.npcs.clear();
    for(const auto& npc:scene.npcs) {
        NPCData d;
        d.id=npc->GetId(); d.model=GetModelId(npc->GetModelType()); d.traits=npc->GetTraits();
        d.position=npc->GetPosition(); d.yaw=npc->GetRotation(); d.scale=npc->GetScale();
        d.moveSpeed=npc->GetMoveSpeed(); d.target=d.position; d.storedCrops=npc->GetStoredCrops();
        s.npcs.push_back(std::move(d));
    }
    s.player.id=scene.playerId; s.player.position=scene.player.GetPosition(); s.player.lookDegrees=scene.player.GetLookAngles();
    s.player.money=scene.purse.money; s.player.seeds=scene.purse.seeds.Total(); s.player.crops=scene.purse.crops.Total();
    s.environment={scene.time,scene.clock.totalHours,scene.clock.minutesPerDay,scene.sunDirection,scene.sunColor,scene.ambientColor};
    return s;
}
Result ScenePersistence::Restore(Scene& scene, const WorldSnapshot& s) {
    try {
        const auto error=WorldSerializer::Validate(s);
        if(!error.empty()) return {false,error};
        // All allocating/import work happens before the commit. The active scene
        // stays untouched on invalid data, missing assets or preparation failure.
        std::string worldId=s.id, playerId=s.player.id;
        auto labels=s.labels;
        auto props=s.props;
        // A missing prop model is drawn as nothing (and logged by the model loader); it is kept so a later fix restores it.
        for(const auto& prop:props) scene.propModels.Get(prop.model);
        std::vector<std::unique_ptr<NPC>> npcs;
        for(const auto& d:s.npcs) {
            ModelType type;
            if(!FindModelById(d.model,type)) return {false,"Unknown character model: " + d.model};
            auto traits=d.traits ? *d.traits : LoadNPCPersona(std::filesystem::path("../assets/personas") / (d.id + ".json"));
            if(traits.farm.Empty()) { // saves from before farm plots: take the plot from the persona file
                try { traits.farm=LoadNPCPersona(std::filesystem::path("../assets/personas") / (d.id + ".json")).farm; }
                catch(const std::exception&) {}
            }
            auto model=std::make_unique<CharacterModel>();
            if(!model->LoadModel(type)) return {false,"Could not load character asset: " + d.model};
            auto npc=std::make_unique<NPC>();
            npc->SetId(d.id);
            npc->Init(type,std::move(model));
            npc->SetTraits(std::move(traits));
            npc->SetTransform(d.position,d.yaw,d.scale);
            npc->SetMoveSpeed(d.moveSpeed);
            npc->SetStoredCrops(d.storedCrops);
            npcs.push_back(std::move(npc));
        }
        Farm preparedFarm;
        preparedFarm.Init(s.farm);

        // Jobs are not saved: every NPC starts idle and plans again.
        for(int i=0;i<CropTypeCount;++i) preparedFarm.cropInfo[i]=scene.economy.crops[i];
        // Daily-routine places are kept per NPC index: carry each villager's over to its new index.
        std::vector<VillagePlaces> routines(npcs.size());
        for(size_t i=0;i<npcs.size();++i)
            for(size_t j=0;j<scene.npcs.size() && j<scene.routines.size();++j)
                if(scene.npcs[j]->GetId()==npcs[i]->GetId()) { routines[i]=scene.routines[j]; break; }
        scene.farm.Swap(preparedFarm);
        scene.npcs.swap(npcs);
        scene.routines.swap(routines);
        scene.selectedNPC=0;
        scene.worldId.swap(worldId); scene.playerId.swap(playerId);
        scene.labels.swap(labels);
        scene.props.swap(props);
        // Footprints follow the current catalog rules (older saves didn't block benches, rocks or bushes).
        for(auto& prop:scene.props)
            if(std::any_of(scene.propCatalog.begin(),scene.propCatalog.end(),[&](const auto& e) { return e.model==prop.model; }))
                prop.footprint=scene.PropFootprint(prop.model,prop.scale);
        scene.farm.SetOccupancy(scene.props); scene.collidersDirty=true; ++scene.propsRevision;
        scene.spots=s.spots;        // the editor's spots; nobody holds one since jobs aren't saved
        scene.RebuildPropSpots();   // plus the ones next to props
        scene.events.Reset();
        scene.player.Restore(s.player.position,s.player.lookDegrees);
        scene.purse={}; scene.purse.money=s.player.money; // world files keep totals: count them as corn
        scene.purse.seeds={}; scene.purse.seeds[CropCorn]=s.player.seeds; scene.purse.crops[CropCorn]=s.player.crops;
        for(auto& owner:scene.seatOwners) owner.clear(); // jobs aren't saved, so nobody holds a seat
        scene.time=s.environment.time; scene.sky.SetTime(scene.time);
        scene.clock.totalHours=s.environment.clockHours; scene.clock.minutesPerDay=s.environment.minutesPerDay;
        scene.sunDirection=s.environment.sunDirection; scene.sunColor=s.environment.sunColor; scene.ambientColor=s.environment.ambientColor;
        scene.messageTimer=0; scene.interactionMessage.clear();
        return {true,{}};
    } catch(const std::exception& e) { return {false,e.what()}; }
}
}
