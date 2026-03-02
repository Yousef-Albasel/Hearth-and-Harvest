#include "Tree.h"
#include "Terrain.h"
#include <iostream>
#include <random>
#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>

TreeManager::TreeManager() 
    : density(1.0f), renderDistance(4), workerRunning(false), 
      lastCameraChunk{-9999, -9999}, instanceBuffersInitialized(false),
      needsInstanceBufferUpdate(false) {
    for (int i = 0; i < NUM_TEMPLATES; i++) {
        templates[i] = nullptr;
        instanceVBO[i] = 0;
    }
}

TreeManager::~TreeManager() {
    workerRunning = false;
    jobCV.notify_all();
    if (workerThread.joinable()) {
        workerThread.join();
    }
    
    for (auto& pair : treeChunks) {
        delete pair.second;
    }
    treeChunks.clear();
    
    for (int i = 0; i < NUM_TEMPLATES; i++) {
        if (templates[i]) {
            delete templates[i];
            templates[i] = nullptr;
        }
        if (instanceVBO[i]) {
            glDeleteBuffers(1, &instanceVBO[i]);
        }
    }
}

void TreeManager::GenerateTemplates() {
    std::cout << "Generating " << NUM_TEMPLATES << " diverse tree templates..." << std::endl;
    
    // Different L-system rules for variety (must match NUM_TEMPLATES = 6)
    const char* rules[] = {
        "FTF[+XL][-XL][&XL][^XL]FXL",          // Balanced spreading
        "F[+XL]F[-XL]F[&XL][^XL]TFX",          // Dense, bushy
        "FTF[+XL][--XL]F[&&XL][^^XL]FX",       // Wide angles
        "FT[+XL][-XL]FF[&XL][^XL]FXL",         // Mixed
        "FF[+XL][-XL]FTF[&XL][^XL]",           // Taller
        "FT[+XL]F[-XL][&XL]F[^XL]FXL"          // Alternating
    };
    
    for (int i = 0; i < NUM_TEMPLATES; i++) {
        templates[i] = new LSystemTree();
        templates[i]->Init(glm::vec3(0.0f));
        float baseLength = 2.8f + (i % 3) * 0.8f + (i / 3) * 0.4f;
        float baseRadius = 0.30f + (i % 2) * 0.05f + (i / 2) * 0.03f;
        float angle = 18.0f + (i * 3.5f) + ((i % 2) * 5.0f);
        
        templates[i]->SetAngle(angle);
        templates[i]->SetInitialLength(baseLength);
        templates[i]->SetInitialRadius(baseRadius);
        templates[i]->SetLengthScale(0.82f + (i % 4) * 0.04f);
        templates[i]->SetRadiusScale(0.55f + (i % 3) * 0.03f);
        templates[i]->SetLeafSize(0.8f + (i % 3) * 0.25f + (i / 3) * 0.15f);
        templates[i]->SetAngleRandomness(0.15f + (i % 2) * 0.08f);
        templates[i]->SetLengthRandomness(0.10f + (i % 3) * 0.05f);
        float tropismY = -0.15f - (i % 3) * 0.04f;
        float tropismX = ((i % 2) == 0) ? 0.0f : 0.02f;
        templates[i]->SetTropism(glm::vec3(tropismX, tropismY, 0.0f));
        
        LSystem& ls = templates[i]->GetLSystem();
        ls.SetAxiom("X");
        ls.AddRule('X', rules[i]);
        
        templates[i]->Generate(4);
        
        // Create instance VBO for this template
        glGenBuffers(1, &instanceVBO[i]);
        
        std::cout << "  Template " << i << ": angle=" << angle << ", length=" << baseLength 
                  << ", leaves=" << templates[i]->GetLeafCount() << std::endl;
    }
    
    instanceBuffersInitialized = true;
    std::cout << "Tree templates generated with visual variety." << std::endl;
}

void TreeManager::Init(float dens) {
    density = dens;
    GenerateTemplates();
    
    workerRunning = true;
    workerThread = std::thread(&TreeManager::WorkerThreadFunction, this);
    std::cout << "Tree system initialized with density: " << density << std::endl;
}

void TreeManager::WorkerThreadFunction() {
    while (workerRunning) {
        TreeJob job;
        bool hasJob = false;
        
        {
            std::unique_lock<std::mutex> lock(jobMutex);
            jobCV.wait(lock, [this] { return !jobQueue.empty() || !workerRunning; });
            
            if (!workerRunning && jobQueue.empty()) break;
            
            if (!jobQueue.empty()) {
                job = jobQueue.front();
                jobQueue.pop();
                hasJob = true;
            }
        }
        
        if (hasJob) {
            PendingTreeChunk pending;
            pending.key = job.key;
            GenerateTreesCPU(job.key, job.terrain, pending.instances);
            
            std::lock_guard<std::mutex> lock(meshMutex);
            finishedChunks.push(pending);
        }
    }
}

void TreeManager::GenerateTreesCPU(const ChunkKey& key, Terrain* terrain, std::vector<TreeInstanceData>& instances) {
    const float chunkSize = 32.0f;
    
    // Check if chunk center is in a forest region - only spawn trees in forests
    float chunkCenterX = key.x * chunkSize + chunkSize * 0.5f;
    float chunkCenterZ = key.z * chunkSize + chunkSize * 0.5f;
    
    if (!terrain->IsForestRegion(chunkCenterX, chunkCenterZ)) {
        return;  // Only spawn trees in FOREST regions
    }
    
    std::mt19937 rng(key.x * 73856093 ^ key.z * 19349663);
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    
    float treeDensity = terrain->GetTreeDensity(chunkCenterX, chunkCenterZ);
    if (treeDensity < 0.01f) return;
    
    int treesPerChunk = static_cast<int>(density * treeDensity * 2 + 0.5f);
    
    for (int i = 0; i < treesPerChunk; ++i) {
        float localX = dist(rng) * chunkSize;
        float localZ = dist(rng) * chunkSize;
        float worldX = key.x * chunkSize + localX;
        float worldZ = key.z * chunkSize + localZ;
        
        // Double-check this specific position is in forest (for edge cases)
        if (!terrain->IsForestRegion(worldX, worldZ)) continue;
        
        float height = terrain->GetHeightAt(worldX, worldZ);
        if (height < -15.0f || height > 50.0f) continue;
        
        float noise = terrain->PerlinNoise(worldX * 0.1f + 5000.0f, worldZ * 0.1f + 5000.0f);
        if (noise < 0.0f) continue;
        
        TreeInstanceData inst;
        inst.position = glm::vec3(worldX, height, worldZ);
        inst.rotation = dist(rng) * 360.0f;
        inst.scale = 0.5f + dist(rng) * 0.3f;  // Smaller scale range: 0.5 to 0.8
        inst.templateIndex = static_cast<int>(dist(rng) * NUM_TEMPLATES) % NUM_TEMPLATES;
        
        float treeHeight = 5.0f * inst.scale; 
        float treeRadius = 0.6f * inst.scale;
        inst.aabb.min = inst.position - glm::vec3(treeRadius, 0.0f, treeRadius);
        inst.aabb.max = inst.position + glm::vec3(treeRadius, treeHeight, treeRadius);
        
        instances.push_back(inst);
    }
}


void TreeManager::Update(const glm::vec3& cameraPos, Terrain* terrain) {
    const float chunkSize = 32.0f;
    ChunkKey currentChunk = {
        static_cast<int>(std::floor(cameraPos.x / chunkSize)),
        static_cast<int>(std::floor(cameraPos.z / chunkSize))
    };
    
    // Process finished chunks
    {
        std::lock_guard<std::mutex> lock(meshMutex);
        while (!finishedChunks.empty()) {
            PendingTreeChunk pending = finishedChunks.front();
            finishedChunks.pop();
            
            if (treeChunks.find(pending.key) == treeChunks.end() && !pending.instances.empty()) {
                treeChunks[pending.key] = new TreeChunk(pending);
                needsInstanceBufferUpdate = true;
            }
        }
    }
    
    if (currentChunk == lastCameraChunk && !needsInstanceBufferUpdate) return;
    
    bool chunksChanged = (currentChunk != lastCameraChunk);
    lastCameraChunk = currentChunk;
    
    // Remove distant chunks
    if (chunksChanged) {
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
            needsInstanceBufferUpdate = true;
        }
    }
    
    // Region bounds check
    float regionSize = chunkSize * 8;
    
    // Add new chunks
    if (chunksChanged) {
        for (int x = -renderDistance; x <= renderDistance; ++x) {
            for (int z = -renderDistance; z <= renderDistance; ++z) {
                ChunkKey key = { currentChunk.x + x, currentChunk.z + z };
                
                float chunkCenterX = key.x * chunkSize + chunkSize * 0.5f;
                float chunkCenterZ = key.z * chunkSize + chunkSize * 0.5f;
                int regX = static_cast<int>(std::floor(chunkCenterX / regionSize));
                int regZ = static_cast<int>(std::floor(chunkCenterZ / regionSize));
                if (std::abs(regX) > 1 || std::abs(regZ) > 1) continue;
                
                if (treeChunks.find(key) == treeChunks.end()) {
                    std::lock_guard<std::mutex> lock(jobMutex);
                    jobQueue.push({ key, terrain });
                    jobCV.notify_one();
                }
            }
        }
    }
    
    // Update instance buffers if needed
    if (needsInstanceBufferUpdate) {
        UpdateInstanceBuffers();
        needsInstanceBufferUpdate = false;
    }
}

void TreeManager::UpdateInstanceBuffers() {
    // Clear previous transforms
    for (int i = 0; i < NUM_TEMPLATES; i++) {
        instanceTransforms[i].clear();
    }
    
    // Collect all instances grouped by template
    for (auto& pair : treeChunks) {
        for (auto& inst : pair.second->instances) {
            glm::mat4 model = glm::mat4(1.0f);
            model = glm::translate(model, inst.position);
            model = glm::rotate(model, glm::radians(inst.rotation), glm::vec3(0, 1, 0));
            model = glm::scale(model, glm::vec3(inst.scale));
            
            instanceTransforms[inst.templateIndex].push_back(model);
        }
    }
    
    // Upload to GPU
    for (int i = 0; i < NUM_TEMPLATES; i++) {
        if (!instanceTransforms[i].empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, instanceVBO[i]);
            glBufferData(GL_ARRAY_BUFFER, 
                        instanceTransforms[i].size() * sizeof(glm::mat4),
                        instanceTransforms[i].data(), GL_DYNAMIC_DRAW);
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void TreeManager::SetupInstanceAttribute(LSystemTree* tree, GLuint vbo) {
    // This sets up the instance matrix attribute for the tree's VAOs
    // mat4 takes 4 attribute slots
    
    // Setup for branch VAO (locations 3, 4, 5, 6)
    GLuint branchVAO = tree->GetBranchVAO();
    glBindVertexArray(branchVAO);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    
    for (int i = 0; i < 4; i++) {
        glVertexAttribPointer(3 + i, 4, GL_FLOAT, GL_FALSE, sizeof(glm::mat4), 
                             (void*)(i * sizeof(glm::vec4)));
        glEnableVertexAttribArray(3 + i);
        glVertexAttribDivisor(3 + i, 1);
    }
    
    glBindVertexArray(0);
    
    // Setup for leaf VAO (locations 7, 8, 9, 10 - after leaf instance data)
    GLuint leafVAO = tree->GetLeafVAO();
    glBindVertexArray(leafVAO);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    
    for (int i = 0; i < 4; i++) {
        glVertexAttribPointer(7 + i, 4, GL_FLOAT, GL_FALSE, sizeof(glm::mat4), 
                             (void*)(i * sizeof(glm::vec4)));
        glEnableVertexAttribArray(7 + i);
        glVertexAttribDivisor(7 + i, 1);
    }
    
    glBindVertexArray(0);
}

void TreeManager::Render(Shader& branchShader, Shader& leafShader, const glm::mat4& view, const glm::mat4& projection, const glm::vec3& cameraPos, float time, const glm::mat4& lightSpaceMatrix) {
    if (!instanceBuffersInitialized) return;
    
    // Bind shadow map texture (assumes it's bound to unit 1 by Renderer)
    
    branchShader.Bind();
    branchShader.SetUniformMat4f("u_View", view);
    branchShader.SetUniformMat4f("u_Projection", projection);
    branchShader.SetUniform3f("u_LightDir", 0.5f, 0.8f, -0.5f);
    branchShader.SetUniform3f("u_CameraPos", cameraPos.x, cameraPos.y, cameraPos.z);
    branchShader.SetUniform1f("u_Time", time);
    branchShader.SetUniformMat4f("u_LightSpaceMatrix", lightSpaceMatrix);
    branchShader.SetUniform1i("u_ShadowMap", 1);
    
    // Render each template's instances
    for (int i = 0; i < NUM_TEMPLATES; i++) {
        if (instanceTransforms[i].empty() || !templates[i]) continue;
        
        // Set up instance attribute for this template
        SetupInstanceAttribute(templates[i], instanceVBO[i]);
        
        // Render branches instanced
        templates[i]->RenderInstanced(branchShader, view, projection, instanceTransforms[i].size());
    }
    
    // Render leaves - need to render for each tree instance with proper transform
    leafShader.Bind();
    leafShader.SetUniformMat4f("u_View", view);
    leafShader.SetUniformMat4f("u_Projection", projection);
    leafShader.SetUniform3f("u_LightDir", 0.5f, 0.8f, -0.5f);
    leafShader.SetUniform3f("u_CameraPos", cameraPos.x, cameraPos.y, cameraPos.z);
    leafShader.SetUniform1f("u_Time", time);
    leafShader.SetUniformMat4f("u_LightSpaceMatrix", lightSpaceMatrix);
    leafShader.SetUniform1i("u_ShadowMap", 1);
    leafShader.SetUniform1i("u_UseInstancing", 0);  // Disable tree instancing, we'll set model matrix per tree
    
    for (int i = 0; i < NUM_TEMPLATES; i++) {
        if (instanceTransforms[i].empty() || !templates[i]) continue;
        
        // For each tree using this template, render its leaves with proper transform
        for (size_t j = 0; j < instanceTransforms[i].size(); j++) {
            leafShader.SetUniformMat4f("u_Model", instanceTransforms[i][j]);
            templates[i]->RenderLeaves(leafShader, view, projection);
        }
    }
}


std::vector<TreeInstanceData*> TreeManager::GetTreesNear(const glm::vec3& position, float radius) {
    std::vector<TreeInstanceData*> result;
    float radiusSq = radius * radius;
    
    for (auto& pair : treeChunks) {
        for (auto& inst : pair.second->instances) {
            float distSq = glm::dot(inst.position - position, inst.position - position);
            if (distSq <= radiusSq) {
                result.push_back(&inst);
            }
        }
    }
    return result;
}

TreeInstanceData* TreeManager::CheckCollision(const AABB& testAABB) {
    for (auto& pair : treeChunks) {
        for (auto& inst : pair.second->instances) {
            if (CheckAABBCollision(testAABB, inst.aabb)) {
                return &inst;
            }
        }
    }
    return nullptr;
}

void TreeManager::SetDensity(float d) {
    density = d;
}

void TreeManager::SetLeafDensity(float d) {
    for (int i = 0; i < NUM_TEMPLATES; i++) {
        if (templates[i]) {
            templates[i]->SetLeafDensity(d);
        }
    }
    RegenerateTemplates();
}

void TreeManager::RegenerateTemplates() {
    for (int i = 0; i < NUM_TEMPLATES; i++) {
        if (templates[i]) {
            templates[i]->Generate(4);
        }
    }
    needsInstanceBufferUpdate = true;
}

void TreeManager::RenderShadow(Shader& shadowShader, const glm::mat4& lightSpaceMatrix) {
    if (!instanceBuffersInitialized) return;
    
    shadowShader.Bind();
    shadowShader.SetUniformMat4f("u_LightSpaceMatrix", lightSpaceMatrix);
    shadowShader.SetUniform1i("u_UseInstancing", 1);  // Trees use instancing
    
    // Render each template's branch instances for shadow
    for (int i = 0; i < NUM_TEMPLATES; i++) {
        if (instanceTransforms[i].empty() || !templates[i]) continue;
        
        // Set up instance attribute for this template
        SetupInstanceAttribute(templates[i], instanceVBO[i]);
        
        // Render branches to shadow map
        templates[i]->RenderInstanced(shadowShader, glm::mat4(1.0f), glm::mat4(1.0f), instanceTransforms[i].size());
    }
}
