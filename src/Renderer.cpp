#include "Renderer.h"
#include "scene/Scene.h"
#include "render/Lighting.h"
#include "environment/CropVisuals.h"
#include <algorithm>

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
    shadowMap.EndDepthPass();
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
    }
    if (cropRevision != scene.farm.CropRevision()) { // crops planted, grown, withered or cleared
        cropBatches = BuildCropBatches(scene.farm, scene.propModels);
        cropRevision = scene.farm.CropRevision();
    }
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
    scene.propModels.Render(*modelShader, propBatches); // leaves sway at 0 and tint at 1 for the villagers
    scene.propModels.Render(*modelShader, cropBatches);
    for (auto& npc : scene.npcs) npc->Render(*modelShader, view, projection);
    // Water last: it blends over the pond floor and anything standing in the shallows.
    water.Render(*waterShader, view, projection, scene.farm.GetTerrain().GetRelief().ponds, scene.skyColors, scene.time);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
