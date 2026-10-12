#pragma once
#include "Vendor/Camera.h"
#include "Vendor/RenderTarget.h"
#include "Vendor/Shader.h"
#include <memory>
class Scene;

// Draws an existing scene; no input handling, simulation, or ImGui code.
class Renderer {
public:
    void Init();
    void Render(Scene& scene, Camera& camera, int windowWidth, int windowHeight, bool toViewport);
    glm::mat4 Projection(int width, int height) const;
    RenderTarget& Viewport() { return viewport; }
private:
    RenderTarget viewport;
    std::unique_ptr<Shader> modelShader, terrainShader, skyShader;
};
