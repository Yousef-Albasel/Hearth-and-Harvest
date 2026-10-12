#include "Renderer.h"
#include "scene/Scene.h"
#include <algorithm>

void Renderer::Init() {
    modelShader = std::make_unique<Shader>("../src/res/shaders/model.shader");
    terrainShader = std::make_unique<Shader>("../src/res/shaders/terrain.shader");
    skyShader = std::make_unique<Shader>("../src/res/shaders/sky.shader");
}
glm::mat4 Renderer::Projection(int width, int height) const {
    return glm::perspective(glm::radians(45.0f), float(std::max(1, width)) / std::max(1, height), 0.1f, 1000.0f);
}
void Renderer::Render(Scene& scene, Camera& camera, int w, int h, bool toViewport) {
    if (toViewport) {
        if (!viewport.Texture()) return;
        viewport.Bind(); w = viewport.Width(); h = viewport.Height();
    } else { glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, w, h); }
    glClearColor(.12f, .16f, .2f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    const auto view = camera.getViewMatrix(), projection = Projection(w, h);
    const auto sun = glm::length(scene.sunDirection) > .001f ? glm::normalize(scene.sunDirection) : glm::vec3(0, 1, 0);
    scene.sky.Render(*skyShader, view, projection, sun);
    scene.farm.Render(*terrainShader, view, projection, camera.getCameraPos(), sun, scene.sunColor, scene.ambientColor, scene.time);
    scene.npc.Render(*modelShader, view, projection);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
