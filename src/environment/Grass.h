#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <unordered_map>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include "VertexArray.h"
#include "VertexBuffer.h"
#include "ElementBuffer.h"
#include "Shader.h"
#include "ChunkKey.h"
class Terrain;


struct GrassInstance {
    glm::vec3 position;
    float rotation;
    float scale;
    
};

struct PendingGrassMesh {
    ChunkKey key;
    std::vector<GrassInstance> instances;
};

struct GrassJob {
    ChunkKey key;
    Terrain* terrain;
};

class GrassChunk {
public:
    GrassChunk(const PendingGrassMesh& mesh);
    ~GrassChunk();
    
    void Render(Shader& shader);
    
    ChunkKey key;
    
private:
    VertexArray* va = nullptr;
    VertexBuffer* vb = nullptr;
    ElementBuffer* ib = nullptr;
    VertexBuffer* instanceVB = nullptr;
    unsigned int instanceCount = 0;
};

class GrassManager {
public:
    GrassManager();
    ~GrassManager();
    
    void Init(float density);
    void Update(const glm::vec3& cameraPos, Terrain* terrain);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection, float time);
    void SetDensity(float d);
    
private:
    void WorkerThreadFunction();
    void GenerateGrassInstancesCPU(const ChunkKey& key, Terrain* terrain, 
                                   std::vector<GrassInstance>& instances);
    
    float density;
    int renderDistance;
    ChunkKey lastCameraChunk;
    
    std::unordered_map<ChunkKey, GrassChunk*> grassChunks;
    
    // Multithreading
    std::thread workerThread;
    bool workerRunning;
    std::mutex jobMutex;
    std::mutex meshMutex;
    std::condition_variable jobCV;
    std::queue<GrassJob> jobQueue;
    std::queue<PendingGrassMesh> finishedMeshes;
};