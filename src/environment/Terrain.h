#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "Vendor/Shader.h"
#include "Vendor/VertexArray.h"
#include "Vendor/VertexBufferLayout.h"
#include "Vendor/ElementBuffer.h"


enum class TileType{
    Grass,
    Plot,       // Bare tilled soil
    Seeded,     // Seeds planted, needs water
    Watered,    // Watered, growing
    Growing,    // Actively growing (mid-stage)
    Grown,      // Ready to harvest
    Withered    // Died from lack of water
};

struct CropState {
    float growthTimer = 0.0f;       // Time since last stage change
    float waterLevel = 0.0f;        // 0.0 = dry, 1.0 = fully watered
    float waterDecayRate = 0.08f;   // Water drains per second
    float growthTime = 8.0f;        // Seconds to advance one growth stage
    float witherTime = 15.0f;       // Seconds without water before withering
    float timeSinceWatered = 0.0f;  // Tracks time since last watering
    int growthStage = 0;            // 0=seed, 1=sprout, 2=mid, 3=full
};

struct Tile
{
    TileType type = TileType::Grass;

    glm::vec3 color = glm::vec3(0.30f, 0.65f, 0.20f);
    bool visible = true;
    float grassDensity = 0.8f;
    
    CropState crop;

    Tile() = default;

    explicit Tile(TileType type)
        : type(type)
    {
        ApplyDefaults();
    }

    void ApplyDefaults()
    {
        switch (type)
        {
        case TileType::Grass:
            color = glm::vec3(0.30f, 0.65f, 0.20f);
            grassDensity = 0.8f;
            break;

        case TileType::Plot:
            color = glm::vec3(0.35f, 0.22f, 0.10f);
            grassDensity = 0.0f;
            crop = CropState();
            break;
            
        case TileType::Seeded:
            color = glm::vec3(0.38f, 0.25f, 0.12f);
            grassDensity = 0.0f;
            break;
            
        case TileType::Watered:
            color = glm::vec3(0.25f, 0.18f, 0.08f);
            grassDensity = 0.0f;
            break;
            
        case TileType::Growing:
            color = glm::vec3(0.28f, 0.20f, 0.09f);
            grassDensity = 0.0f;
            break;
            
        case TileType::Grown:
            color = glm::vec3(0.45f, 0.55f, 0.15f);
            grassDensity = 0.0f;
            break;
            
        case TileType::Withered:
            color = glm::vec3(0.40f, 0.30f, 0.18f);
            grassDensity = 0.0f;
            break;
        }
    }

    void SetType(TileType newType)
    {
        type = newType;
        ApplyDefaults();
    }
};


class Terrain {
public:
    Terrain();
    ~Terrain();

    void Init(int gridTiles = 32, float tileSize = 2.0f);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection);

    float GetHeightAt(float worldX, float worldZ) const;

    float GetWorldSize() const { return numTiles * tileSize; }
    float GetHalfSize() const { return GetWorldSize() * 0.5f; }
    
    glm::vec3 GetTerrainColor(float worldX, float worldZ) const;
    float GetGrassDensity(float worldX, float worldZ) const;

    bool IsInBounds(float worldX, float worldZ) const;
    std::vector<std::vector<Tile>> GetMap() const;
    void DisplayMap() const;
    bool SetTile(int x, int z, TileType type);
    Tile* GetTile(int x, int z);
    const Tile* GetTile(int x, int z) const;
    void UpdateMesh();
    
    // Convert world coords to tile coords
    bool WorldToTile(float worldX, float worldZ, int& tileX, int& tileZ) const;
    
    int GetNumTiles() const { return numTiles; }
    float GetTileSize() const { return tileSize; }

    
private:
    void BuildMesh();

    VertexArray* va = nullptr;
    VertexBuffer* vb = nullptr;
    ElementBuffer* ib = nullptr;
    unsigned int indexCount = 0;

    std::vector<float> vertices;
    std::vector<unsigned int> indices;
    bool meshDirty = false;
    void BuildVertexData();

    std::vector<std::vector<Tile>> map;

    void InitializeMap();
    int numTiles;
    float tileSize;
};