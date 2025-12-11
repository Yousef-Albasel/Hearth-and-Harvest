#include "Grass.h"
#include "Terrain.h"
#include <cmath>
#include <random>

// ============= GrassChunk =============

GrassChunk::GrassChunk(const PendingGrassMesh& mesh) {
    key = mesh.key;
    
    // Pyramid grass blade: 4 base vertices + 1 peak
    // Base forms a small square at ground, peak is tall and thin
    float baseSize = 0.15f;  // Small base
    float height = 1.0f;     // Will be scaled per instance
    
    float pyramidVertices[] = {
        // Base square (4 vertices)
        // x, y, z, u, v
        -baseSize, 0.0f, -baseSize,  0.0f, 0.0f,  // 0: back-left
         baseSize, 0.0f, -baseSize,  1.0f, 0.0f,  // 1: back-right
         baseSize, 0.0f,  baseSize,  1.0f, 1.0f,  // 2: front-right
        -baseSize, 0.0f,  baseSize,  0.0f, 1.0f,  // 3: front-left
        
        // Peak
         0.0f, height, 0.0f,  0.5f, 1.0f   // 4: top peak
    };
    
    // Indices for 4 triangular faces
    unsigned int pyramidIndices[] = {
        // Side faces (4 triangles forming pyramid)
        0, 1, 4,  // back face
        1, 2, 4,  // right face
        2, 3, 4,  // front face
        3, 0, 4   // left face
    };
    
    va = new VertexArray();
    vb = new VertexBuffer(pyramidVertices, sizeof(pyramidVertices));
    
    VertexBufferLayout layout;
    layout.Push<float>(3); // position (location 0)
    layout.Push<float>(2); // uv (location 1)
    va->AddBuffer(*vb, layout);
    
    ib = new ElementBuffer(pyramidIndices, sizeof(pyramidIndices) / sizeof(unsigned int));
    
    // Create instance data buffer
    if (!mesh.instances.empty()) {
        std::vector<float> instanceData;
        instanceData.reserve(mesh.instances.size() * 5);
        
        for (const auto& inst : mesh.instances) {
            instanceData.push_back(inst.position.x);
            instanceData.push_back(inst.position.y);
            instanceData.push_back(inst.position.z);
            instanceData.push_back(inst.rotation);
            instanceData.push_back(inst.scale);
        }
        
        instanceVB = new VertexBuffer(instanceData.data(), instanceData.size() * sizeof(float));
        
        va->Bind();
        instanceVB->Bind();
        
        // location 2: instance position (vec3)
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
        glVertexAttribDivisor(2, 1);
        
        // location 3: instance rotation (float)
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
        glVertexAttribDivisor(3, 1);
        
        // location 4: instance scale (float)
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(4 * sizeof(float)));
        glVertexAttribDivisor(4, 1);
        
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
    glDrawElementsInstanced(GL_TRIANGLES, 12, GL_UNSIGNED_INT, nullptr, instanceCount);
}

// ============= GrassManager =============

GrassManager::GrassManager() 
    : density(40.0f), renderDistance(8), lastCameraChunk({0, 0}), workerRunning(false) {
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
    
    int grassCount = (int)(density * density);
    
    for (int i = 0; i < grassCount; ++i) {
        float localX = dist(rng) * chunkSize;
        float localZ = dist(rng) * chunkSize;
        
        float worldX = chunkWorldX + localX;
        float worldZ = chunkWorldZ + localZ;
        
        float height = terrain->GetHeightAt(worldX, worldZ);
        
        // Only place grass above water level
        if (height > -19.0f) {
            GrassInstance inst;
            inst.position = glm::vec3(worldX, height, worldZ);
            inst.rotation = dist(rng) * 3.14159f * 2.0f;
            inst.scale = 0.8f + dist(rng) * 0.6f; // 0.8 to 1.4 for more variation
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
    for (int x = -renderDistance; x <= renderDistance; ++x) {
        for (int z = -renderDistance; z <= renderDistance; ++z) {
            ChunkKey key = { currentChunk.x + x, currentChunk.z + z };
            if (grassChunks.find(key) == grassChunks.end()) {
                // Check if already in queue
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