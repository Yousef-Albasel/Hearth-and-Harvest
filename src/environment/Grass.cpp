#include "Grass.h"
#include "Terrain.h"
#include <cmath>
#include <random>

// ============= GrassChunk =============

GrassChunk::GrassChunk(const PendingGrassMesh& mesh) {
    key = mesh.key;

    // Grass Blade Geometry
    // A segmented strip (3 segments) tapering to a tip.
    // Includes a slight curve in Z so it isn't perfectly straight.
    
// Grass Blade Geometry - CROSS SHAPE with V-SHAPED RIDGE
float w = 0.08f;  // Half width at base
float h = 1.0f;   // Total height
float ridge = 0.12f; // Ridge height (how much it peaks)

// x, y, z, u, v
float bladeVertices[] = {
    // FIRST STRIP (along X axis) - now split into LEFT and RIGHT with center ridge
    // LEFT SIDE
    -w,        0.0f,     0.0f,         0.0f, 0.0f,  // 0
     0.0f,     0.0f,     ridge,        0.5f, 0.0f,  // 1 - center ridge
    -w * 0.7f, h * 0.33f, 0.05f,       0.0f, 0.33f, // 2
     0.0f,     h * 0.33f, 0.05f + ridge * 0.8f, 0.5f, 0.33f, // 3
    -w * 0.4f, h * 0.66f, 0.1f,        0.0f, 0.66f, // 4
     0.0f,     h * 0.66f, 0.1f + ridge * 0.5f,  0.5f, 0.66f, // 5
     0.0f,     h,        0.2f,         0.5f, 1.0f,  // 6
    
    // RIGHT SIDE
     0.0f,     0.0f,     ridge,        0.5f, 0.0f,  // 7
     w,        0.0f,     0.0f,         1.0f, 0.0f,  // 8
     0.0f,     h * 0.33f, 0.05f + ridge * 0.8f, 0.5f, 0.33f, // 9
     w * 0.7f, h * 0.33f, 0.05f,       1.0f, 0.33f, // 10
     0.0f,     h * 0.66f, 0.1f + ridge * 0.5f,  0.5f, 0.66f, // 11
     w * 0.4f, h * 0.66f, 0.1f,        1.0f, 0.66f, // 12
     0.0f,     h,        0.2f,         0.5f, 1.0f,  // 13
    
    // SECOND STRIP (along Z axis) - LEFT and RIGHT with ridge
    // LEFT SIDE
     0.0f,    0.0f,     -w,            0.0f, 0.0f,  // 14
     ridge,   0.0f,      0.0f,         0.5f, 0.0f,  // 15
     0.0f,    h * 0.33f, -w * 0.7f + 0.05f, 0.0f, 0.33f, // 16
     ridge * 0.8f, h * 0.33f, 0.05f,   0.5f, 0.33f, // 17
     0.0f,    h * 0.66f, -w * 0.4f + 0.1f,  0.0f, 0.66f, // 18
     ridge * 0.5f, h * 0.66f, 0.1f,    0.5f, 0.66f, // 19
     0.0f,    h,         0.2f,         0.5f, 1.0f,  // 20
    
    // RIGHT SIDE
     ridge,   0.0f,      0.0f,         0.5f, 0.0f,  // 21
     0.0f,    0.0f,      w,            1.0f, 0.0f,  // 22
     ridge * 0.8f, h * 0.33f, 0.05f,   0.5f, 0.33f, // 23
     0.0f,    h * 0.33f,  w * 0.7f + 0.05f, 1.0f, 0.33f, // 24
     ridge * 0.5f, h * 0.66f, 0.1f,    0.5f, 0.66f, // 25
     0.0f,    h * 0.66f,  w * 0.4f + 0.1f,  1.0f, 0.66f, // 26
     0.0f,    h,         0.2f,         0.5f, 1.0f   // 27
};

unsigned int bladeIndices[] = {
    // First strip - left half
    0, 1, 2,    1, 3, 2,
    2, 3, 4,    3, 5, 4,
    4, 5, 6,
    
    // First strip - right half
    7, 8, 9,    8, 10, 9,
    9, 10, 11,  10, 12, 11,
    11, 12, 13,
    
    // Second strip - left half
    14, 15, 16,  15, 17, 16,
    16, 17, 18,  17, 19, 18,
    18, 19, 20,
    
    // Second strip - right half
    21, 22, 23,  22, 24, 23,
    23, 24, 25,  24, 26, 25,
    25, 26, 27
};
    va = new VertexArray();
    vb = new VertexBuffer(bladeVertices, sizeof(bladeVertices));

    VertexBufferLayout layout;
    layout.Push<float>(3); // position
    layout.Push<float>(2); // uv
    va->AddBuffer(*vb, layout);

    // Number of indices changed from 12 to 15
    ib = new ElementBuffer(bladeIndices, sizeof(bladeIndices) / sizeof(unsigned int)); // Now 60 indices

    // --- Instance Data Setup ---
    if (!mesh.instances.empty()) {
        std::vector<float> instanceData;
        instanceData.reserve(mesh.instances.size() * 8);

        for (const auto& inst : mesh.instances) {
            instanceData.push_back(inst.position.x);
            instanceData.push_back(inst.position.y);
            instanceData.push_back(inst.position.z);
            instanceData.push_back(inst.rotation);
            instanceData.push_back(inst.scale);
            instanceData.push_back(inst.groundColor.x);
            instanceData.push_back(inst.groundColor.y);
            instanceData.push_back(inst.groundColor.z);
        }

        instanceVB = new VertexBuffer(instanceData.data(), instanceData.size() * sizeof(float));

        va->Bind();
        instanceVB->Bind();

        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
        glVertexAttribDivisor(2, 1);

        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
        glVertexAttribDivisor(3, 1);

        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(4 * sizeof(float)));
        glVertexAttribDivisor(4, 1);

        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(5 * sizeof(float)));
        glVertexAttribDivisor(5, 1);

        instanceCount = mesh.instances.size();
    } else {
        instanceVB = nullptr;
        instanceCount = 0;
    }
}

GrassChunk::~GrassChunk() {
    delete va;
    delete vb;
    delete ib;
    if (instanceVB) delete instanceVB;
}

void GrassChunk::Render(Shader& shader) {
    if (instanceCount == 0) return;
    
    va->Bind();
    ib->Bind();
    glDrawElementsInstanced(GL_TRIANGLES, 60, GL_UNSIGNED_INT, nullptr, instanceCount);
}

// ============= GrassManager =============

GrassManager::GrassManager() 
    : density(100.0f), renderDistance(8), lastCameraChunk({0, 0}), workerRunning(false) {
}

GrassManager::~GrassManager() {
    // Signal worker thread to stop
    workerRunning = false;
    jobCV.notify_all();
    
    // Wait for worker thread to finish
    if (workerThread.joinable()) {
        workerThread.join();
    }
    
    // Clean up chunks
    for (auto& pair : grassChunks) {
        delete pair.second;
    }
    grassChunks.clear();
}

void GrassManager::Init(float d) {
    density = d;
    
    // Start worker thread
    workerRunning = true;
    workerThread = std::thread(&GrassManager::WorkerThreadFunction, this);
    
    std::cout << "Grass system initialized with density: " << density << std::endl;
}

void GrassManager::WorkerThreadFunction() {
    while (workerRunning) {
        GrassJob job;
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
            PendingGrassMesh mesh;
            mesh.key = job.key;
            
            // CPU heavy work (outside of lock)
            GenerateGrassInstancesCPU(job.key, job.terrain, mesh.instances);
            
            // Send to main thread
            {
                std::lock_guard<std::mutex> lock(meshMutex);
                finishedMeshes.push(mesh);
            }
        }
    }
}

void GrassManager::GenerateGrassInstancesCPU(const ChunkKey& key, Terrain* terrain, 
                                             std::vector<GrassInstance>& instances) {
    std::mt19937 rng(key.x * 374761393 + key.z * 668265263);
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    
    float chunkSize = 32.0f;
    float chunkWorldX = key.x * chunkSize;
    float chunkWorldZ = key.z * chunkSize;
    
    int grassCount = (int)(density * density * 3); // Sample more, filter more
    
    for (int i = 0; i < grassCount; ++i) {
        float localX = dist(rng) * chunkSize;
        float localZ = dist(rng) * chunkSize;
        
        float worldX = chunkWorldX + localX;
        float worldZ = chunkWorldZ + localZ;
        
        // MULTI-LAYER NOISE SAMPLING
        float vegDensity = terrain->GetVegetationDensity(worldX, worldZ);
        float grassDensity = terrain->GetGrassDensity(worldX, worldZ);
        float vegType = terrain->GetVegetationType(worldX, worldZ);
        
        // Combined probability - grass appears MORE than trees
        float grassProbability = vegDensity * grassDensity;
        
        // More lenient threshold for grass
        if (dist(rng) > grassProbability * 3.0f - 0.3f) {
            continue; // Skip this grass blade
        }
        
        float height = terrain->GetHeightAt(worldX, worldZ);
        
        // Skip grass on mountains
        if (terrain->IsMountainRegion(worldX, worldZ)) {
            continue;
        }
        
        // Only place grass above water
        if (height > -19.0f && height < 30.0f) {
            GrassInstance inst;
            inst.position = glm::vec3(worldX, height, worldZ);
            inst.rotation = dist(rng) * 3.14159f * 2.0f;
            
            float baseScale = 0.4f + vegDensity * 0.6f;
            inst.scale = baseScale + (dist(rng) - 0.5f) * 0.6f;
            
            inst.groundColor = terrain->GetTerrainColor(height, worldX, worldZ);
            
            instances.push_back(inst);
        }
    }
}
void GrassManager::SetDensity(float d) {
    if (d != density) {
        density = d;
        
        // Clear all chunks to regenerate with new density
        for (auto& pair : grassChunks) {
            delete pair.second;
        }
        grassChunks.clear();
        
        // Clear job queue
        {
            std::lock_guard<std::mutex> lock(jobMutex);
            while (!jobQueue.empty()) jobQueue.pop();
        }
        
        // Clear finished meshes
        {
            std::lock_guard<std::mutex> lock(meshMutex);
            while (!finishedMeshes.empty()) finishedMeshes.pop();
        }
        
        lastCameraChunk = {INT_MAX, INT_MAX}; // Force regeneration
    }
}

void GrassManager::Update(const glm::vec3& cameraPos, Terrain* terrain) {
    if (!terrain) return;
    
    // Process finished meshes on main thread (OpenGL calls must be on main thread)
    {
        std::lock_guard<std::mutex> lock(meshMutex);
        while (!finishedMeshes.empty()) {
            PendingGrassMesh mesh = finishedMeshes.front();
            finishedMeshes.pop();
            
            if (!mesh.instances.empty()) {
                grassChunks[mesh.key] = new GrassChunk(mesh);
            }
        }
    }
    
    ChunkKey currentChunk = terrain->WorldToChunkKey(cameraPos.x, cameraPos.z);
    
    if (currentChunk == lastCameraChunk) return;
    lastCameraChunk = currentChunk;
    
    // Remove distant chunks
    std::vector<ChunkKey> toRemove;
    for (auto& pair : grassChunks) {
        int dx = std::abs(pair.first.x - currentChunk.x);
        int dz = std::abs(pair.first.z - currentChunk.z);
        if (dx > renderDistance || dz > renderDistance) {
            toRemove.push_back(pair.first);
        }
    }
    
    for (const auto& key : toRemove) {
        delete grassChunks[key];
        grassChunks.erase(key);
    }
    
    // Add new chunks (job queue for worker thread)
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
            
            if (grassChunks.find(key) == grassChunks.end()) {
                bool alreadyQueued = false;
                {
                    std::lock_guard<std::mutex> lock(jobMutex);
                    std::queue<GrassJob> tempQueue = jobQueue;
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

void GrassManager::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection, float time) {
    if (grassChunks.empty()) return;
    
    shader.Bind();
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    shader.SetUniform1f("time", time);
    
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE); // Show both sides of pyramid
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    
    for (auto& pair : grassChunks) {
        pair.second->Render(shader);
    }
    
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}