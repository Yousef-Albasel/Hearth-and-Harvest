#include "Terrain.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <algorithm>
#include <vector>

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

TerrainChunk::TerrainChunk(const PendingMesh& mesh) {
    key = mesh.key;
    va = new VertexArray();
    vb = new VertexBuffer(mesh.vertices.data(), mesh.vertices.size() * sizeof(float));
    VertexBufferLayout layout;
    layout.Push<float>(3);
    layout.Push<float>(3);
    layout.Push<float>(3);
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

Terrain::Terrain() 
    : chunkSize(32.0f), chunkResolution(33), renderDistance(8), workerRunning(false)
{
}

Terrain::~Terrain() {
    workerRunning = false;
    jobCV.notify_all();
    if (workerThread.joinable()) {
        workerThread.join();
    }
    for (auto& pair : chunks) {
        delete pair.second;
    }
    chunks.clear();
}

void Terrain::Init(float chunkWorldSize, int resolution) {
    chunkSize = chunkWorldSize;
    chunkResolution = resolution;
    workerRunning = true;
    workerThread = std::thread(&Terrain::WorkerThreadFunction, this);
}

void Terrain::WorkerThreadFunction() {
    while (workerRunning) {
        ChunkKey job;
        bool hasJob = false;
        {
            std::unique_lock<std::mutex> lock(jobMutex);
            jobCV.wait(lock, [this] { return !jobQueue.empty() || !workerRunning; });
            if (!workerRunning) break;
            if (!jobQueue.empty()) {
                job = jobQueue.front();
                jobQueue.pop();
                hasJob = true;
            }
        }
        if (hasJob) {
            PendingMesh mesh;
            mesh.key = job;
            BuildMeshCPU(job, mesh.vertices, mesh.indices);
            {
                std::lock_guard<std::mutex> lock(meshMutex);
                finishedMeshes.push(mesh);
            }
        }
    }
}

void Terrain::BuildMeshCPU(ChunkKey key, std::vector<float>& vertices, std::vector<unsigned int>& indices) {
    float step = chunkSize / (float)(chunkResolution - 1);
    for (int z = 0; z < chunkResolution; ++z) {
        for (int x = 0; x < chunkResolution; ++x) {
            float worldX = (key.x * chunkSize) + (x * step);
            float worldZ = (key.z * chunkSize) + (z * step);
            float height = GetNoiseHeight(worldX, worldZ);
            float hL = GetNoiseHeight(worldX - 1, worldZ);
            float hR = GetNoiseHeight(worldX + 1, worldZ);
            float hD = GetNoiseHeight(worldX, worldZ - 1);
            float hU = GetNoiseHeight(worldX, worldZ + 1);
            glm::vec3 normal = glm::normalize(glm::vec3(hL - hR, 2.0f, hD - hU));
            glm::vec3 color = GetTerrainColor(height, worldX, worldZ);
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
    for (int z = 0; z < chunkResolution - 1; ++z) {
        for (int x = 0; x < chunkResolution - 1; ++x) {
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
    {
        std::lock_guard<std::mutex> lock(meshMutex);
        while (!finishedMeshes.empty()) {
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
    
    std::vector<ChunkKey> toRemove;
    for (auto& pair : chunks) {
        int dx = std::abs(pair.first.x - currentChunk.x);
        int dz = std::abs(pair.first.z - currentChunk.z);
        if (dx > renderDistance || dz > renderDistance) {
            toRemove.push_back(pair.first);
        }
    }
    for (const auto& key : toRemove) {
        delete chunks[key];
        chunks.erase(key);
    }
    
    float regionSize = chunkSize * chunksPerRegion;
    for (int x = -renderDistance; x <= renderDistance; ++x) {
        for (int z = -renderDistance; z <= renderDistance; ++z) {
            ChunkKey key = { currentChunk.x + x, currentChunk.z + z };
            float chunkCenterX = key.x * chunkSize + chunkSize * 0.5f;
            float chunkCenterZ = key.z * chunkSize + chunkSize * 0.5f;
            RegionKey rk = WorldToRegionKey(chunkCenterX, chunkCenterZ);
            if (std::abs(rk.x) > 1 || std::abs(rk.z) > 1) continue;
            
            if (chunks.find(key) == chunks.end()) {
                {
                    std::lock_guard<std::mutex> lock(jobMutex);
                    jobQueue.push(key);
                }
                jobCV.notify_one();
            }
        }
    }
}

void Terrain::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection) {
    shader.Bind();
    shader.SetUniform3v("fogColor", glm::vec3(0.7f, 0.8f, 0.9f));
    shader.SetUniform1f("fogDensity", 0.005f);
    shader.SetUniform1f("fogStart", 50.0f);
    shader.SetUniform1f("fogEnd", 200.0f);
    shader.SetUniform1i("fogType", 2);
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    for (auto& pair : chunks) {
        pair.second->Render(shader);
    }
}

void Terrain::RenderForShadow(Shader& shader, const glm::mat4& lightSpaceMatrix) {
    shader.Bind();
    shader.SetUniformMat4f("u_LightSpaceMatrix", lightSpaceMatrix);
    glm::mat4 model = glm::mat4(1.0f);
    shader.SetUniformMat4f("u_Model", model);
    shader.SetUniform1i("u_UseInstancing", 0);
    
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    for (auto& pair : chunks) {
        pair.second->Render(shader);
    }
}

Terrain::RegionParams Terrain::GetBlendedParams(float worldX, float worldZ) const {
    float regionSize = chunkSize * chunksPerRegion;
    float regionFloatX = worldX / regionSize;
    float regionFloatZ = worldZ / regionSize;
    
    int rx = (int)std::floor(regionFloatX);
    int rz = (int)std::floor(regionFloatZ);
    
    float fx = regionFloatX - rx;
    float fz = regionFloatZ - rz;
    
    float blendDist = 0.25f;
    float wx0 = (fx < blendDist) ? (0.5f - fx / blendDist * 0.5f) : ((fx > 1.0f - blendDist) ? ((fx - (1.0f - blendDist)) / blendDist * 0.5f) : 0.0f);
    float wz0 = (fz < blendDist) ? (0.5f - fz / blendDist * 0.5f) : ((fz > 1.0f - blendDist) ? ((fz - (1.0f - blendDist)) / blendDist * 0.5f) : 0.0f);
    
    RegionParams p00 = GetRegionParams(GetRegionType(rx, rz));
    RegionParams p10 = GetRegionParams(GetRegionType(rx + 1, rz));
    RegionParams p01 = GetRegionParams(GetRegionType(rx, rz + 1));
    RegionParams p11 = GetRegionParams(GetRegionType(rx + 1, rz + 1));
    RegionParams pm1 = GetRegionParams(GetRegionType(rx - 1, rz));
    RegionParams p0m = GetRegionParams(GetRegionType(rx, rz - 1));
    
    RegionParams result = p00;
    float totalWeight = 1.0f;
    
    auto blend = [](RegionParams& out, const RegionParams& a, const RegionParams& b, float t) {
        out.heightScale = a.heightScale * (1.0f - t) + b.heightScale * t;
        out.heightOffset = a.heightOffset * (1.0f - t) + b.heightOffset * t;
        out.treeDensityModifier = a.treeDensityModifier * (1.0f - t) + b.treeDensityModifier * t;
        if (a.groundColorOverride.x >= 0.0f && b.groundColorOverride.x >= 0.0f) {
            out.groundColorOverride = a.groundColorOverride * (1.0f - t) + b.groundColorOverride * t;
        } else if (a.groundColorOverride.x >= 0.0f) {
            out.groundColorOverride = a.groundColorOverride;
            out.groundColorOverride = glm::mix(a.groundColorOverride, glm::vec3(0.2f, 0.8f, 0.3f), t);
        } else if (b.groundColorOverride.x >= 0.0f) {
            out.groundColorOverride = glm::mix(glm::vec3(0.2f, 0.8f, 0.3f), b.groundColorOverride, t);
        } else {
            out.groundColorOverride = glm::vec3(-1.0f);
        }
    };
    
    if (fx < blendDist) {
        float t = 1.0f - fx / blendDist;
        t = t * t * (3.0f - 2.0f * t);
        blend(result, p00, pm1, t * 0.5f);
    } else if (fx > 1.0f - blendDist) {
        float t = (fx - (1.0f - blendDist)) / blendDist;
        t = t * t * (3.0f - 2.0f * t);
        blend(result, p00, p10, t * 0.5f);
    }
    
    if (fz < blendDist) {
        float t = 1.0f - fz / blendDist;
        t = t * t * (3.0f - 2.0f * t);
        RegionParams temp = result;
        blend(result, temp, p0m, t * 0.5f);
    } else if (fz > 1.0f - blendDist) {
        float t = (fz - (1.0f - blendDist)) / blendDist;
        t = t * t * (3.0f - 2.0f * t);
        RegionParams temp = result;
        blend(result, temp, p01, t * 0.5f);
    }
    return result;
}

float Terrain::GetRawHeight(float x, float z) const {
    float baseHeight = 0.0f;
    float freq = noiseScale;
    float amp = noiseAmplitude;
    for (int i = 0; i < 1; ++i) {
        baseHeight += PerlinNoise(x * freq, z * freq) * amp;
        freq *= 2.0f;
        amp *= 0.5f;
    }
    float hillMask = PerlinNoise(x * hillScale, z * hillScale);
    hillMask = (hillMask + 1.0f) * 0.5f;
    hillMask = std::pow(hillMask, hillSharpness);
    float hillDetail = 0.0f;
    float hillFreq = noiseScale * 0.5f;
    float hillAmp = hillIntensity;
    for (int i = 0; i < 2; ++i) {
        hillDetail += PerlinNoise(x * hillFreq + 1000.0f, z * hillFreq + 1000.0f) * hillAmp;
        hillFreq *= 2.0f;
        hillAmp *= 0.5f;
    }
    float valleyMask = PerlinNoise(x * hillScale * 0.8f + 5000.0f, z * hillScale * 0.8f + 5000.0f);
    valleyMask = (valleyMask + 1.0f) * 0.5f;
    valleyMask = 1.0f - std::pow(valleyMask, 1.5f);
    return baseHeight + (hillDetail * hillMask) - (valleyMask * hillIntensity * 0.6f);
}

float Terrain::GetNoiseHeight(float x, float z) const {
    float regionSize = chunkSize * chunksPerRegion;
    float regionFloatX = x / regionSize;
    float regionFloatZ = z / regionSize;
    
    int rx = (int)std::floor(regionFloatX);
    int rz = (int)std::floor(regionFloatZ);
    
    float fx = regionFloatX - rx;
    float fz = regionFloatZ - rz;
    
    fx = fx * fx * (3.0f - 2.0f * fx);
    fz = fz * fz * (3.0f - 2.0f * fz);
    
    float rawHeight = GetRawHeight(x, z);
    
    RegionParams p00 = GetRegionParams(GetRegionType(rx, rz));
    RegionParams p10 = GetRegionParams(GetRegionType(rx + 1, rz));
    RegionParams p01 = GetRegionParams(GetRegionType(rx, rz + 1));
    RegionParams p11 = GetRegionParams(GetRegionType(rx + 1, rz + 1));
    
    auto addRidgeNoise = [this](float baseH, float wx, float wz, RegionType type) -> float {
        if (type != RegionType::MOUNTAIN) return baseH;
        float ridge1 = std::abs(PerlinNoise(wx * 0.02f + 500.0f, wz * 0.02f + 500.0f));
        float ridge2 = std::abs(PerlinNoise(wx * 0.04f + 800.0f, wz * 0.04f + 800.0f)) * 0.5f;
        float ridge3 = std::abs(PerlinNoise(wx * 0.08f + 1200.0f, wz * 0.08f + 1200.0f)) * 0.25f;
        float ridgeSum = (1.0f - ridge1 - ridge2 - ridge3);
        float erosion = PerlinNoise(wx * 0.1f + 2000.0f, wz * 0.1f + 2000.0f) * 3.0f;
        return baseH + ridgeSum * 20.0f + erosion;
    };
    
    float h00 = addRidgeNoise(rawHeight * p00.heightScale + p00.heightOffset, x, z, GetRegionType(rx, rz));
    float h10 = addRidgeNoise(rawHeight * p10.heightScale + p10.heightOffset, x, z, GetRegionType(rx + 1, rz));
    float h01 = addRidgeNoise(rawHeight * p01.heightScale + p01.heightOffset, x, z, GetRegionType(rx, rz + 1));
    float h11 = addRidgeNoise(rawHeight * p11.heightScale + p11.heightOffset, x, z, GetRegionType(rx + 1, rz + 1));
    
    float h0 = h00 * (1.0f - fx) + h10 * fx;
    float h1 = h01 * (1.0f - fx) + h11 * fx;
    
    return h0 * (1.0f - fz) + h1 * fz;
}

glm::vec3 Terrain::GetTerrainColor(float height, float worldX, float worldZ) const {
    float regionSize = chunkSize * chunksPerRegion;
    float regionFloatX = worldX / regionSize;
    float regionFloatZ = worldZ / regionSize;
    
    int rx = (int)std::floor(regionFloatX);
    int rz = (int)std::floor(regionFloatZ);
    
    float fx = regionFloatX - rx;
    float fz = regionFloatZ - rz;
    
    fx = fx * fx * (3.0f - 2.0f * fx);
    fz = fz * fz * (3.0f - 2.0f * fz);
    
    glm::vec3 sandColor(0.85f, 0.8f, 0.6f);
    glm::vec3 defaultGrass(0.2f, 0.8f, 0.3f);
    
    auto getColor = [&](int regX, int regZ, float h) -> glm::vec3 {
        RegionType type = GetRegionType(regX, regZ);
        RegionParams rp = GetRegionParams(type);
        
        // Mountain snow gradient
        if (type == RegionType::MOUNTAIN) {
            glm::vec3 rockGray(0.45f, 0.42f, 0.38f);
            glm::vec3 rockBrown(0.55f, 0.45f, 0.35f);
            glm::vec3 snowWhite(0.95f, 0.97f, 1.0f);
            
            float snowLine = 25.0f;
            float rockLine = 10.0f;
            
            if (h > snowLine) {
                float t = std::clamp((h - snowLine) / 15.0f, 0.0f, 1.0f);
                return glm::mix(rockBrown, snowWhite, t);
            } else if (h > rockLine) {
                float t = (h - rockLine) / (snowLine - rockLine);
                return glm::mix(rockGray, rockBrown, t);
            }
            return rockGray;
        }
        
        if (rp.groundColorOverride.x >= 0.0f) {
            return rp.groundColorOverride;
        }
        return defaultGrass;
    };
    
    glm::vec3 c00 = getColor(rx, rz, height);
    glm::vec3 c10 = getColor(rx + 1, rz, height);
    glm::vec3 c01 = getColor(rx, rz + 1, height);
    glm::vec3 c11 = getColor(rx + 1, rz + 1, height);
    
    glm::vec3 c0 = c00 * (1.0f - fx) + c10 * fx;
    glm::vec3 c1 = c01 * (1.0f - fx) + c11 * fx;
    glm::vec3 grassColor = c0 * (1.0f - fz) + c1 * fz;
    
    if (height < waterLevel) {
        return sandColor;
    }
    else if (height < waterLevel + sandBlendRange) {
        float t = (height - waterLevel) / sandBlendRange;
        t = std::clamp(t, 0.0f, 1.0f);
        return sandColor * (1.0f - t) + grassColor * t;
    }
    return grassColor;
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

float Terrain::GetVegetationDensity(float worldX, float worldZ) const {
    float noise = PerlinNoise(worldX * 0.015f, worldZ * 0.015f);
    noise = (noise + 1.0f) * 0.5f;
    noise = std::pow(noise, 3.0f);
    float detail = PerlinNoise(worldX * 0.03f + 1000.0f, worldZ * 0.03f + 1000.0f);
    detail = (detail + 1.0f) * 0.5f;
    return noise * 0.7f + detail * 0.3f;
}

float Terrain::GetGrassDensity(float worldX, float worldZ) const {
    float noise = PerlinNoise(worldX * 0.05f + 2000.0f, worldZ * 0.05f + 2000.0f);
    return (noise + 1.0f) * 0.5f;
}

float Terrain::GetTreeDensity(float worldX, float worldZ) const {
    float noise = PerlinNoise(worldX * 0.03f + 3000.0f, worldZ * 0.03f + 3000.0f);
    noise = std::pow(noise, 4.0f);
    return (noise + 1.0f) * 0.5f;
}

float Terrain::GetVegetationType(float worldX, float worldZ) const {
    float noise = PerlinNoise(worldX * 0.008f + 4000.0f, worldZ * 0.008f + 4000.0f);
    return (noise + 1.0f) * 0.5f;
}

Terrain::RegionKey Terrain::WorldToRegionKey(float worldX, float worldZ) const {
    float regionSize = chunkSize * chunksPerRegion;
    return {
        (int)std::floor(worldX / regionSize),
        (int)std::floor(worldZ / regionSize)
    };
}

Terrain::RegionType Terrain::GetRegionType(int regionX, int regionZ) const {
    regionX = std::clamp(regionX, -1, 1);
    regionZ = std::clamp(regionZ, -1, 1);
    
    if (regionX == 0 && regionZ == 0) return RegionType::FARM;
    if (regionX == -1 && regionZ == -1) return RegionType::FOREST;
    if (regionX ==  0 && regionZ == -1) return RegionType::SUNFLOWER_FIELD;
    if (regionX ==  1 && regionZ == -1) return RegionType::FOREST;
    if (regionX == -1 && regionZ ==  0) return RegionType::LAKE;
    if (regionX ==  1 && regionZ ==  0) return RegionType::FOREST;
    if (regionX == -1 && regionZ ==  1) return RegionType::FOREST;
    if (regionX ==  0 && regionZ ==  1) return RegionType::SUNFLOWER_FIELD;
    if (regionX ==  1 && regionZ ==  1) return RegionType::MOUNTAIN;
    
    return RegionType::FARM;
}

Terrain::RegionParams Terrain::GetRegionParams(RegionType type) const {
    RegionParams params;
    switch (type) {
        case RegionType::FARM:
            params.heightScale = 0.2f;
            params.heightOffset = 0.0f;
            params.treeDensityModifier = 0.1f;
            break;
        case RegionType::SUNFLOWER_FIELD:
            params.heightScale = 0.3f;
            params.heightOffset = 1.0f;
            params.treeDensityModifier = 0.0f;
            params.groundColorOverride = glm::vec3(0.9f, 0.75f, 0.2f);
            break;
        case RegionType::FOREST:
            params.heightScale = 0.6f;
            params.heightOffset = 2.0f;
            params.treeDensityModifier = 2.0f;
            break;
        case RegionType::LAKE:
            params.heightScale = 0.1f;
            params.heightOffset = -25.0f;
            params.treeDensityModifier = 0.0f;
            params.hasWater = true;
            params.groundColorOverride = glm::vec3(0.6f, 0.55f, 0.4f);
            break;
        case RegionType::MOUNTAIN:
            params.heightScale = 2.5f;
            params.heightOffset = 15.0f;
            params.treeDensityModifier = 0.3f;
            params.groundColorOverride = glm::vec3(0.5f, 0.45f, 0.4f);
            break;
    }
    return params;
}

bool Terrain::IsMountainRegion(float worldX, float worldZ) const {
    RegionKey rk = WorldToRegionKey(worldX, worldZ);
    return GetRegionType(rk.x, rk.z) == RegionType::MOUNTAIN;
}

bool Terrain::IsForestRegion(float worldX, float worldZ) const {
    RegionKey rk = WorldToRegionKey(worldX, worldZ);
    return GetRegionType(rk.x, rk.z) == RegionType::FOREST;
}
