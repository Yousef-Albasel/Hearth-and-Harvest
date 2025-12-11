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
    
    glm::vec3 GetTerrainColor(float height) const;

    ChunkKey WorldToChunkKey(float worldX, float worldZ) const;
private:
    void UpdateChunks(const glm::vec3& cameraPosition);
    void BuildMeshCPU(ChunkKey key, std::vector<float>& vertices, std::vector<unsigned int>& indices);
    void WorkerThreadFunction();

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
    float PerlinNoise(float x, float z) const;
    float Fade(float t) const;
    float Lerp(float t, float a, float b) const;
    float Grad(int hash, float x, float z) const;
};