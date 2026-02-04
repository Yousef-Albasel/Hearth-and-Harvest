#include "Tree.h"
#include "Terrain.h"
#include "../Vendor/Model.h"
#include <random>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <exception>
// ============= TreeChunk =============

TreeChunk::TreeChunk(const PendingTreeChunk& pending) {
    key = pending.key;
    trees = pending.trees;
}
void TreeChunk::Render(Shader& shader, Model** treeModels, int modelCount) {
    if (!treeModels || modelCount == 0) return;

    for (const auto& tree : trees) {
        if (tree.modelVariant >= modelCount) continue;

        Model* m = treeModels[tree.modelVariant];
        if (!m) continue;

        glm::mat4 model = glm::mat4(1.0f);
        model = glm::translate(model, tree.position);
        model = glm::rotate(model, tree.rotation, glm::vec3(0, 1, 0));
        model = glm::scale(model, glm::vec3(tree.scale));

        glm::mat4 finalModel = model * m->GetCorrectionTransform();

        shader.SetUniformMat4f("model", finalModel);
        m->Draw(shader);
    }
}

// ============= TreeManager =============

TreeManager::TreeManager()
    : treeModels(nullptr)
    , treeModelCount(0)
    , density(5.0f)
    , renderDistance(8)
    , lastCameraChunk({0, 0})
    , workerRunning(false)
{
}

TreeManager::~TreeManager() {
    // Signal worker thread to stop
    workerRunning = false;
    jobCV.notify_all();
    
    // Wait for worker thread to finish
    if (workerThread.joinable()) {
        workerThread.join();
    }
    
    // Clean up chunks
    for (auto& pair : treeChunks) {
        delete pair.second;
    }
    treeChunks.clear();
}

void TreeManager::Init(float d, Model** models, int modelCount) {
    density = d;
    treeModels = models;
    treeModelCount = modelCount;
    
    // Start worker thread
    workerRunning = true;
    workerThread = std::thread(&TreeManager::WorkerThreadFunction, this);
    
    std::cout << "Tree system initialized with density: " << density 
              << ", models: " << modelCount << std::endl;
}

void TreeManager::WorkerThreadFunction() {
    while (workerRunning) {
        TreeJob job;
        bool hasJob = false;
        
        {
            std::unique_lock<std::mutex> lock(jobMutex);
            jobCV.wait(lock, [this] { return !jobQueue.empty() || !workerRunning; });
            
            if (!workerRunning) {
                break;
            }
            
            if (!jobQueue.empty()) {
                job = jobQueue.front();
                jobQueue.pop();
                hasJob = true;
            }
        }
        
        if (hasJob) {
            PendingTreeChunk chunk;
            chunk.key = job.key;
            
            // CPU heavy work (outside of lock)
            GenerateTreesCPU(job.key, job.terrain, chunk.trees);
            
            // Send to main thread
            {
                std::lock_guard<std::mutex> lock(meshMutex);
                finishedChunks.push(chunk);
            }
        }
    }
}

void TreeManager::GenerateTreesCPU(const ChunkKey& key, Terrain* terrain,
                                   std::vector<TreeInstance>& trees) {
    std::mt19937 rng(key.x * 374761393 + key.z * 668265263);
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    
    float chunkSize = 32.0f;
    float chunkWorldX = key.x * chunkSize;
    float chunkWorldZ = key.z * chunkSize;
    
    // Sample more points, filter by noise
    int sampleCount = (int)(density * density * 2.0f);
    
    for (int i = 0; i < sampleCount; ++i) {
        float localX = dist(rng) * chunkSize;
        float localZ = dist(rng) * chunkSize;
        
        float worldX = chunkWorldX + localX;
        float worldZ = chunkWorldZ + localZ;
        
        // MULTI-LAYER NOISE SAMPLING
        float vegDensity = terrain->GetVegetationDensity(worldX, worldZ);
        float treeDensity = terrain->GetTreeDensity(worldX, worldZ);
        float vegType = terrain->GetVegetationType(worldX, worldZ);
        
        // Combined probability
        float treeProbability = vegDensity * treeDensity;
        
        // Threshold: 0.4 = sparse, 0.3 = moderate, 0.2 = dense
        if (dist(rng) > treeProbability * 2.5f - 0.4f) {
            continue; // Skip this tree
        }
        
        float height = terrain->GetHeightAt(worldX, worldZ);
        
        // Only place trees above water and below peaks
        if (height > -19.0f && height < 25.0f) {
            TreeInstance tree;
            tree.position = glm::vec3(worldX, height, worldZ);
            tree.rotation = dist(rng) * 6.28318530718f;
            
            // Scale variation based on "fertility" (vegetation density)
            float baseScale = 0.6f + vegDensity * 0.8f; // 0.6 to 1.4
            tree.scale = baseScale + (dist(rng) - 0.5f) * 0.3f;
            
            // Model variant based on type noise
            tree.modelVariant = (int)(vegType * treeModelCount);
            
            float baseWidth = 1.5f * tree.scale;
            float baseHeight = 6.0f * tree.scale;
            tree.aabb.min = tree.position + glm::vec3(-baseWidth, 0.0f, -baseWidth);
            tree.aabb.max = tree.position + glm::vec3(baseWidth, baseHeight, baseWidth);
            
            trees.push_back(tree);
        }
    }
}

void TreeManager::Update(const glm::vec3& cameraPos, Terrain* terrain) {
    if (!terrain) return;
    
    // Process finished chunks on main thread
    {
        std::lock_guard<std::mutex> lock(meshMutex);
        while (!finishedChunks.empty()) {
            PendingTreeChunk chunk = finishedChunks.front();
            finishedChunks.pop();
            
            if (!chunk.trees.empty()) {
                treeChunks[chunk.key] = new TreeChunk(chunk);
            }
        }
    }
    
    ChunkKey currentChunk = terrain->WorldToChunkKey(cameraPos.x, cameraPos.z);
    
    if (currentChunk == lastCameraChunk) return;
    lastCameraChunk = currentChunk;
    
    // Remove distant chunks
    std::vector<ChunkKey> toRemove;
    for (auto& pair : treeChunks) {
        int dx = std::abs(pair.first.x - currentChunk.x);
        int dz = std::abs(pair.first.z - currentChunk.z);
        if (dx > renderDistance || dz > renderDistance) {
            toRemove.push_back(pair.first);
        }
    }
    
    for (const auto& key : toRemove) {
        delete treeChunks[key];
        treeChunks.erase(key);
    }
    
    // Add new chunks
    float chunkSize = 32.0f;
    int chunksPerRegion = 4;
    float regionSize = chunkSize * chunksPerRegion;
    
    for (int x = -renderDistance; x <= renderDistance; ++x) {
        for (int z = -renderDistance; z <= renderDistance; ++z) {
            ChunkKey key = { currentChunk.x + x, currentChunk.z + z };
            
            float chunkCenterX = key.x * chunkSize + chunkSize * 0.5f;
            float chunkCenterZ = key.z * chunkSize + chunkSize * 0.5f;
            int regionX = (int)std::floor(chunkCenterX / regionSize);
            int regionZ = (int)std::floor(chunkCenterZ / regionSize);
            if (std::abs(regionX) > 1 || std::abs(regionZ) > 1) continue;
            
            if (treeChunks.find(key) == treeChunks.end()) {
                bool alreadyQueued = false;
                {
                    std::lock_guard<std::mutex> lock(jobMutex);
                    std::queue<TreeJob> tempQueue = jobQueue;
                    while (!tempQueue.empty()) {
                        if (tempQueue.front().key == key) {
                            alreadyQueued = true;
                            break;
                        }
                        tempQueue.pop();
                    }
                }
                
                if (!alreadyQueued) {
                    {
                        std::lock_guard<std::mutex> lock(jobMutex);
                        jobQueue.push({key, terrain});
                    }
                    jobCV.notify_one();
                }
            }
        }
    }
}

void TreeManager::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection) {
    if (treeChunks.empty()) {
        return; // Nothing to render
    }
    
    if (!treeModels || treeModelCount == 0) {
        return; // No models loaded
    }
    
    // Check if first model is valid
    if (treeModels[0] == nullptr) {
        return;
    }
    
    shader.Bind();
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    
    for (auto& pair : treeChunks) {
        if (pair.second != nullptr) {
            pair.second->Render(shader, treeModels, treeModelCount);
        }
    }
}

std::vector<TreeInstance*> TreeManager::GetTreesNear(const glm::vec3& position, float radius) {
    std::vector<TreeInstance*> nearbyTrees;
    
    float radiusSq = radius * radius;
    
    for (auto& pair : treeChunks) {
        for (auto& tree : pair.second->trees) {
            glm::vec3 diff = position - tree.position;
            float distSq = glm::dot(diff, diff);
            if (distSq <= radiusSq) {
                nearbyTrees.push_back(&tree);
            }
        }
    }
    
    return nearbyTrees;
}

TreeInstance* TreeManager::CheckCollision(const AABB& testAABB) {
    // Get nearby chunks only (optimization)
    glm::vec3 center = testAABB.getCenter();
    
    // Check only loaded chunks
    for (auto& pair : treeChunks) {
        for (auto& tree : pair.second->trees) {
            if (CheckAABBCollision(testAABB, tree.aabb)) {
                return &tree;
            }
        }
    }
    
    return nullptr;
}

void TreeManager::SetDensity(float d) {
    if (d != density) {
        density = d;
        
        // Clear all chunks to regenerate with new density
        for (auto& pair : treeChunks) {
            delete pair.second;
        }
        treeChunks.clear();
        
        // Clear queues
        {
            std::lock_guard<std::mutex> lock(jobMutex);
            while (!jobQueue.empty()) jobQueue.pop();
        }
        {
            std::lock_guard<std::mutex> lock(meshMutex);
            while (!finishedChunks.empty()) finishedChunks.pop();
        }
        
        lastCameraChunk = {INT_MAX, INT_MAX}; // Force regeneration
    }
}

bool TreeManager::IsChunkVisible(const ChunkKey& key, const glm::vec3& cameraPos,
                                const glm::vec3& cameraFront, float fov) {
    float chunkSize = 32.0f;
    glm::vec3 chunkCenter(
        key.x * chunkSize + chunkSize * 0.5f,
        0.0f,
        key.z * chunkSize + chunkSize * 0.5f
    );
    
    glm::vec3 toChunk = glm::normalize(chunkCenter - cameraPos);
    float dot = glm::dot(toChunk, cameraFront);
    
    return dot > -0.2f; // Small negative allows peripheral vision
}

