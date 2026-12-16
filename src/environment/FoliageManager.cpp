#include "render/Lighting.h"
#include "FoliageManager.h"
#include "Terrain.h"
#include "../Vendor/Shader.h"
#include <iostream>
#include <glm/gtc/matrix_transform.hpp>
#include <random>
#include <algorithm>
#include <cmath>

FoliageManager::FoliageManager() {}

FoliageManager::~FoliageManager() {
    delete grassManager;
    delete grassShader;
}

void FoliageManager::Init(Terrain* terrain, const FoliageSettings& settings) {
    grassShader = new Shader("../src/res/shaders/grass.shader");
    
    grassManager = new GrassManager();
    grassManager->Init(settings.grassDensity, terrain, settings.grassSeed);
    InitFlowers(terrain, settings);
    Refresh(terrain);
    
    std::cout << "Foliage initialized: " << flowers.size() << " flower clumps" << std::endl;
}

void FoliageManager::InitFlowers(Terrain* terrain, const FoliageSettings& settings) {
    flowers.clear();
    flowerAssets.clear();
    flowerShader = std::make_unique<Shader>("../src/res/shaders/flower.shader");
    // Authored clumps are shared; adjust target height here, independent of export units.
    const char* files[] = {"low_poly_flowers.glb", "low_poly_calla_lily_flower.glb",
        "generic_narcissus_flower.glb", "blue_tulips_-_low_poly.glb"};
    const float heights[] = {0.8f, 0.95f, 0.85f, 0.8f};
    for (unsigned i = 0; i < 4; ++i) {
        auto model = std::make_unique<vendor::Model>();
        if (!model->LoadModel(std::string("../assets/vegetation/") + files[i], true)) continue;
        const auto lo = model->GetModelMin(), hi = model->GetModelMax();
        if (!std::isfinite(model->GetModelHeight()) || model->GetModelHeight() < .0001f) continue;
        const float scale = heights[i] / model->GetModelHeight();
        const glm::vec3 pivot((lo.x + hi.x) * .5f, lo.y, (lo.z + hi.z) * .5f);
        const auto normalization = glm::scale(glm::mat4(1), glm::vec3(scale)) * glm::translate(glm::mat4(1), -pivot);
        flowerAssets.push_back({std::move(model), normalization,
            glm::length(glm::vec2(hi.x - lo.x, hi.z - lo.z)) * scale * .5f});
    }
    GenerateFlowers(terrain,settings);
}

void FoliageManager::Refresh(Terrain* terrain) {
    grassManager->UpdateTerrainMask(*terrain);
    // Keep all clumps resident; only change their visibility when soil changes.
    for(auto& flower:flowers) {
        flower.visible=true;
        const float step=std::min(terrain->GetTileSize()*.5f,flower.radius);
        for(float z=-flower.radius;z<=flower.radius+step*.5f;z+=step)
            for(float x=-flower.radius;x<=flower.radius+step*.5f;x+=step)
                if(terrain->GetGrassDensity(flower.position.x+x,flower.position.z+z)<=0) flower.visible=false;
    }
}

void FoliageManager::GenerateFlowers(Terrain* terrain, const FoliageSettings& settings) {
    flowers.clear();
    if (flowerAssets.empty()) return;
    std::mt19937 rng(settings.flowerSeed);
    std::uniform_real_distribution<float> random(0, 1);
    const float half = terrain->GetHalfSize();
    const int patches = std::min(settings.maxFlowerPatches,
        std::max(1, static_cast<int>(terrain->GetWorldSize() * terrain->GetWorldSize() / settings.flowerPatchArea)));
    for (int patch = 0; patch < patches; ++patch) {
        const glm::vec2 center((random(rng) * 2 - 1) * half, (random(rng) * 2 - 1) * half);
        const unsigned asset = rng() % static_cast<unsigned>(flowerAssets.size());
        const auto& flower = flowerAssets[asset];
        for (int n = 0; n < 3; ++n) {
            const glm::vec2 point = center + glm::vec2(random(rng) * 3 - 1.5f, random(rng) * 3 - 1.5f);
            const float scale = .85f + random(rng) * .3f;
            const float radius = flower.radius * scale + .15f;
            const glm::vec3 position(point.x, terrain->GetHeightAt(point.x, point.y), point.y);
            auto transform = glm::translate(glm::mat4(1), position) *
                glm::rotate(glm::mat4(1), random(rng) * 6.283185f, glm::vec3(0, 1, 0)) *
                glm::scale(glm::mat4(1), glm::vec3(scale)) * flower.normalization;
            flowers.push_back({asset, position, transform, radius});
        }
    }
}

void FoliageManager::Render(const glm::mat4& view, const glm::mat4& projection,
                            const glm::vec3& cameraPos, const glm::vec3& sunDirection, 
                            const glm::vec3& sunColor, const glm::vec3& ambientColor,
                            float time) {
    if (grassManager && grassShader) {
        grassShader->Bind();
        grassShader->SetUniform3v("cameraPos", cameraPos);
        
        // Lighting
        grassShader->SetUniform3v("lightDirection", sunDirection);
        grassShader->SetUniform3v("lightColor", sunColor);
        grassShader->SetUniform3v("ambientColor", ambientColor);
        render::ApplyLighting(*grassShader);

        grassManager->Render(*grassShader, view, projection, time);
    }
    if (flowerShader) {
        flowerShader->Bind();
        flowerShader->SetUniformMat4f("view", view);
        flowerShader->SetUniformMat4f("projection", projection);
        flowerShader->SetUniform3v("lightDirection", sunDirection);
        flowerShader->SetUniform3v("lightColor", sunColor);
        flowerShader->SetUniform3v("ambientColor", ambientColor);
        flowerShader->SetUniform3v("cameraPos", cameraPos);
        flowerShader->SetUniform1f("time", time);
        render::ApplyLighting(*flowerShader);
        glDisable(GL_CULL_FACE); // Flower petals and leaf cards are double-sided.
        for (const auto& flower : flowers) {
            if(!flower.visible || flower.cleared) continue;
            if (glm::length(glm::vec2(flower.position.x - cameraPos.x, flower.position.z - cameraPos.z)) > 50) continue;
            const auto& asset = flowerAssets[flower.asset];
            flowerShader->SetUniform1f("baseY", asset.model->GetModelMin().y);
            flowerShader->SetUniform1f("inverseHeight", 1.0f / asset.model->GetModelHeight());
            asset.model->Render(*flowerShader, flower.transform);
        }
        glEnable(GL_CULL_FACE);
    }
}

void FoliageManager::SetGrassDensity(float d) {
    if (grassManager) grassManager->SetDensity(d);
}

void FoliageManager::Swap(FoliageManager& other) noexcept {
    using std::swap;
    swap(grassManager,other.grassManager); swap(grassShader,other.grassShader);
    flowerAssets.swap(other.flowerAssets); flowers.swap(other.flowers); flowerShader.swap(other.flowerShader);
}

void FoliageManager::SetClearings(const std::vector<glm::vec4>& areas, const std::vector<float>& yaws) {
    clearings=areas; clearingYaws=yaws;
    if(grassManager) grassManager->SetClearings(areas,yaws);
    ApplyClearingsToFlowers();
}
void FoliageManager::ApplyClearingsToFlowers() {
    for(auto& flower:flowers) {
        flower.cleared=false;
        for(size_t i=0;i<clearings.size() && i<clearingYaws.size();++i) {
            const auto& a=clearings[i];
            const float c=std::cos(clearingYaws[i]), s=std::sin(clearingYaws[i]);
            const float dx=flower.position.x-a.x, dz=flower.position.z-a.y;
            const float lx=dx*c-dz*s, lz=dx*s+dz*c;   // into the area's frame (as Collider)
            if(std::abs(lx)<a.z+flower.radius && std::abs(lz)<a.w+flower.radius) { flower.cleared=true; break; }
        }
    }
}
