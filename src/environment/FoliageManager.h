#pragma once
#include <glm/glm.hpp>
#include "Grass.h"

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
                const glm::vec3& fogColor, float fogDensity, float fogStart, float fogEnd,
                float time);
    
    void SetGrassDensity(float d);
    GrassManager* GetGrassManager() { return grassManager; }

private:
    GrassManager* grassManager = nullptr;
    Shader* grassShader = nullptr;
};
