#include "Grass.h"
#include "Terrain.h"
#include <cmath>
#include <random>
#include <iostream>
#include <algorithm>

GrassManager::GrassManager()
    : density(100.0f) {
}

GrassManager::~GrassManager() {
    delete va;
    delete vb;
    delete ib;
    delete instanceVB;
    glDeleteTextures(1,&terrainMask);
}

void GrassManager::Init(float d, Terrain* terrain, uint32_t generationSeed) {
    density = d;
    seed = generationSeed;
    GenerateInstances(terrain);
    BuildBuffers();
    worldSize=terrain->GetWorldSize();
    glGenTextures(1,&terrainMask);
    glBindTexture(GL_TEXTURE_2D,terrainMask);
    glTexImage2D(GL_TEXTURE_2D,0,GL_R32F,terrain->GetNumTiles(),terrain->GetNumTiles(),0,GL_RED,GL_FLOAT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    UpdateTerrainMask(*terrain);
    std::cout << "Grass system initialized: " << instanceCount << " blades" << std::endl;
}

void GrassManager::GenerateInstances(Terrain* terrain) {
    instances.clear();

    float worldSize = terrain->GetWorldSize();
    float half = terrain->GetHalfSize();

    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);

    // density controls blades per unit area
    int totalBlades = (int)(density * worldSize);
    // Keep candidates under soil as well, so erasing soil reveals existing grass.
    // At least the normal grass density must be available in an empty/all-soil world.
    float maxDensity=Tile(TileType::Grass).grassDensity;
    for(int z=0;z<terrain->GetNumTiles();++z) for(int x=0;x<terrain->GetNumTiles();++x)
        maxDensity=std::max(maxDensity,terrain->GetTile(x,z)->grassDensity);

    for (int i = 0; i < totalBlades; ++i) {
        float worldX = -half + dist(rng) * worldSize;
        float worldZ = -half + dist(rng) * worldSize;

        if (!terrain->IsInBounds(worldX, worldZ)) continue;

        const float threshold=dist(rng);
        if (threshold > maxDensity) continue;

        float height = terrain->GetHeightAt(worldX, worldZ);

        GrassInstance inst;
        inst.position = glm::vec3(worldX, height, worldZ);
        inst.rotation = dist(rng) * 3.14159f * 2.0f;
        inst.scale = 0.45f + dist(rng) * 0.40f;
        inst.tilt = 0.0f;
        inst.bendDir = glm::vec2(0.0f);
        inst.groundColor = terrain->GetTerrainColor(worldX, worldZ);
        inst.densityThreshold=threshold;

        instances.push_back(inst);
    }
}

void GrassManager::BuildBuffers() {
    delete va; va=nullptr; delete vb; vb=nullptr; delete ib; ib=nullptr;
    delete instanceVB; instanceVB=nullptr; instanceCount=0;
    // Grass blade geometry — cross-shaped with V-ridge
    float w = 0.08f;
    float h = 1.0f;
    float ridge = 0.04f;

    float bladeVertices[] = {
        // FIRST STRIP - left half
        -w,        0.0f,     0.0f,         0.0f, 0.0f,
         0.0f,     0.0f,     ridge,        0.5f, 0.0f,
        -w * 0.7f, h * 0.33f, 0.05f,       0.0f, 0.33f,
         0.0f,     h * 0.33f, 0.05f + ridge * 0.8f, 0.5f, 0.33f,
        -w * 0.4f, h * 0.66f, 0.1f,        0.0f, 0.66f,
         0.0f,     h * 0.66f, 0.1f + ridge * 0.5f,  0.5f, 0.66f,
         0.0f,     h,        0.2f,         0.5f, 1.0f,

        // FIRST STRIP - right half
         0.0f,     0.0f,     ridge,        0.5f, 0.0f,
         w,        0.0f,     0.0f,         1.0f, 0.0f,
         0.0f,     h * 0.33f, 0.05f + ridge * 0.8f, 0.5f, 0.33f,
         w * 0.7f, h * 0.33f, 0.05f,       1.0f, 0.33f,
         0.0f,     h * 0.66f, 0.1f + ridge * 0.5f,  0.5f, 0.66f,
         w * 0.4f, h * 0.66f, 0.1f,        1.0f, 0.66f,
         0.0f,     h,        0.2f,         0.5f, 1.0f,

        // SECOND STRIP - left half
         0.0f,    0.0f,     -w,            0.0f, 0.0f,
         ridge,   0.0f,      0.0f,         0.5f, 0.0f,
         0.0f,    h * 0.33f, -w * 0.7f + 0.05f, 0.0f, 0.33f,
         ridge * 0.8f, h * 0.33f, 0.05f,   0.5f, 0.33f,
         0.0f,    h * 0.66f, -w * 0.4f + 0.1f,  0.0f, 0.66f,
         ridge * 0.5f, h * 0.66f, 0.1f,    0.5f, 0.66f,
         0.0f,    h,         0.2f,         0.5f, 1.0f,

        // SECOND STRIP - right half
         ridge,   0.0f,      0.0f,         0.5f, 0.0f,
         0.0f,    0.0f,      w,            1.0f, 0.0f,
         ridge * 0.8f, h * 0.33f, 0.05f,   0.5f, 0.33f,
         0.0f,    h * 0.33f,  w * 0.7f + 0.05f, 1.0f, 0.33f,
         ridge * 0.5f, h * 0.66f, 0.1f,    0.5f, 0.66f,
         0.0f,    h * 0.66f,  w * 0.4f + 0.1f,  1.0f, 0.66f,
         0.0f,    h,         0.2f,         0.5f, 1.0f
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

    // ElementBuffer takes a byte size, not an index count.
    ib = new ElementBuffer(bladeIndices, sizeof(bladeIndices));

    // Instance data
    if (!instances.empty()) {
        std::vector<float> instanceData;
        instanceData.reserve(instances.size() * 9);

        for (const auto& inst : instances) {
            instanceData.push_back(inst.position.x);
            instanceData.push_back(inst.position.y);
            instanceData.push_back(inst.position.z);
            instanceData.push_back(inst.rotation);
            instanceData.push_back(inst.scale);
            instanceData.push_back(inst.groundColor.x);
            instanceData.push_back(inst.groundColor.y);
            instanceData.push_back(inst.groundColor.z);
            instanceData.push_back(inst.densityThreshold);
        }

        instanceVB = new VertexBuffer(instanceData.data(), instanceData.size() * sizeof(float));

        va->Bind();
        instanceVB->Bind();

        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)0);
        glVertexAttribDivisor(2, 1);

        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)(3 * sizeof(float)));
        glVertexAttribDivisor(3, 1);

        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)(4 * sizeof(float)));
        glVertexAttribDivisor(4, 1);

        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)(5 * sizeof(float)));
        glVertexAttribDivisor(5, 1);
        glEnableVertexAttribArray(6);
        glVertexAttribPointer(6,1,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(8*sizeof(float)));
        glVertexAttribDivisor(6,1);

        instanceCount = instances.size();
    }

    buffersBuilt = true;
}

void GrassManager::SetDensity(float d) {
    density = d;
}

void GrassManager::UpdateTerrainMask(const Terrain& terrain) {
    const int n=terrain.GetNumTiles();
    std::vector<float> mask; mask.reserve(n*n);
    for(int z=0;z<n;++z) for(int x=0;x<n;++x) mask.push_back(terrain.GetTile(x,z)->grassDensity);
    GLint texture; glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
    glBindTexture(GL_TEXTURE_2D,terrainMask);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,n,n,GL_RED,GL_FLOAT,mask.data());
    glBindTexture(GL_TEXTURE_2D,texture);
}

void GrassManager::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection, float time) {
    if (instanceCount == 0) return;

    shader.Bind();
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    shader.SetUniform1f("time", time);
    GLint activeTexture, previousTexture;
    glGetIntegerv(GL_ACTIVE_TEXTURE,&activeTexture);
    glActiveTexture(GL_TEXTURE3); glGetIntegerv(GL_TEXTURE_BINDING_2D,&previousTexture);
    glBindTexture(GL_TEXTURE_2D,terrainMask);
    shader.SetUniform1i("terrainMask",3);
    shader.SetUniform1f("worldSize",worldSize);
    shader.SetUniform1i("clearCount",int(clearings.size()));
    for(size_t i=0;i<clearings.size();++i) {
        const auto& a=clearings[i]; const auto& r=clearingRotations[i];
        shader.SetUniform4f("clearBox["+std::to_string(i)+"]",a.x,a.y,a.z,a.w);
        shader.SetUniform4f("clearRot["+std::to_string(i)+"]",r.x,r.y,0,0);
    }

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    va->Bind();
    ib->Bind();
    glDrawElementsInstanced(GL_TRIANGLES, 60, GL_UNSIGNED_INT, nullptr, instanceCount);
    glBindTexture(GL_TEXTURE_2D,previousTexture); glActiveTexture(activeTexture);

    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

void GrassManager::SetClearings(const std::vector<glm::vec4>& areas, const std::vector<float>& yaws) {
    clearings.clear(); clearingRotations.clear();
    for(size_t i=0;i<areas.size() && i<yaws.size() && int(clearings.size())<maxClearings;++i) {
        clearings.push_back(areas[i]);
        clearingRotations.push_back({std::cos(yaws[i]),std::sin(yaws[i]),0,0});
    }
}
