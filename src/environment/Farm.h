#pragma once

#include "Terrain.h"
#include "FoliageManager.h"
#include "engine/aabb.h"
#include "environment/Prop.h"
#include <string>

struct InteractionResult {
    bool success = false;
    std::string message;
    TileType newState = TileType::Grass;
};

class Farm
{
public:
    Farm() = default;
    // Which crop grows where (tile rectangle x, z, width, height -> "wheat", "pumpkin"...); corn elsewhere.
    struct CropArea { int x = 0, z = 0, width = 0, height = 0; std::string crop; };
    std::vector<CropArea> cropAreas;
    const std::string& CropAt(int x, int z) const {
        static const std::string none;
        for (const auto& a : cropAreas) if (x >= a.x && z >= a.z && x < a.x + a.width && z < a.z + a.height) return a.crop;
        return none;
    }
    ~Farm();
    Farm(const Farm&) = delete;
    Farm& operator=(const Farm&) = delete;

    void Init(int gridTiles = 64, float tileSize = 4.0f);
    void Init(const FarmState& state);
    FarmState CaptureState() const;
    void Swap(Farm& other) noexcept;
    PlotBounds GetPlotBounds() const;
    bool PaintTile(int x, int z, bool add);
    bool SetTraversalCost(int x, int z, float cost);
    bool CanTraverse(glm::vec3 from, glm::vec3 to, float radius = 0) const;
    // Marks tiles under props' footprints as occupied (farm soil never is). Call after props change.
    void SetOccupancy(const std::vector<world::Prop>& props);
    // A* route as world waypoints ending at `to`, shortened where a straight walk of this radius is clear.
    // Empty when unreachable.
    std::vector<glm::vec3> FindPath(glm::vec3 from, glm::vec3 to, float radius) const;
    // 1 per tile reachable on foot from a world position.
    std::vector<char> ReachableFrom(glm::vec3 from) const;

    void Update(float gameHours); // elapsed game hours

    void Render(
        Shader& terrainShader,
        const glm::mat4& view,
        const glm::mat4& projection,
        const glm::vec3& cameraPosition,
        const glm::vec3& sunDirection,
        const glm::vec3& sunColor,
        const glm::vec3& ambientColor,
        float time
    );

    bool SetTile(int x, int z, TileType type);
    // A saved game puts a tile back as it was: soil state and the crop on it (tile type changes included).
    bool RestoreTile(int x, int z, TileType type, const CropState& crop);

    float GetHeightAt(float worldX, float worldZ) const;
    float GetGrassDensity(float worldX, float worldZ) const;
    bool IsInBounds(float worldX, float worldZ) const;
    float GetWorldSize() const;
    
    InteractionResult Interact(float playerX, float playerZ);
    TileType GetTileTypeAt(float worldX, float worldZ) const;
    bool IsOnFarmPlot(float worldX, float worldZ) const;
    std::string GetTileStatusText(float worldX, float worldZ) const;
    std::string GetInteractionHint(float worldX, float worldZ) const;
    
    void ResolveTerrainCollision(glm::vec3& position, PhysicsComponent& physics, float heightOffset = 1.25f) const;

    Terrain& GetTerrain() { return terrain; }
    const Terrain& GetTerrain() const { return terrain; }
    const GrassManager* GetGrassManager() const { return foliage.GetGrassManager(); }
    // Changes whenever a crop is planted, grows, withers or is cleared (renderers cache crop instances).
    unsigned CropRevision() const { return cropRevision; }

private:
    Terrain terrain;
    FoliageManager foliage;
    
    unsigned cropRevision = 0;
    bool initialized = false;

    void UpdateCropGrowth(float deltaTime); // deltaTime: elapsed game hours
    void CropsChanged();
    
    bool foliageDirty = false;
    FoliageSettings foliageSettings;
};
