#pragma once
#include <glm/glm.hpp>
#include "Grass.h"
#include "Tree.h"

class Terrain;
class Shader;
class Model;

class FoliageManager {
public:
    FoliageManager();
    ~FoliageManager();
    
    void Init(Terrain* terrain);
    void Update(const glm::vec3& cameraPos, Terrain* terrain);
    void Render(const glm::mat4& view, const glm::mat4& projection, 
                const glm::vec3& cameraPos, const glm::vec3& sunDirection, float time);
    
    TreeInstance* CheckTreeCollision(const AABB& testAABB);
    std::vector<TreeInstance*> GetTreesNear(const glm::vec3& pos, float radius);
    
    void SetGrassDensity(float d);
    void SetTreeDensity(float d);
    
    GrassManager* GetGrassManager() { return grassManager; }
    TreeManager* GetTreeManager() { return treeManager; }

private:
    GrassManager* grassManager = nullptr;
    TreeManager* treeManager = nullptr;
    
    Shader* grassShader = nullptr;
    Shader* treeShader = nullptr;
    
    Model* treeModels[3] = {nullptr, nullptr, nullptr};
    int treeModelCount = 0;
};
