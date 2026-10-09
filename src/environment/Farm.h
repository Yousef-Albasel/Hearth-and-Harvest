#pragma once

#include "Terrain.h"
#include "FoliageManager.h"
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
    ~Farm();

    void Init(int gridTiles = 64, float tileSize = 4.0f);

    void Update(float deltaTime);

    void Render(
        Shader& terrainShader,
        const glm::mat4& view,
        const glm::mat4& projection,
        const glm::vec3& cameraPosition,
        const glm::vec3& sunDirection,
        const glm::vec3& sunColor,
        const glm::vec3& ambientColor,
        const glm::vec3& fogColor,
        float fogDensity,
        float fogStart,
        float fogEnd,
        float time
    );

    // Render crop objects on top of plots
    void RenderCrops(
        const glm::mat4& view,
        const glm::mat4& projection,
        const glm::vec3& cameraPosition,
        const glm::vec3& sunDirection,
        const glm::vec3& sunColor,
        const glm::vec3& ambientColor,
        const glm::vec3& fogColor,
        float fogDensity,
        float fogStart,
        float fogEnd,
        float time
    );

    bool SetTile(int x, int z, TileType type);

    float GetHeightAt(float worldX, float worldZ) const;
    float GetGrassDensity(float worldX, float worldZ) const;
    bool IsInBounds(float worldX, float worldZ) const;
    float GetWorldSize() const;
    
    InteractionResult Interact(float playerX, float playerZ);
    TileType GetTileTypeAt(float worldX, float worldZ) const;
    bool IsOnFarmPlot(float worldX, float worldZ) const;
    std::string GetTileStatusText(float worldX, float worldZ) const;
    std::string GetInteractionHint(float worldX, float worldZ) const;
    
    Terrain& GetTerrain() { return terrain; }

private:
    Terrain terrain;
    FoliageManager foliage;
    
    Shader* cropShader = nullptr;
    VertexArray* cropVA = nullptr;
    VertexBuffer* cropVB = nullptr;
    ElementBuffer* cropIB = nullptr;
    unsigned int cropIndexCount = 0;
    bool cropMeshDirty = true;
    
    void InitFarmArea();
    void UpdateCropGrowth(float deltaTime);
    void BuildCropMesh();
    void UpdateCropMesh();
    
    int farmStartX = 14;
    int farmStartZ = 14;
    int farmWidth = 4;
    int farmHeight = 4;
};