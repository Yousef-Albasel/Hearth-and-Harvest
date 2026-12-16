#include "WorldSerializer.h"
#include "NPC/PersonaJson.h"
#include "Vendor/nlohmann/json.hpp"
#include <cmath>
#include <stdexcept>
#include <algorithm>
#include <unordered_set>

namespace world {
namespace {
using Json = nlohmann::json;
const char* TileNames[] = {"grass", "plot", "seeded", "watered", "growing", "grown", "withered", "blocked"};
bool Range(float n, float lo, float hi) { return std::isfinite(n) && n >= lo && n <= hi; }
bool Vector(glm::vec3 v, float lo, float hi) { return Range(v.x,lo,hi) && Range(v.y,lo,hi) && Range(v.z,lo,hi); }
bool Identifier(const std::string& id) {
    return !id.empty() && id.size() <= 64 && std::all_of(id.begin(), id.end(), [](unsigned char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
    });
}
Json Vec(glm::vec3 v) { return Json::array({v.x,v.y,v.z}); }
glm::vec3 Vec(const Json& j) {
    if (!j.is_array() || j.size()!=3) throw std::runtime_error("Expected a three-number vector");
    return {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()};
}
int Int(const Json& j) {
    if (!j.is_number_integer()) throw std::runtime_error("Expected an integer");
    const auto n=j.get<int64_t>();
    if(n < INT32_MIN || n > INT32_MAX) throw std::runtime_error("Integer out of range");
    return static_cast<int>(n);
}
uint32_t Seed(const Json& j) {
    if(!j.is_number_integer() || j.get<double>() < 0 || j.get<double>() > UINT32_MAX)
        throw std::runtime_error("Seed must be a 32-bit unsigned integer");
    return j.get<uint32_t>();
}
TileType Type(const Json& j) {
    const auto name=j.get<std::string>();
    for(int i=0;i<8;++i) if(name==TileNames[i]) return static_cast<TileType>(i);
    throw std::runtime_error("Unknown tile type: " + name);
}
}

std::string WorldSerializer::Validate(const WorldSnapshot& s) {
    if(s.version!=CurrentVersion) return "Unsupported world format version: " + std::to_string(s.version);
    if(s.npcs.empty() || s.npcs.size()>64) return "A world needs 1-64 NPCs";
    if(!Identifier(s.id) || !Identifier(s.player.id))
        return "World/entity IDs must be distinct entity identifiers (letters, digits, underscore or hyphen, 1-64 characters)";
    const auto& f=s.farm; const auto& vegetation=f.foliage;
    if(f.gridSize<4 || f.gridSize>128 || !Range(f.tileSize,.25f,16) || f.gridSize*f.tileSize>512)
        return "Terrain must have 4-128 tiles per side, tile size 0.25-16, and world width at most 512";
    if(f.tiles.size()!=size_t(f.gridSize)*f.gridSize) return "Tile count does not match grid dimensions";
    if(vegetation.generatorVersion!=1 || !Range(vegetation.grassDensity,0,2000) ||
        vegetation.grassDensity*f.gridSize*f.tileSize>1000000 || !Range(vegetation.flowerPatchArea,1,1000000) ||
        vegetation.maxFlowerPatches<0 || vegetation.maxFlowerPatches>80) return "Unsupported foliage generation settings";
    if(!Range(f.relief.flatRadius,0,10000) || !Range(f.relief.hillHeight,0,100) || f.relief.ponds.size()>64 || f.relief.flats.size()>16) return "Invalid terrain relief";
    for(const auto& fl:f.relief.flats)
        if(!Range(fl.z,0,1000) || !Range(fl.x,-10000,10000) || !Range(fl.y,-10000,10000)) return "Invalid flat ground";
    for(const auto& p:f.relief.ponds)
        if(!Range(p.radius,.5f,100) || !Range(p.center.x,-10000,10000) || !Range(p.center.y,-10000,10000)) return "Invalid pond";
    for(size_t i=0;i<f.tiles.size();++i) {
        const auto& tile=f.tiles[i]; const auto& c=tile.crop;
        if(int(tile.type)<0 || int(tile.type)>7 || !Vector(tile.color,0,1) || !Range(tile.grassDensity,0,1) ||
            !Range(tile.traversalCost,.1f,1000) ||
            !Range(c.growthTimer,0,1.e9f) || !Range(c.waterLevel,0,1) || !Range(c.waterDecayRate,0,100) ||
            !Range(c.growthTime,.001f,1.e9f) || !Range(c.witherTime,.001f,1.e9f) ||
            !Range(c.timeSinceWatered,0,1.e9f) || c.growthStage<0 || c.growthStage>3)
            return "Invalid tile/crop values at tile " + std::to_string(i);
    }
    if(s.labels.size()>4096) return "At most 4096 map labels are supported";
    std::unordered_set<std::string> ids{s.player.id};
    for(const auto& npc:s.npcs) {
        if(!Identifier(npc.id) || !ids.insert(npc.id).second)
            return "NPC IDs must be valid entity identifiers, unique among entities";
        if(npc.traits && !npc.traits->Valid()) return "Invalid NPC traits for " + npc.id;
        if(!Identifier(npc.model) || !Vector(npc.position,-100000,100000) || !Vector(npc.target,-100000,100000) ||
            !Range(npc.yaw,-100000,100000) || !Range(npc.scale,.1f,5) || !Range(npc.moveSpeed,.1f,15) || npc.storedCrops<0)
            return "Invalid NPC model identifier, transform or movement settings for " + npc.id;
    }
    if(s.player.money<0 || s.player.seeds<0 || s.player.crops<0) return "The player's coins, seeds and crops cannot be negative";
    for(const auto& label:s.labels) {
        if(!Identifier(label.id) || !ids.insert(label.id).second)
            return "Map label IDs must be valid and unique among entities and labels";
        if(!ValidLabelContent(label.name,label.center,f.gridSize*f.tileSize*.5f))
            return "Map labels need a name (1-128 bytes, no control characters) and a center on the ground inside the map";
    }
    if(s.props.size()>8192) return "At most 8192 props are supported";
    for(const auto& prop:s.props) {
        if(!Identifier(prop.id) || !ids.insert(prop.id).second)
            return "Prop IDs must be valid and unique among entities, labels and props";
        const float half=f.gridSize*f.tileSize*.5f;
        if(!ValidPropModel(prop.model) || !Vector(prop.position,-half,half) || std::abs(prop.position.x)>half ||
            std::abs(prop.position.z)>half || !Range(prop.yaw,-100000,100000) || !Range(prop.scale,.0001f,10000) ||
            !Range(prop.footprint.x,0,256) || !Range(prop.footprint.y,0,256))
            return "Invalid prop model path or transform for " + prop.id;
    }
    if(!Vector(s.player.position,-100000,100000) || !Range(s.player.lookDegrees.x,-360,360) ||
        !Range(s.player.lookDegrees.y,-80,80)) return "Invalid player position or look angles";
    const auto& e=s.environment;
    if(!std::isfinite(e.clockHours) || e.clockHours<0 || e.clockHours>1.e9 || !Range(e.minutesPerDay,1,120)) return "Invalid game clock values";
    if(!Range(e.time,0,1.e9f) || !Vector(e.sunDirection,-1000,1000) ||
        !Vector(e.sunColor,0,16) || !Vector(e.ambientColor,0,16)) return "Invalid environment values";
    return {};
}

std::string WorldSerializer::Encode(const WorldSnapshot& s) {
    const auto error=Validate(s); if(!error.empty()) throw std::invalid_argument(error);
    const auto& f=s.farm; const auto& v=f.foliage;
    Json tiles=Json::array();
    for(const auto& tile:f.tiles) {
        const auto& c=tile.crop;
        tiles.push_back({{"type",TileNames[int(tile.type)]},{"color",Vec(tile.color)},
            {"visible",tile.visible},{"grassDensity",tile.grassDensity},{"traversalCost",tile.traversalCost},
            {"crop",{{"growthTimer",c.growthTimer},{"waterLevel",c.waterLevel},{"waterDecayRate",c.waterDecayRate},
                {"growthTime",c.growthTime},{"witherTime",c.witherTime},{"timeSinceWatered",c.timeSinceWatered},{"growthStage",c.growthStage}}}});
    }
    Json npcs=Json::array();
    for(const auto& npc:s.npcs) {
        Json n={{"id",npc.id},{"model",npc.model},{"position",Vec(npc.position)},{"yaw",npc.yaw},
            {"scale",npc.scale},{"moveSpeed",npc.moveSpeed},{"target",Vec(npc.target)},{"storedCrops",npc.storedCrops}};
        if(npc.traits) n["traits"]=*npc.traits;
        npcs.push_back(std::move(n));
    }
    Json labels=Json::array();
    for(const auto& label:s.labels) labels.push_back({{"id",label.id},{"name",label.name},{"center",Vec(label.center)}});
    Json props=Json::array();
    for(const auto& prop:s.props) props.push_back({{"id",prop.id},{"model",prop.model},{"position",Vec(prop.position)},
        {"yaw",prop.yaw},{"scale",prop.scale},{"footprint",Json::array({prop.footprint.x,prop.footprint.y})}});
    Json spots=Json::array();
    for(const auto& spot:s.spots) if(!spot.fromProp)
        spots.push_back({{"id",spot.id},{"kind",spot.kind},{"position",Vec(spot.position)},{"yaw",spot.yaw}});
    Json j={{"format","hearth-world"},{"version",s.version},{"id",s.id},{"labels",std::move(labels)},{"props",std::move(props)},
        {"spots",std::move(spots)},
        {"farm",{{"gridSize",f.gridSize},{"tileSize",f.tileSize},
            {"foliage",{{"generatorVersion",v.generatorVersion},{"grassSeed",v.grassSeed},{"flowerSeed",v.flowerSeed},
                {"grassDensity",v.grassDensity},{"flowerPatchArea",v.flowerPatchArea},{"maxFlowerPatches",v.maxFlowerPatches}}},
            {"relief",{{"flatRadius",f.relief.flatRadius},{"hillHeight",f.relief.hillHeight},{"seed",f.relief.seed},
                {"ponds",[&] { Json a=Json::array(); for(const auto& p:f.relief.ponds) a.push_back({p.center.x,p.center.y,p.radius}); return a; }()},
                {"flats",[&] { Json a=Json::array(); for(const auto& fl:f.relief.flats) a.push_back({fl.x,fl.y,fl.z}); return a; }()}}},
            {"tiles",std::move(tiles)}}},
        {"npcs",std::move(npcs)},
        {"player",{{"id",s.player.id},{"position",Vec(s.player.position)},
            {"lookDegrees",Json::array({s.player.lookDegrees.x,s.player.lookDegrees.y})},
            {"money",s.player.money},{"seeds",s.player.seeds},{"crops",s.player.crops}}},
        {"environment",{{"time",s.environment.time},{"clockHours",s.environment.clockHours},{"minutesPerDay",s.environment.minutesPerDay},{"sunDirection",Vec(s.environment.sunDirection)},
            {"sunColor",Vec(s.environment.sunColor)},{"ambientColor",Vec(s.environment.ambientColor)}}}};
    return j.dump(2) + "\n";
}

ReadResult WorldSerializer::Decode(std::string_view text) {
    try {
        if(text.size()>16*1024*1024) throw std::runtime_error("World JSON exceeds 16 MiB limit");
        // Bound nesting before building a DOM, including for untrusted tool/agent input.
        auto callback=[](int depth, Json::parse_event_t, Json&) {
            if(depth>32) throw std::runtime_error("World JSON nesting is too deep");
            return true;
        };
        auto j=Json::parse(text.begin(),text.end(),callback);
        if(j.at("format")!="hearth-world") throw std::runtime_error("Not a Hearth world file");
        WorldSnapshot s; const int version=Int(j.at("version"));
        if(version!=1 && version!=CurrentVersion) throw std::runtime_error("Unsupported world format version: " + std::to_string(version));
        // Version 1 upgrades in memory with no labels and default traversal costs.
        s.id=j.at("id").get<std::string>();
        auto& f=s.farm; const auto& fj=j.at("farm");
        f.gridSize=Int(fj.at("gridSize")); f.tileSize=fj.at("tileSize").get<float>();
        if(fj.contains("foliage")) {
            const auto& vj=fj.at("foliage"); auto& v=f.foliage;
            v.generatorVersion=Seed(vj.at("generatorVersion"));
            v.grassSeed=Seed(vj.at("grassSeed")); v.flowerSeed=Seed(vj.at("flowerSeed"));
            v.grassDensity=vj.at("grassDensity").get<float>(); v.flowerPatchArea=vj.at("flowerPatchArea").get<float>();
            v.maxFlowerPatches=Int(vj.at("maxFlowerPatches"));
        }
        if(fj.contains("relief")) { // older saves are flat
            const auto& rj=fj.at("relief");
            f.relief.flatRadius=rj.value("flatRadius",0.0f); f.relief.hillHeight=rj.value("hillHeight",0.0f);
            f.relief.seed=Seed(rj.at("seed"));
            for(const auto& p:rj.value("ponds",Json::array()))
                f.relief.ponds.push_back({{p.at(0).get<float>(),p.at(1).get<float>()},p.at(2).get<float>()});
            for(const auto& fl:rj.value("flats",Json::array()))
                f.relief.flats.push_back({fl.at(0).get<float>(),fl.at(1).get<float>(),fl.at(2).get<float>()});
        }
        const auto& tiles=fj.at("tiles");
        if(f.gridSize<4 || f.gridSize>128 || !tiles.is_array() || tiles.size()!=size_t(f.gridSize)*f.gridSize)
            throw std::runtime_error("Invalid terrain dimensions or tile count");
        f.tiles.reserve(tiles.size());
        for(const auto& tj:tiles) {
            Tile tile(Type(tj.at("type")));
            tile.traversalCost=version==1 ? 1.f : tj.at("traversalCost").get<float>();
            // Farm soil always takes its type's color (older saves kept a grass-like green for ripe tiles).
            if(tj.contains("color") && !tile.IsFarm()) tile.color=Vec(tj.at("color"));
            tile.visible=tj.value("visible",tile.visible); tile.grassDensity=tj.value("grassDensity",tile.grassDensity);
            if(tj.contains("crop")) {
                const auto& cj=tj.at("crop"); auto& c=tile.crop;
                c.growthTimer=cj.value("growthTimer",c.growthTimer); c.waterLevel=cj.value("waterLevel",c.waterLevel);
                c.waterDecayRate=cj.value("waterDecayRate",c.waterDecayRate); c.growthTime=cj.value("growthTime",c.growthTime);
                c.witherTime=cj.value("witherTime",c.witherTime); c.timeSinceWatered=cj.value("timeSinceWatered",c.timeSinceWatered);
                if(cj.contains("growthStage")) c.growthStage=Int(cj.at("growthStage"));
            }
            f.tiles.push_back(tile);
        }
        if(version>=2) {
            const auto& labels=j.at("labels");
            if(!labels.is_array() || labels.size()>4096) throw std::runtime_error("Invalid map labels array");
            for(const auto& label:labels) s.labels.push_back({label.at("id").get<std::string>(),
                label.at("name").get<std::string>(),Vec(label.at("center"))});
        }
        if(j.contains("props")) { // saves from before props have none
            const auto& props=j.at("props");
            if(!props.is_array() || props.size()>8192) throw std::runtime_error("Invalid props array");
            for(const auto& p:props) s.props.push_back({p.at("id").get<std::string>(),p.at("model").get<std::string>(),
                Vec(p.at("position")),p.value("yaw",0.0f),p.value("scale",1.0f),
                p.contains("footprint") ? glm::vec2(p.at("footprint").at(0).get<float>(),p.at("footprint").at(1).get<float>()) : glm::vec2(0)});
        }
        if(j.contains("spots")) { // saves from before activity spots have none
            const auto& spots=j.at("spots");
            if(!spots.is_array() || spots.size()>4096) throw std::runtime_error("Invalid activity spots array");
            for(const auto& p:spots) {
                ActivitySpot spot;
                spot.id=p.at("id").get<std::string>(); spot.kind=p.at("kind").get<std::string>();
                spot.position=Vec(p.at("position")); spot.yaw=p.value("yaw",0.0f);
                if(spot.id.empty() || spot.id.size()>64 || spot.kind.empty() || spot.kind.size()>64 || !std::isfinite(spot.yaw))
                    throw std::runtime_error("Invalid activity spot");
                s.spots.push_back(std::move(spot));
            }
        }
        // Older saves hold a single "npc" object; newer ones an "npcs" array.
        const auto readNPC=[&](const Json& n) {
            NPCData d; d.id=n.at("id").get<std::string>(); d.model=n.at("model").get<std::string>();
            if(n.contains("traits")) d.traits=n.at("traits").get<NPCTraits>();
            d.position=Vec(n.at("position")); d.yaw=n.at("yaw").get<float>(); d.scale=n.at("scale").get<float>();
            d.moveSpeed=n.value("moveSpeed",d.moveSpeed); if(n.contains("target")) d.target=Vec(n.at("target"));
            d.storedCrops=n.value("storedCrops",0); // saves from before the market have none
            return d;
        };
        s.npcs.clear();
        if(j.contains("npcs")) {
            const auto& list=j.at("npcs");
            if(!list.is_array() || list.size()>64) throw std::runtime_error("Invalid npcs array");
            for(const auto& n:list) s.npcs.push_back(readNPC(n));
        } else s.npcs.push_back(readNPC(j.at("npc")));
        const auto& p=j.at("player"); s.player.id=p.at("id").get<std::string>(); s.player.position=Vec(p.at("position"));
        const auto& look=p.at("lookDegrees");
        if(!look.is_array() || look.size()!=2) throw std::runtime_error("Player lookDegrees must contain yaw and pitch");
        s.player.lookDegrees={look.at(0).get<float>(),look.at(1).get<float>()};
        s.player.money=p.value("money",s.player.money); s.player.seeds=p.value("seeds",s.player.seeds);
        s.player.crops=p.value("crops",s.player.crops);
        const auto& e=j.at("environment"); s.environment.time=e.at("time").get<float>();
        s.environment.sunDirection=Vec(e.at("sunDirection")); s.environment.sunColor=Vec(e.at("sunColor"));
        s.environment.ambientColor=Vec(e.at("ambientColor"));
        // Saves from before the game clock use the defaults.
        s.environment.clockHours=e.value("clockHours",s.environment.clockHours);
        s.environment.minutesPerDay=e.value("minutesPerDay",s.environment.minutesPerDay);
        const auto error=Validate(s); if(!error.empty()) return {std::nullopt,error};
        return {std::move(s),{}};
    } catch(const std::exception& e) { return {std::nullopt,e.what()}; }
}
}
