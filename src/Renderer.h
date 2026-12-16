#pragma once
#include "environment/PropModels.h"
#include <vector>
#include "environment/Water.h"
#include "render/ShadowMap.h"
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
    std::unique_ptr<Shader> modelShader, terrainShader, skyShader, waterShader, depthShader;
    Water water;
    ShadowMap shadowMap;
    std::vector<PropModels::Batch> propBatches; // props grouped by model, rebuilt when the props change
    unsigned batchedRevision = 0;
    std::vector<PropModels::Batch> doorBatches; // walk-in houses' doors at their current swing
    std::vector<PropModels::Batch> rotorBatches; // turning parts (windmill sails), posed every frame
    unsigned doorRevision = ~0u;
    std::vector<PropModels::Batch> cropBatches; // crop plants (CropVisuals.h), rebuilt when the farm's crops change
    unsigned cropRevision = 0;
    // Every lantern in the world (rebuilt with the prop batches); the nearest are lit each night frame.
    struct Lantern { glm::vec3 position, color; float radius; };
    std::vector<Lantern> lanterns;
    std::vector<float> lanternFade; // per lantern, 0..1: eases in and out as it joins or leaves the lit set
    double lanternClock = -1;       // glfwGetTime of the last PickLanterns
    void CollectLanterns(const Scene& scene);
    void PickLanterns(const Scene& scene, glm::vec3 cameraPos);
    bool batchesBuilt = false;
    void RenderShadows(Scene& scene, Camera& camera, glm::vec3 sun);
};
