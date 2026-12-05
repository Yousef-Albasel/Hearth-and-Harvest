#pragma once
#include "WorldSnapshot.h"
#include <string_view>
#include <limits>

namespace world {
enum class FarmInteraction { None, Plant, Water, Harvest, Clear };
struct TileObservation {
    int x = 0, z = 0;
    glm::vec3 center{0};
    Tile tile;
    bool onFarm = false;
    FarmInteraction interaction = FarmInteraction::None;
};

// An immutable point-in-time view for agents/tools. No Scene, ImGui or OpenGL dependency.
class WorldQuery {
public:
    explicit WorldQuery(WorldSnapshot snapshot);
    const WorldSnapshot& Snapshot() const { return data; }
    std::optional<TileObservation> GetTile(int x, int z) const;
    std::optional<TileObservation> GetTileAt(float worldX, float worldZ) const;
    std::vector<TileObservation> FindTiles(TileType type, bool farmOnly = false) const;
    std::optional<TileObservation> FindNearestTile(glm::vec3 position, TileType type,
        float radius = std::numeric_limits<float>::infinity(), bool farmOnly = false) const;
    std::optional<NPCData> FindNPC(std::string_view id) const;
    const std::vector<MapLabel>& Labels() const { return data.labels; }
    const std::vector<Prop>& Props() const { return data.props; }
    std::optional<MapLabel> FindLabel(std::string_view id) const;
    std::vector<MapLabel> FindLabelsByName(std::string_view name) const;
    bool IsWalkable(int x, int z) const;
    // Four cardinal neighbors only. Entering cost = tileSize * neighbor.tile.traversalCost.
    std::vector<TileObservation> WalkableNeighbors(int x, int z) const;
    bool CanTraverse(glm::vec3 from, glm::vec3 to, float radius = 0) const;
    // A* tile path (8 neighbours, no corner cutting), start and goal included; empty if unreachable.
    // Props' footprints count as blocked, like in the live game.
    std::vector<glm::ivec2> FindPath(glm::ivec2 from, glm::ivec2 to) const;
    const PlayerData& Player() const { return data.player; }
private:
    WorldSnapshot data;
};
}
