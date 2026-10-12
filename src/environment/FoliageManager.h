#pragma once
#include <glm/glm.hpp>
#include "Grass.h"
#include "Vendor/Model/Model.h"
#include <memory>

class Terrain;
class Shader;

class FoliageManager {
public:
    FoliageManager();
    ~FoliageManager();
    
    void Init(Terrain* terrain);
    
    void Render(const glm::mat4& view, const glm::mat4& projection, 
                const glm::vec3& cameraPos, const glm::vec3& sunDirection, 
                const glm::vec3& sunColor, const glm::vec3& ambientColor,
                float time);
    
    void SetGrassDensity(float d);
    GrassManager* GetGrassManager() { return grassManager; }

private:
    struct FlowerAsset {
        std::unique_ptr<vendor::Model> model;
        glm::mat4 normalization{1.0f};
        float radius = 0.0f;
    };
    struct FlowerInstance {
        unsigned asset;
        glm::vec3 position;
        glm::mat4 transform;
    };
    void InitFlowers(Terrain* terrain);
    std::vector<FlowerAsset> flowerAssets;
    std::vector<FlowerInstance> flowers;
    std::unique_ptr<Shader> flowerShader;
    GrassManager* grassManager = nullptr;
    Shader* grassShader = nullptr;
};
