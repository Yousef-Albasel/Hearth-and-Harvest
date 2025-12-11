#include "Terrain.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <algorithm>
#include <vector>

// Permutation table
static const int p[512] = {
    151,160,137,91,90,15,131,13,201,95,96,53,194,233,7,225,140,36,103,30,69,142,
    8,99,37,240,21,10,23,190,6,148,247,120,234,75,0,26,197,62,94,252,219,203,117,
    35,11,32,57,177,33,88,237,149,56,87,174,20,125,136,171,168,68,175,74,165,71,
    134,139,48,27,166,77,146,158,231,83,111,229,122,60,211,133,230,220,105,92,41,
    55,46,245,40,244,102,143,54,65,25,63,161,1,216,80,73,209,76,132,187,208,89,
    18,169,200,196,135,130,116,188,159,86,164,100,109,198,173,186,3,64,52,217,226,
    250,124,123,5,202,38,147,118,126,255,82,85,212,207,206,59,227,47,16,58,17,182,
    189,28,42,223,183,170,213,119,248,152,2,44,154,163,70,221,153,101,155,167,43,
    172,9,129,22,39,253,19,98,108,110,79,113,224,232,178,185,112,104,218,246,97,
    228,251,34,242,193,238,210,144,12,191,179,162,241,81,51,145,235,249,14,239,
    107,49,192,214,31,181,199,106,157,184,84,204,176,115,121,50,45,127,4,150,254,
    138,236,205,93,222,114,67,29,24,72,243,141,128,195,78,66,215,61,156,180,
    // Duplicate 
    151,160,137,91,90,15,131,13,201,95,96,53,194,233,7,225,140,36,103,30,69,142,
    8,99,37,240,21,10,23,190,6,148,247,120,234,75,0,26,197,62,94,252,219,203,117,
    35,11,32,57,177,33,88,237,149,56,87,174,20,125,136,171,168,68,175,74,165,71,
    134,139,48,27,166,77,146,158,231,83,111,229,122,60,211,133,230,220,105,92,41,
    55,46,245,40,244,102,143,54,65,25,63,161,1,216,80,73,209,76,132,187,208,89,
    18,169,200,196,135,130,116,188,159,86,164,100,109,198,173,186,3,64,52,217,226,
    250,124,123,5,202,38,147,118,126,255,82,85,212,207,206,59,227,47,16,58,17,182,
    189,28,42,223,183,170,213,119,248,152,2,44,154,163,70,221,153,101,155,167,43,
    172,9,129,22,39,253,19,98,108,110,79,113,224,232,178,185,112,104,218,246,97,
    228,251,34,242,193,238,210,144,12,191,179,162,241,81,51,145,235,249,14,239,
    107,49,192,214,31,181,199,106,157,184,84,204,176,115,121,50,45,127,4,150,254,
    138,236,205,93,222,114,67,29,24,72,243,141,128,195,78,66,215,61,156,180
};

// ============= TerrainChunk =============

TerrainChunk::TerrainChunk(const PendingMesh& mesh)
{
    key = mesh.key;

    va = new VertexArray();
    vb = new VertexBuffer(mesh.vertices.data(), mesh.vertices.size() * sizeof(float));

    VertexBufferLayout layout;
    layout.Push<float>(3); // pos
    layout.Push<float>(3); // normal
    layout.Push<float>(3); // color
    va->AddBuffer(*vb, layout);

    ib = new ElementBuffer(mesh.indices.data(), mesh.indices.size() * sizeof(unsigned int));
    indexCount = mesh.indices.size();
}

TerrainChunk::~TerrainChunk() {
    delete va;
    delete vb;
    delete ib;
}

void TerrainChunk::Render(Shader& shader) {
    if (va) {
        va->Bind();
        ib->Bind();
        shader.SetUniformMat4f("model", glm::mat4(1.0f));
        glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
    }
}

// ============= Terrain Manager =============

Terrain::Terrain() 
    : chunkSize(32.0f), chunkResolution(33), renderDistance(8), workerRunning(false)
{
}

Terrain::~Terrain() {
    // Signal worker thread to stop
    workerRunning = false;
    jobCV.notify_all();
    
    // Wait for worker thread to finish
    if (workerThread.joinable()) {
        workerThread.join();
    }
    
    // Clean up chunks
    for (auto& pair : chunks) {
        delete pair.second;
    }
    chunks.clear();
}

void Terrain::Init(float chunkWorldSize, int resolution) {
    chunkSize = chunkWorldSize;
    chunkResolution = resolution;
    
    // Start worker thread
    workerRunning = true;
    workerThread = std::thread(&Terrain::WorkerThreadFunction, this);
}

void Terrain::WorkerThreadFunction() {
    while (workerRunning) {
        ChunkKey job;
        bool hasJob = false;
        
        {
            std::unique_lock<std::mutex> lock(jobMutex);
            // Wait until there's a job or we need to stop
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
            PendingMesh mesh;
            mesh.key = job;
            
            // CPU heavy work (outside of lock)
            BuildMeshCPU(job, mesh.vertices, mesh.indices);
            
            // Send to main thread
            {
                std::lock_guard<std::mutex> lock(meshMutex);
                finishedMeshes.push(mesh);
            }
        }
    }
}

void Terrain::BuildMeshCPU(ChunkKey key,
                           std::vector<float>& vertices,
                           std::vector<unsigned int>& indices)
{
    float step = chunkSize / (float)(chunkResolution - 1);

    for (int z = 0; z < chunkResolution; ++z)
    {
        for (int x = 0; x < chunkResolution; ++x)
        {
            float worldX = (key.x * chunkSize) + (x * step);
            float worldZ = (key.z * chunkSize) + (z * step);

            float height = GetNoiseHeight(worldX, worldZ);

            float hL = GetNoiseHeight(worldX - 1, worldZ);
            float hR = GetNoiseHeight(worldX + 1, worldZ);
            float hD = GetNoiseHeight(worldX, worldZ - 1);
            float hU = GetNoiseHeight(worldX, worldZ + 1);

            glm::vec3 normal = glm::normalize(glm::vec3(hL - hR, 2.0f, hD - hU));
            glm::vec3 color = GetTerrainColor(height);

            vertices.push_back(worldX);
            vertices.push_back(height);
            vertices.push_back(worldZ);

            vertices.push_back(normal.x);
            vertices.push_back(normal.y);
            vertices.push_back(normal.z);

            vertices.push_back(color.x);
            vertices.push_back(color.y);
            vertices.push_back(color.z);
        }
    }

    for (int z = 0; z < chunkResolution - 1; ++z)
    {
        for (int x = 0; x < chunkResolution - 1; ++x)
        {
            int topLeft = z * chunkResolution + x;
            int topRight = topLeft + 1;
            int bottomLeft = (z + 1) * chunkResolution + x;
            int bottomRight = bottomLeft + 1;

            indices.push_back(topLeft);
            indices.push_back(bottomLeft);
            indices.push_back(topRight);

            indices.push_back(topRight);
            indices.push_back(bottomLeft);
            indices.push_back(bottomRight);
        }
    }
}

void Terrain::Update(const glm::vec3& cameraPosition, float deltaTime) {
    UpdateChunks(cameraPosition);
    
    // Process finished meshes on main thread (OpenGL calls must be on main thread)
    {
        std::lock_guard<std::mutex> lock(meshMutex);
        while (!finishedMeshes.empty())
        {
            PendingMesh mesh = finishedMeshes.front();
            finishedMeshes.pop();

            chunks[mesh.key] = new TerrainChunk(mesh);
        }
    }
}

void Terrain::UpdateChunks(const glm::vec3& cameraPosition) {
    ChunkKey currentChunk = WorldToChunkKey(cameraPosition.x, cameraPosition.z);

    if (currentChunk == lastCameraChunk) return;
    lastCameraChunk = currentChunk;

    // 1. Identify chunks to remove
    std::vector<ChunkKey> toRemove;
    for (auto& pair : chunks) {
        int dx = std::abs(pair.first.x - currentChunk.x);
        int dz = std::abs(pair.first.z - currentChunk.z);
        if (dx > renderDistance || dz > renderDistance) {
            toRemove.push_back(pair.first);
        }
    }

    // 2. Remove them
    for (const auto& key : toRemove) {
        delete chunks[key];
        chunks.erase(key);
    }

    // 3. Add new chunks
    for (int x = -renderDistance; x <= renderDistance; ++x) {
        for (int z = -renderDistance; z <= renderDistance; ++z) {
            ChunkKey key = { currentChunk.x + x, currentChunk.z + z };
            if (chunks.find(key) == chunks.end()) {
                {
                    std::lock_guard<std::mutex> lock(jobMutex);
                    jobQueue.push(key);
                }
                jobCV.notify_one(); // Wake up worker thread
            }
        }
    }
}

void Terrain::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection) {
    shader.Bind();
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE); 

    for (auto& pair : chunks) {
        pair.second->Render(shader);
    }
}

float Terrain::GetNoiseHeight(float x, float z) const {
    // Base terrain
    float baseHeight = 0.0f;
    float freq = noiseScale;
    float amp = noiseAmplitude;

    for (int i = 0; i < 1; ++i) {
        baseHeight += PerlinNoise(x * freq, z * freq) * amp;
        freq *= 2.0f;
        amp *= 0.5f;
    }

    // Hill mask
    float hillMask = PerlinNoise(x * hillScale, z * hillScale);
    hillMask = (hillMask + 1.0f) * 0.5f;
    hillMask = std::pow(hillMask, hillSharpness);

    // Hill detail
    float hillDetail = 0.0f;
    float hillFreq = noiseScale * 0.5f;
    float hillAmp = hillIntensity;
    
    for (int i = 0; i < 2; ++i) {
        hillDetail += PerlinNoise(x * hillFreq + 1000.0f, z * hillFreq + 1000.0f) * hillAmp;
        hillFreq *= 2.0f;
        hillAmp *= 0.5f;
    }

    // Valley/lake mask
    float valleyMask = PerlinNoise(x * hillScale * 0.8f + 5000.0f, z * hillScale * 0.8f + 5000.0f);
    valleyMask = (valleyMask + 1.0f) * 0.5f;
    valleyMask = 1.0f - std::pow(valleyMask, 1.5f);
    
    float finalHeight = baseHeight + (hillDetail * hillMask) - (valleyMask * hillIntensity * 0.6f);
    
    return finalHeight;
}

glm::vec3 Terrain::GetTerrainColor(float height) const {
    glm::vec3 sandColor(0.9f, 0.85f, 0.5f);
    glm::vec3 waterColor = sandColor;
    glm::vec3 grassColor(0.95f, 0.88f, 0.6f);

    if (height < waterLevel) {
        return waterColor;
    }
    else if (height < waterLevel + sandBlendRange) {
        float t = (height - waterLevel) / sandBlendRange;
        t = std::clamp(t, 0.0f, 1.0f);
        
        if (t < 0.5f) {
            float blend = t * 2.0f;
            return waterColor * (1.0f - blend) + sandColor * blend;
        }
        else {
            float blend = (t - 0.5f) * 2.0f;
            return sandColor * (1.0f - blend) + grassColor * blend;
        }
    }
    else {
        return grassColor;
    }
}

void Terrain::SetHillParams(float scale, float intensity, float sharpness) {
    hillScale = scale;
    hillIntensity = intensity;
    hillSharpness = sharpness;
}

float Terrain::GetHeightAt(float worldX, float worldZ) const {
    return GetNoiseHeight(worldX, worldZ);
}

ChunkKey Terrain::WorldToChunkKey(float worldX, float worldZ) const {
    return {
        (int)std::floor(worldX / chunkSize),
        (int)std::floor(worldZ / chunkSize)
    };
}

// ============= Perlin Noise Math =============

float Terrain::PerlinNoise(float x, float z) const {
    int X = (int)std::floor(x) & 255;
    int Z = (int)std::floor(z) & 255;
    x -= std::floor(x);
    z -= std::floor(z);
    float u = Fade(x);
    float v = Fade(z);
    int A = p[X] + Z;
    int B = p[X + 1] + Z;
    return Lerp(v, Lerp(u, Grad(p[A], x, z), Grad(p[B], x - 1, z)),
                   Lerp(u, Grad(p[A + 1], x, z - 1), Grad(p[B + 1], x - 1, z - 1)));
}

float Terrain::Fade(float t) const { return t * t * t * (t * (t * 6 - 15) + 10); }
float Terrain::Lerp(float t, float a, float b) const { return a + t * (b - a); }
float Terrain::Grad(int hash, float x, float z) const {
    int h = hash & 15;
    float u = h < 8 ? x : z;
    float v = h < 4 ? z : h == 12 || h == 14 ? x : 0;
    return ((h & 1) == 0 ? u : -u) + ((h & 2) == 0 ? v : -v);
}