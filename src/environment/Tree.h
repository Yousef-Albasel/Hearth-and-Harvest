#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <map>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include "Shader.h"
#include "../engine/aabb.h"
#include "ChunkKey.h"

// Forward declarations
class Terrain;
class Model; // Your Assimp model class

// Individual tree instance
struct TreeInstance {
    glm::vec3 position;
    float rotation;
    float scale;
    int modelVariant; // Which tree model to use (0-2 for variety)
    AABB aabb;
    
    TreeInstance() 
        : position(0.0f), rotation(0.0f), scale(1.0f), modelVariant(0) {}
};

// Job for worker thread
struct TreeJob {
    ChunkKey key;
    Terrain* terrain;
};

// Pending tree data from worker thread
struct PendingTreeChunk {
    ChunkKey key;
    std::vector<TreeInstance> trees;
};

// ============= TreeChunk - Manages trees in one chunk =============
class TreeChunk {
public:
    ChunkKey key;
    std::vector<TreeInstance> trees;
    
    TreeChunk(const PendingTreeChunk& pending);
    ~TreeChunk() = default;
    
    void Render(Shader& shader, Model** treeModels, int modelCount);
    
    // Get all AABBs in this chunk for collision testing
    const std::vector<TreeInstance>& GetTrees() const { return trees; }
};

// ============= TreeManager - Manages all tree chunks =============
class TreeManager {
public:
    TreeManager();
    ~TreeManager();
    
    void Init(float density, Model** models, int modelCount);
    void Update(const glm::vec3& cameraPos, Terrain* terrain);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection);
    
    // Collision detection - returns all trees near a point
    std::vector<TreeInstance*> GetTreesNear(const glm::vec3& position, float radius);
    
    // Check collision with AABB
    TreeInstance* CheckCollision(const AABB& testAABB);
    
    void SetDensity(float d);
    
private:
    // Tree models (owned externally)
    Model** treeModels;
    int treeModelCount;
    
    // Chunk management
    std::map<ChunkKey, TreeChunk*> treeChunks;
    ChunkKey lastCameraChunk;
    
    float density;
    int renderDistance;
    
    // Multithreading
    std::thread workerThread;
    std::mutex jobMutex;
    std::mutex meshMutex;
    std::condition_variable jobCV;
    std::queue<TreeJob> jobQueue;
    std::queue<PendingTreeChunk> finishedChunks;
    bool workerRunning;
    
    void WorkerThreadFunction();
void GenerateTreesCPU(const ChunkKey& key, Terrain* terrain,
                      std::vector<TreeInstance>& trees);    
    // Frustum culling helper
    bool IsChunkVisible(const ChunkKey& key, const glm::vec3& cameraPos, 
                       const glm::vec3& cameraFront, float fov);
};