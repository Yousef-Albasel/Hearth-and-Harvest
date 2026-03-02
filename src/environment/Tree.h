#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <map>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include "../Vendor/Shader.h"
#include "../engine/aabb.h"
#include "ChunkKey.h"
#include "LSystemTree.h"

class Terrain;

// Tree instance data for GPU instancing
struct TreeInstanceData {
    glm::vec3 position;
    float rotation;
    float scale;
    int templateIndex;
    AABB aabb;
};

struct TreeJob {
    ChunkKey key;
    Terrain* terrain;
};

struct PendingTreeChunk {
    ChunkKey key;
    std::vector<TreeInstanceData> instances;
};

class TreeChunk {
public:
    ChunkKey key;
    std::vector<TreeInstanceData> instances;
    
    TreeChunk(const PendingTreeChunk& pending) : key(pending.key), instances(pending.instances) {}
    ~TreeChunk() = default;
    
    const std::vector<TreeInstanceData>& GetInstances() const { return instances; }
};

// Template-based tree manager with instancing
class TreeManager {
public:
    static const int NUM_TEMPLATES = 6;
    
    TreeManager();
    ~TreeManager();
    
    void Init(float density);
    void Update(const glm::vec3& cameraPos, Terrain* terrain);
    void Render(Shader& branchShader, Shader& leafShader, const glm::mat4& view, const glm::mat4& projection, const glm::vec3& cameraPos, float time, const glm::mat4& lightSpaceMatrix);
    void RenderShadow(Shader& shadowShader, const glm::mat4& lightSpaceMatrix);
    
    TreeInstanceData* CheckCollision(const AABB& testAABB);
    std::vector<TreeInstanceData*> GetTreesNear(const glm::vec3& position, float radius);
    void SetDensity(float d);
    void SetLeafDensity(float d);
    void RegenerateTemplates();
    
private:
    // Tree templates (pre-generated meshes)
    LSystemTree* templates[NUM_TEMPLATES];
    
    // Instance transforms per template
    std::vector<glm::mat4> instanceTransforms[NUM_TEMPLATES];
    GLuint instanceVBO[NUM_TEMPLATES];
    bool instanceBuffersInitialized;
    
    std::map<ChunkKey, TreeChunk*> treeChunks;
    ChunkKey lastCameraChunk;
    bool needsInstanceBufferUpdate;
    
    float density;
    int renderDistance;
    
    std::thread workerThread;
    std::mutex jobMutex;
    std::mutex meshMutex;
    std::condition_variable jobCV;
    std::queue<TreeJob> jobQueue;
    std::queue<PendingTreeChunk> finishedChunks;
    bool workerRunning;
    
    void WorkerThreadFunction();
    void GenerateTreesCPU(const ChunkKey& key, Terrain* terrain, std::vector<TreeInstanceData>& instances);
    void GenerateTemplates();
    void UpdateInstanceBuffers();
    void SetupInstanceAttribute(LSystemTree* tree, GLuint vbo);
};

// For backwards compatibility
using TreeInstance = TreeInstanceData;