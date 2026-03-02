#include "FoliageManager.h"
#include "Terrain.h"
#include "../Vendor/Shader.h"
#include <iostream>

FoliageManager::FoliageManager() {}

FoliageManager::~FoliageManager() {
    delete grassManager;
    delete treeManager;
    delete grassShader;
    delete treeBranchShader;
    delete leafShader;
}

void FoliageManager::Init(Terrain* terrain) {
    grassShader = new Shader("../src/res/shaders/grass.shader");
    treeBranchShader = new Shader("../src/res/shaders/tree_lsystem.shader");
    leafShader = new Shader("../src/res/shaders/leaf.shader");
    
    grassManager = new GrassManager();
    grassManager->Init(200.0f);
    
    treeManager = new TreeManager();
    treeManager->Init(5.0f);
    std::cout << "Foliage systems initialized (L-system trees)" << std::endl;
}

void FoliageManager::Update(const glm::vec3& cameraPos, Terrain* terrain) {
    if (grassManager) grassManager->Update(cameraPos, terrain);
    if (treeManager) treeManager->Update(cameraPos, terrain);
}

void FoliageManager::Render(const glm::mat4& view, const glm::mat4& projection,
                            const glm::vec3& cameraPos, const glm::vec3& sunDirection, 
                            const glm::vec3& sunColor, const glm::vec3& ambientColor,
                            const glm::vec3& fogColor, float fogDensity, float fogStart, float fogEnd,
                            float time, const glm::mat4& lightSpaceMatrix) {
    // Render L-system trees (branches + leaves)
    if (treeManager && treeBranchShader && leafShader) {
        
        treeBranchShader->Bind();
        treeBranchShader->SetUniform3v("u_LightColor", sunColor);
        treeBranchShader->SetUniform3v("u_AmbientColor", ambientColor);
        treeBranchShader->SetUniform3v("fogColor", fogColor);
        treeBranchShader->SetUniform1f("fogDensity", fogDensity);
        treeBranchShader->SetUniform1f("fogStart", fogStart);
        treeBranchShader->SetUniform1f("fogEnd", fogEnd);
        
        leafShader->Bind();
        leafShader->SetUniform3v("u_LightColor", sunColor);
        leafShader->SetUniform3v("u_AmbientColor", ambientColor); 
        leafShader->SetUniform3v("fogColor", fogColor);
        leafShader->SetUniform1f("fogDensity", fogDensity);
        leafShader->SetUniform1f("fogStart", fogStart);
        leafShader->SetUniform1f("fogEnd", fogEnd);
        
        treeManager->Render(*treeBranchShader, *leafShader, view, projection, cameraPos, time, lightSpaceMatrix);
    }
    
    // Render grass
    if (grassManager && grassShader) {
        grassShader->Bind();
        grassShader->SetUniform3v("cameraPos", cameraPos);
        
        // Lighting
        grassShader->SetUniform3v("lightDirection", sunDirection);
        grassShader->SetUniform3v("lightColor", sunColor);
        grassShader->SetUniform3v("ambientColor", ambientColor);
        
        // Shadows
        grassShader->SetUniformMat4f("u_LightSpaceMatrix", lightSpaceMatrix);
        grassShader->SetUniform1i("u_ShadowMap", 1); // Texture unit 1 is bound in Renderer::Render
        
        // Fog
        grassShader->SetUniform3v("fogColor", fogColor);
        grassShader->SetUniform1f("fogDensity", fogDensity);
        grassShader->SetUniform1f("fogStart", fogStart);
        grassShader->SetUniform1f("fogEnd", fogEnd);

        grassManager->Render(*grassShader, view, projection, time);
    }
}

void FoliageManager::RenderShadow(Shader& shadowShader, const glm::mat4& lightSpaceMatrix) {
    if (treeManager) {
        treeManager->RenderShadow(shadowShader, lightSpaceMatrix);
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

void FoliageManager::SetLeafDensity(float d) {
    if (treeManager) treeManager->SetLeafDensity(d);
}
