#pragma once
#include <glm/glm.hpp>
#include "Grass.h"
#include "Tree.h"

class Terrain;
class Shader;

class FoliageManager {
public:
    FoliageManager();
    ~FoliageManager();
    
    void Init(Terrain* terrain);
    void Update(const glm::vec3& cameraPos, Terrain* terrain);
    
    void Render(const glm::mat4& view, const glm::mat4& projection, 
                const glm::vec3& cameraPos, const glm::vec3& sunDirection, 
                const glm::vec3& sunColor, const glm::vec3& ambientColor,
                const glm::vec3& fogColor, float fogDensity, float fogStart, float fogEnd,
                float time, const glm::mat4& lightSpaceMatrix);
    void RenderShadow(Shader& shadowShader, const glm::mat4& lightSpaceMatrix);
    
    TreeInstance* CheckTreeCollision(const AABB& testAABB);
    std::vector<TreeInstance*> GetTreesNear(const glm::vec3& pos, float radius);
    
    void SetGrassDensity(float d);
    void SetTreeDensity(float d);
    void SetLeafDensity(float d);
    
    GrassManager* GetGrassManager() { return grassManager; }
    TreeManager* GetTreeManager() { return treeManager; }

private:
    GrassManager* grassManager = nullptr;
    TreeManager* treeManager = nullptr;
    
    Shader* grassShader = nullptr;
    Shader* treeBranchShader = nullptr;
    Shader* leafShader = nullptr;
};
