#include "Renderer.h"
#include "scene/Scene.h"
#include "render/Lighting.h"
#include "environment/CropVisuals.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

// Yaw that turns each raider model to face +z (its walking direction).
static constexpr float kCrowYaw = 0, kFoxYaw = 0;
static void DrawVillageExtras(Scene& scene, Shader& shader, const glm::mat4& view, const glm::mat4& projection);

void Renderer::Init() {
    modelShader = std::make_unique<Shader>("../src/res/shaders/model.shader");
    terrainShader = std::make_unique<Shader>("../src/res/shaders/terrain.shader");
    skyShader = std::make_unique<Shader>("../src/res/shaders/sky.shader");
    waterShader = std::make_unique<Shader>("../src/res/shaders/water.shader");
    depthShader = std::make_unique<Shader>("../src/res/shaders/depth.shader");
}
glm::mat4 Renderer::Projection(int width, int height) const {
    return glm::perspective(glm::radians(45.0f), float(std::max(1, width)) / std::max(1, height), 0.1f, 1000.0f);
}
// Lights of every prop whose catalog model has a "light" (lanterns), at the flame's height.
void Renderer::CollectLanterns(const Scene& scene) {
    lanterns.clear();
    for (const auto& prop : scene.props) {
        const auto entry = std::find_if(scene.propCatalog.begin(), scene.propCatalog.end(),
            [&](const auto& e) { return e.model == prop.model; });
        if (entry == scene.propCatalog.end() || entry->light.radius <= 0) continue;
        const auto& l = entry->light;
        const float c = std::cos(prop.yaw), s = std::sin(prop.yaw);
        const glm::vec3 offset{l.offset.x * c + l.offset.z * s, l.offset.y, -l.offset.x * s + l.offset.z * c};
        lanterns.push_back({prop.position + offset, l.color * l.intensity, l.radius});
    }
}
// At night, the lanterns nearest the camera (up to the shader's limit) light the scene.
void Renderer::PickLanterns(const Scene& scene, glm::vec3 cameraPos) {
    auto& lighting = render::CurrentLighting();
    const float night = scene.graphics.lanterns ? scene.NightLights() : 0.0f;
    lighting.glow = night * scene.graphics.lanternIntensity;
    lighting.pointLightCount = 0;
    if (lighting.glow <= .001f) return;
    std::vector<std::pair<float, const Lantern*>> near;
    for (const auto& l : lanterns) {
        const glm::vec3 d = l.position - cameraPos;
        const float reach = 140.0f + l.radius;
        if (glm::dot(d, d) < reach * reach) near.push_back({glm::dot(d, d), &l});
    }
    const size_t count = std::min<size_t>(near.size(), render::Lighting::MaxPointLights);
    std::partial_sort(near.begin(), near.begin() + count, near.end(),
        [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < count; ++i) {
        const auto& l = *near[i].second;
        lighting.pointLightPos[i] = glm::vec4(l.position, l.radius);
        lighting.pointLightColor[i] = glm::vec4(l.color * lighting.glow, 0);
    }
    lighting.pointLightCount = int(count);
}
// Depth from the sun into the shadow map: terrain (hills), props, trees and villagers cast shadows.
void Renderer::RenderShadows(Scene& scene, Camera& camera, glm::vec3 sun) {
    auto& lighting = render::CurrentLighting();
    const auto& g = scene.graphics;
    lighting.shadows = g.shadows && sun.y > .05f && glm::length(scene.sunColor) > .02f;
    if (!lighting.shadows) return;
    shadowMap.Resize(std::clamp(g.shadowResolution, 512, 4096));
    lighting.lightSpace = shadowMap.Fit(sun, camera.getCameraPos(), camera.getCameraFront(), std::clamp(g.shadowDistance, 20.0f, 400.0f));
    glActiveTexture(GL_TEXTURE0 + render::ShadowTextureUnit); // never sample the map while drawing into it
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    shadowMap.BeginDepthPass();
    // One cheap depth-only shader for everything (no lighting work per shadow texel).
    const glm::mat4 identity(1);
    depthShader->Bind();
    depthShader->SetUniform1i("hasTexture", 0);
    depthShader->SetUniform1i("useBones", 0);
    depthShader->SetUniform1f("sway", 0);
    depthShader->SetUniform1f("windTime", scene.time);
    depthShader->SetUniform1i("textureSampler", 0);
    scene.farm.GetTerrain().Render(*depthShader, identity, lighting.lightSpace);
    depthShader->Bind();
    depthShader->SetUniformMat4f("view", identity);
    depthShader->SetUniformMat4f("projection", lighting.lightSpace);
    // Only props near the shadowed area can cast into it (same box placement as ShadowMap::Fit).
    const float radius = std::clamp(g.shadowDistance, 20.0f, 400.0f) * .5f;
    glm::vec3 forward = camera.getCameraFront(); forward.y = 0;
    forward = glm::length(forward) > 1e-3f ? glm::normalize(forward) : glm::vec3(0, 0, -1);
    const glm::vec3 focus = camera.getCameraPos() + forward * radius * .6f;
    scene.propModels.Render(*depthShader, propBatches, focus, radius * 1.45f + 8.0f, false);
    scene.propModels.Render(*depthShader, cropBatches, focus, radius * 1.45f + 8.0f, false);
    for (auto& npc : scene.npcs) npc->Render(*depthShader, identity, lighting.lightSpace);
    DrawVillageExtras(scene, *depthShader, identity, lighting.lightSpace);
    shadowMap.EndDepthPass();
}

// Things the village life adds on top of the villagers: the thief, crows and foxes, and what
// villagers hold in their hands. Same shader as the villagers (view/projection already set).
static void DrawVillageExtras(Scene& scene, Shader& shader, const glm::mat4& view, const glm::mat4& projection) {
    if (scene.events.thief) scene.events.thief->Render(shader, view, projection);
    shader.Bind();
    shader.SetUniform1i("useBones", 0);
    for (const auto& r : scene.events.raiders) {
        const bool crow = r.kind == "crow";
        const std::string model = crow ? "animals/misc/crow.glb" : "animals/misc/fox.glb";
        const vendor::Model* mesh = scene.propModels.Get(model);
        if (!mesh) continue;
        const glm::vec3 size = mesh->GetModelMax() - mesh->GetModelMin();
        const float longest = std::max({size.x, size.y, size.z, 1e-4f});
        glm::vec3 at = r.position;
        if (r.landed && !r.fleeing) at.y += std::abs(std::sin(scene.time * (crow ? 9.0f : 4.0f) + r.tileX)) * (crow ? .12f : .03f);
        glm::mat4 m = glm::translate(glm::mat4(1), at);
        m = glm::rotate(m, r.yaw + (crow ? kCrowYaw : kFoxYaw), glm::vec3(0, 1, 0));
        m = glm::scale(m, glm::vec3((crow ? .7f : 1.3f) / longest));
        m = glm::translate(m, glm::vec3(-(mesh->GetModelMin().x + mesh->GetModelMax().x) * .5f, -mesh->GetModelMin().y,
                                        -(mesh->GetModelMin().z + mesh->GetModelMax().z) * .5f));
        mesh->Render(shader, m);
    }
    for (const auto& npc : scene.npcs) {
        std::string model;
        glm::mat4 m;
        if (scene.HandPropTransform(*npc, model, m))
            if (const vendor::Model* mesh = scene.propModels.Get(model)) mesh->Render(shader, m);
    }
}
void Renderer::Render(Scene& scene, Camera& camera, int w, int h, bool toViewport) {
    // Frame lighting shared by every lit shader.
    const auto sunDir = glm::length(scene.sunDirection) > .001f ? glm::normalize(scene.sunDirection) : glm::vec3(0, 1, 0);
    auto& lighting = render::CurrentLighting();
    lighting.sunDirection = sunDir;
    lighting.sunColor = scene.sunColor;
    lighting.skyAmbient = scene.ambientColor;
    lighting.groundAmbient = scene.ambientColor * glm::vec3(.55f, .5f, .4f); // warm, dim bounce from the grass
    lighting.fogColor = scene.skyColors.horizon;
    lighting.fogDensity = scene.graphics.fogDensity;
    lighting.viewPos = camera.getCameraPos();
    if (batchedRevision != scene.propsRevision || !batchesBuilt) {
        propBatches = scene.propModels.BuildBatches(scene.props);
        batchedRevision = scene.propsRevision; batchesBuilt = true;
        CollectLanterns(scene);
    }
    if (cropRevision != scene.farm.CropRevision()) { // crops planted, grown, withered or cleared
        cropBatches = BuildCropBatches(scene.farm, scene.propModels);
        cropRevision = scene.farm.CropRevision();
    }
    PickLanterns(scene, camera.getCameraPos());
    RenderShadows(scene, camera, sunDir);
    glActiveTexture(GL_TEXTURE0 + render::ShadowTextureUnit);
    glBindTexture(GL_TEXTURE_2D, lighting.shadows ? shadowMap.Texture() : 0);
    glActiveTexture(GL_TEXTURE0);

    if (toViewport) {
        if (!viewport.Texture()) return;
        viewport.Bind(); w = viewport.Width(); h = viewport.Height();
    } else { glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, w, h); }
    glClearColor(scene.skyColors.horizon.r, scene.skyColors.horizon.g, scene.skyColors.horizon.b, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    const auto view = camera.getViewMatrix(), projection = Projection(w, h);
    const auto sun = glm::length(scene.sunDirection) > .001f ? glm::normalize(scene.sunDirection) : glm::vec3(0, 1, 0);
    scene.sky.Render(*skyShader, view, projection, sun, scene.skyColors);
    scene.farm.Render(*terrainShader, view, projection, camera.getCameraPos(), sun, scene.sunColor, scene.ambientColor, scene.time);
    // Props and NPCs share the model shader, lit by the same sun as the terrain.
    modelShader->Bind();
    modelShader->SetUniformMat4f("view", view);
    modelShader->SetUniformMat4f("projection", projection);
    modelShader->SetUniform3v("lightDirection", sun);
    modelShader->SetUniform3v("lightColor", scene.sunColor);
    modelShader->SetUniform3v("ambientColor", scene.ambientColor);
    render::ApplyLighting(*modelShader);
    modelShader->SetUniform1f("windTime", scene.time);
    modelShader->SetUniform3v("tint", glm::vec3(1));
    modelShader->SetUniform1f("glow", 0);
    modelShader->SetUniform1f("nightGlow", lighting.glow);
    scene.propModels.Render(*modelShader, propBatches); // leaves sway at 0 and tint at 1 for the villagers
    scene.propModels.Render(*modelShader, cropBatches);
    for (auto& npc : scene.npcs) npc->Render(*modelShader, view, projection);
    DrawVillageExtras(scene, *modelShader, view, projection);
    // Water last: it blends over the pond floor and anything standing in the shallows.
    water.Render(*waterShader, view, projection, scene.farm.GetTerrain().GetRelief().ponds, scene.skyColors, scene.time);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
