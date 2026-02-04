#include "FoliageManager.h"
#include "Terrain.h"
#include "../Vendor/Shader.h"
#include "../Vendor/Model.h"
#include <iostream>

FoliageManager::FoliageManager() {}

FoliageManager::~FoliageManager() {
    delete grassManager;
    delete treeManager;
    delete grassShader;
    delete treeShader;
    for (int i = 0; i < treeModelCount; ++i) {
        delete treeModels[i];
    }
}

void FoliageManager::Init(Terrain* terrain) {
    grassShader = new Shader("../src/res/shaders/grass.shader");
    treeShader = new Shader("../src/res/shaders/tree.shader");
    
    std::cout << "Loading tree models..." << std::endl;
    treeModels[0] = new Model("../src/res/assets/tree1.fbx", glm::vec3(-90.0f, 0.0f, 0.0f));
    treeModelCount = 1;
    std::cout << "Tree model loaded successfully" << std::endl;
    
    grassManager = new GrassManager();
    grassManager->Init(100.0f);
    
    treeManager = new TreeManager();
    treeManager->Init(5.0f, treeModels, treeModelCount);
    std::cout << "Foliage systems initialized" << std::endl;
}

void FoliageManager::Update(const glm::vec3& cameraPos, Terrain* terrain) {
    if (grassManager) grassManager->Update(cameraPos, terrain);
    if (treeManager) treeManager->Update(cameraPos, terrain);
}

void FoliageManager::Render(const glm::mat4& view, const glm::mat4& projection,
                            const glm::vec3& cameraPos, const glm::vec3& sunDirection, float time) {
    if (treeManager && treeShader) {
        treeShader->Bind();
        treeShader->SetUniform3v("lightDirection", sunDirection);
        treeShader->SetUniform3v("lightColor", glm::vec3(1.0f));
        treeShader->SetUniform3v("viewPos", cameraPos);
        treeShader->SetUniform1i("hasTexture", 1);
        treeShader->SetUniform3v("fogColor", glm::vec3(0.7f, 0.8f, 0.9f));
        treeShader->SetUniform1f("fogDensity", 0.015f);
        treeShader->SetUniform1f("fogStart", 50.0f);
        treeShader->SetUniform1f("fogEnd", 200.0f);
        treeShader->SetUniform1i("fogType", 0);
        treeManager->Render(*treeShader, view, projection);
    }
    
    if (grassManager && grassShader) {
        grassShader->Bind();
        grassShader->SetUniform3v("cameraPos", cameraPos);
        grassManager->Render(*grassShader, view, projection, time);
    }
}

TreeInstance* FoliageManager::CheckTreeCollision(const AABB& testAABB) {
    if (treeManager) return treeManager->CheckCollision(testAABB);
    return nullptr;
}

std::vector<TreeInstance*> FoliageManager::GetTreesNear(const glm::vec3& pos, float radius) {
    if (treeManager) return treeManager->GetTreesNear(pos, radius);
    return {};
}

void FoliageManager::SetGrassDensity(float d) {
    if (grassManager) grassManager->SetDensity(d);
}

void FoliageManager::SetTreeDensity(float d) {
    if (treeManager) treeManager->SetDensity(d);
}
