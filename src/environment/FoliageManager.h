#pragma once
#include <glm/glm.hpp>
#include "Grass.h"
#include "FarmState.h"
#include "Vendor/Model/Model.h"
#include <memory>

class Terrain;
class Shader;

class FoliageManager {
public:
    FoliageManager();
    ~FoliageManager();
    
    void Init(Terrain* terrain, const FoliageSettings& settings = {});
    void Refresh(Terrain* terrain);
    void Swap(FoliageManager& other) noexcept;
    
    void Render(const glm::mat4& view, const glm::mat4& projection, 
                const glm::vec3& cameraPos, const glm::vec3& sunDirection, 
                const glm::vec3& sunColor, const glm::vec3& ambientColor,
                float time);
    
    void SetGrassDensity(float d);
    // Areas with no grass or flowers (house floors): centre x, z and half extents, each turned by its yaw.
    void SetClearings(const std::vector<glm::vec4>& areas, const std::vector<float>& yaws);
    GrassManager* GetGrassManager() { return grassManager; }
    const GrassManager* GetGrassManager() const { return grassManager; }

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
        float radius = 0;
        bool visible = true;
        bool cleared = false; // inside a clearing (a house floor)
    };
    void InitFlowers(Terrain* terrain, const FoliageSettings& settings);
    void GenerateFlowers(Terrain* terrain, const FoliageSettings& settings);
    std::vector<FlowerAsset> flowerAssets;
    std::vector<FlowerInstance> flowers;
    std::unique_ptr<Shader> flowerShader;
    GrassManager* grassManager = nullptr;
    std::vector<glm::vec4> clearings;
    std::vector<float> clearingYaws;
    void ApplyClearingsToFlowers();
    Shader* grassShader = nullptr;
};
