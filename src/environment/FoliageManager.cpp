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

void FoliageManager::Init(Terrain* terrain) {
    grassShader = new Shader("../src/res/shaders/grass.shader");
    
    grassManager = new GrassManager();
    grassManager->Init(1200.0f, terrain);
    InitFlowers(terrain);
    
    std::cout << "Foliage initialized: " << flowers.size() << " flower clumps" << std::endl;
}

void FoliageManager::InitFlowers(Terrain* terrain) {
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
    if (flowerAssets.empty()) return;
    std::mt19937 rng(817);
    std::uniform_real_distribution<float> random(0, 1);
    const float half = terrain->GetHalfSize();
    const int patches = std::clamp(static_cast<int>(terrain->GetWorldSize() * terrain->GetWorldSize() / 100), 1, 80);
    for (int patch = 0; patch < patches; ++patch) {
        const glm::vec2 center((random(rng) * 2 - 1) * half, (random(rng) * 2 - 1) * half);
        const unsigned asset = rng() % static_cast<unsigned>(flowerAssets.size());
        const auto& flower = flowerAssets[asset];
        for (int n = 0; n < 3; ++n) {
            const glm::vec2 point = center + glm::vec2(random(rng) * 3 - 1.5f, random(rng) * 3 - 1.5f);
            const float scale = .85f + random(rng) * .3f;
            const float radius = flower.radius * scale + .15f;
            // Check the whole clump's footprint so petals/leaves don't spill onto tilled soil.
            bool clear = true;
            const float step = std::min(terrain->GetTileSize() * .5f, radius);
            for (float z = -radius; z <= radius + step * .5f; z += step)
                for (float x = -radius; x <= radius + step * .5f; x += step)
                    if (terrain->GetGrassDensity(point.x + x, point.y + z) <= 0) clear = false;
            if (!clear) continue;
            const glm::vec3 position(point.x, terrain->GetHeightAt(point.x, point.y), point.y);
            auto transform = glm::translate(glm::mat4(1), position) *
                glm::rotate(glm::mat4(1), random(rng) * 6.283185f, glm::vec3(0, 1, 0)) *
                glm::scale(glm::mat4(1), glm::vec3(scale)) * flower.normalization;
            flowers.push_back({asset, position, transform});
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
        glDisable(GL_CULL_FACE); // Flower petals and leaf cards are double-sided.
        for (const auto& flower : flowers) {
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
