#include "WorldQuery.h"
#include "WorldSerializer.h"
#include "environment/GridNavigation.h"
#include "environment/Pathfinding.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace world {
WorldQuery::WorldQuery(WorldSnapshot snapshot) : data(std::move(snapshot)) {
    const auto error=WorldSerializer::Validate(data);
    if(!error.empty()) throw std::invalid_argument(error);
    auto& f=data.farm;
    for(const auto& prop:data.props) ForEachPropTile(prop,f.gridSize,f.tileSize,[&](int x,int z) {
        auto& tile=f.tiles[size_t(z)*f.gridSize+x];
        if(!tile.IsFarm()) tile.occupied=true;
    });
}
std::vector<glm::ivec2> WorldQuery::FindPath(glm::ivec2 from, glm::ivec2 to) const {
    const auto& f=data.farm;
    return navigation::FindTilePath(f.gridSize,f.tileSize,[&](int x,int z) { return &f.tiles[size_t(z)*f.gridSize+x]; },from,to);
}
std::optional<TileObservation> WorldQuery::GetTile(int x, int z) const {
    const auto& f=data.farm;
    if(x<0 || z<0 || x>=f.gridSize || z>=f.gridSize) return std::nullopt;
    const float half=f.gridSize*f.tileSize*.5f;
    TileObservation result;
    result.x=x; result.z=z; result.center={-half+(x+.5f)*f.tileSize,0,-half+(z+.5f)*f.tileSize};
    result.tile=f.tiles[z*f.gridSize+x];
    result.onFarm=result.tile.IsFarm();
    if(result.onFarm) switch(result.tile.type) {
        case TileType::Plot: result.interaction=FarmInteraction::Plant; break;
        case TileType::Seeded: case TileType::Growing: result.interaction=FarmInteraction::Water; break;
        case TileType::Grown: result.interaction=FarmInteraction::Harvest; break;
        case TileType::Withered: result.interaction=FarmInteraction::Clear; break;
        default: break;
    }
    return result;
}
std::optional<TileObservation> WorldQuery::GetTileAt(float x, float z) const {
    const auto& f=data.farm; const float half=f.gridSize*f.tileSize*.5f;
    if(!std::isfinite(x) || !std::isfinite(z) || x < -half || z < -half || x>half || z>half) return std::nullopt;
    return GetTile(std::min(f.gridSize-1,int(std::floor((x+half)/f.tileSize))),
        std::min(f.gridSize-1,int(std::floor((z+half)/f.tileSize))));
}
std::vector<TileObservation> WorldQuery::FindTiles(TileType type, bool farmOnly) const {
    std::vector<TileObservation> results;
    for(int z=0;z<data.farm.gridSize;++z) for(int x=0;x<data.farm.gridSize;++x) {
        auto tile=GetTile(x,z);
        if(tile->tile.type==type && (!farmOnly || tile->onFarm)) results.push_back(*tile);
    }
    return results;
}
std::optional<TileObservation> WorldQuery::FindNearestTile(glm::vec3 position, TileType type, float radius, bool farmOnly) const {
    if(!std::isfinite(position.x) || !std::isfinite(position.z) || std::isnan(radius) || radius<0) return std::nullopt;
    std::optional<TileObservation> nearest;
    double best=double(radius)*radius;
    for(int z=0;z<data.farm.gridSize;++z) for(int x=0;x<data.farm.gridSize;++x) {
        auto tile=GetTile(x,z);
        if(tile->tile.type!=type || (farmOnly && !tile->onFarm)) continue;
        const double dx=double(tile->center.x)-position.x, dz=double(tile->center.z)-position.z;
        const double distance=dx*dx+dz*dz;
        if(distance<=best && (!nearest || distance<best)) { best=distance; nearest=tile; }
    }
    return nearest;
}
std::optional<NPCData> WorldQuery::FindNPC(std::string_view id) const {
    for(const auto& npc:data.npcs) if(npc.id==id) return npc;
    return std::nullopt;
}
std::optional<MapLabel> WorldQuery::FindLabel(std::string_view id) const {
    for(const auto& label:data.labels) if(label.id==id) return label;
    return std::nullopt;
}
std::vector<MapLabel> WorldQuery::FindLabelsByName(std::string_view name) const {
    std::vector<MapLabel> result;
    for(const auto& label:data.labels) if(label.name==name) result.push_back(label);
    return result;
}
bool WorldQuery::IsWalkable(int x, int z) const {
    const auto tile=GetTile(x,z);
    return tile && tile->tile.IsWalkable();
}
std::vector<TileObservation> WorldQuery::WalkableNeighbors(int x, int z) const {
    std::vector<TileObservation> result;
    if(!IsWalkable(x,z)) return result;
    for(const auto offset : {glm::ivec2(0,-1),glm::ivec2(1,0),glm::ivec2(0,1),glm::ivec2(-1,0)}) {
        auto tile=GetTile(x+offset.x,z+offset.y);
        if(tile && tile->tile.IsWalkable()) result.push_back(*tile);
    }
    return result;
}
bool WorldQuery::CanTraverse(glm::vec3 from, glm::vec3 to, float radius) const {
    const auto& f=data.farm;
    return navigation::CanTraverse(f.gridSize,f.tileSize,[&](int x,int z) { return &f.tiles[z*f.gridSize+x]; },from,to,radius);
}
}
