#pragma once

#include <glm/glm.hpp>
#include <vector>
#include <map>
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
    float tilt;
    glm::vec2 bendDir;
    glm::vec3 groundColor;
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
    ChunkKey key;
    VertexArray* va;
    VertexBuffer* vb;
    ElementBuffer* ib;
    VertexBuffer* instanceVB;
    unsigned int instanceCount;
    
    GrassChunk(const PendingGrassMesh& mesh);
    ~GrassChunk();
    
    void Render(Shader& shader);
};

class GrassManager {
private:
    std::map<ChunkKey, GrassChunk*> grassChunks;
    float density;
    int renderDistance;
    ChunkKey lastCameraChunk;
    
    // Multithreading
    std::thread workerThread;
    std::queue<GrassJob> jobQueue;
    std::queue<PendingGrassMesh> finishedMeshes;
    std::mutex jobMutex;
    std::mutex meshMutex;
    std::condition_variable jobCV;
    bool workerRunning;
    
    void WorkerThreadFunction();
    void GenerateGrassInstancesCPU(const ChunkKey& key, Terrain* terrain, 
                                   std::vector<GrassInstance>& instances);
    
public:
    GrassManager();
    ~GrassManager();
    
    void Init(float density);
    void Update(const glm::vec3& cameraPos, Terrain* terrain);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection, float time);
    void SetDensity(float d);
};