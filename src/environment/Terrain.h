#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "Vendor/Shader.h"
#include "Vendor/VertexArray.h"
#include "Vendor/VertexBufferLayout.h"
#include "Vendor/ElementBuffer.h"


#include "Tile.h"
#include "FarmState.h"

class Terrain {
public:
    Terrain();
    ~Terrain();
    Terrain(const Terrain&) = delete;
    Terrain& operator=(const Terrain&) = delete;
    void Init(int gridTiles, float tileSize, const std::vector<Tile>& tiles, const TerrainRelief& relief = {});
    const TerrainRelief& GetRelief() const { return relief; }
    void Swap(Terrain& other) noexcept;

    void Init(int gridTiles = 32, float tileSize = 2.0f);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection);

    float GetHeightAt(float worldX, float worldZ) const; // hills plus pond basins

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
    float HillHeight(float worldX, float worldZ) const;
    void BuildMesh();
    void UploadTileMap(); // one texel per tile color, for the terrain shader's soil edges

    VertexArray* va = nullptr;
    VertexBuffer* vb = nullptr;
    ElementBuffer* ib = nullptr;
    unsigned int indexCount = 0;
    unsigned int tileMap = 0; // GL texture, numTiles x numTiles RGB float

    std::vector<float> vertices;
    std::vector<unsigned int> indices;
    bool meshDirty = false;
    void BuildVertexData();

    std::vector<std::vector<Tile>> map;
    TerrainRelief relief;

    void InitializeMap();
    int numTiles;
    float tileSize;
};
