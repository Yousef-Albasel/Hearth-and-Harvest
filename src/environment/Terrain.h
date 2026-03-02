#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <unordered_map>
#include "Vendor/Shader.h"
#include "Vendor/VertexArray.h"
#include "Vendor/VertexBufferLayout.h"
#include "Vendor/ElementBuffer.h"
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include "ChunkKey.h"

struct PendingMesh {
    ChunkKey key;
    std::vector<float> vertices;
    std::vector<unsigned int> indices;
};


class TerrainChunk {
public:
    TerrainChunk(const PendingMesh& mesh);
    ~TerrainChunk();

    void Render(Shader& shader);

    ChunkKey key;

private:
    VertexArray* va = nullptr;
    VertexBuffer* vb = nullptr;
    ElementBuffer* ib = nullptr;
    unsigned int indexCount = 0;
};

class Terrain {
public:
    Terrain();
    ~Terrain();

    void Init(float chunkWorldSize = 32.0f, int chunkResolution = 33);
    void Update(const glm::vec3& cameraPosition, float deltaTime);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection);
    void RenderForShadow(Shader& shader, const glm::mat4& lightSpaceMatrix);
    
    // Get exact height for physics
    float GetHeightAt(float worldX, float worldZ) const;
    void SetNoiseParams(float scale, float amplitude) {
        noiseScale = scale;
        noiseAmplitude = amplitude;
    }
    
    float GetNoiseHeight(float worldX, float worldZ) const;
    void SetHillParams(float scale, float intensity, float sharpness);
    void SetWaterParams(float level, float sandRange) {
        waterLevel = level;
        sandBlendRange = sandRange;
    }
    
    glm::vec3 GetTerrainColor(float height, float worldX, float worldZ) const;
    float PerlinNoise(float x, float z) const;

    ChunkKey WorldToChunkKey(float worldX, float worldZ) const;
    float GetVegetationDensity(float worldX, float worldZ) const;
    float GetGrassDensity(float worldX, float worldZ) const;
    float GetTreeDensity(float worldX, float worldZ) const;
    float GetVegetationType(float worldX, float worldZ) const;
    
    enum class RegionType { FARM, SUNFLOWER_FIELD, FOREST, LAKE, MOUNTAIN };
    
    struct RegionParams {
        float heightScale = 1.0f;
        float heightOffset = 0.0f;
        float treeDensityModifier = 1.0f;
        glm::vec3 groundColorOverride = glm::vec3(-1.0f);
        bool hasWater = false;
    };
    
    struct RegionKey {
        int x, z;
        RegionKey() : x(0), z(0) {}
        RegionKey(int x_, int z_) : x(x_), z(z_) {}
        bool operator==(const RegionKey& o) const { return x == o.x && z == o.z; }
    };
    
    RegionKey WorldToRegionKey(float worldX, float worldZ) const;
    RegionType GetRegionType(int regionX, int regionZ) const;
    RegionParams GetRegionParams(RegionType type) const;
    RegionParams GetBlendedParams(float worldX, float worldZ) const;
    bool IsMountainRegion(float worldX, float worldZ) const;
    bool IsForestRegion(float worldX, float worldZ) const;
private:
    void UpdateChunks(const glm::vec3& cameraPosition);
    void BuildMeshCPU(ChunkKey key, std::vector<float>& vertices, std::vector<unsigned int>& indices);
    void WorkerThreadFunction();
    float GetRawHeight(float x, float z) const;

    // Settings
    float chunkSize;
    int chunkResolution;
    int renderDistance;
    float noiseScale = 0.03f;
    float noiseAmplitude = 10.0f;
    int seed = 12345;
    float hillScale = 0.005f;
    float hillIntensity = 15.0f;
    float hillSharpness = 2.0f;
    float waterLevel = -2.0f;
    float sandBlendRange = 3.0f;
    int chunksPerRegion = 8;

    // Threading
    std::queue<ChunkKey> jobQueue;
    std::mutex jobMutex;
    std::condition_variable jobCV;

    std::queue<PendingMesh> finishedMeshes;
    std::mutex meshMutex;

    std::thread workerThread;
    std::atomic<bool> workerRunning;
    
    std::unordered_map<ChunkKey, TerrainChunk*> chunks;
    ChunkKey lastCameraChunk = { -999, -999 };
    
    // Perlin helpers
    float ApplySteepnessCurve(float noise) const;
    float Fade(float t) const;
    float Lerp(float t, float a, float b) const;
    float Grad(int hash, float x, float z) const;
};