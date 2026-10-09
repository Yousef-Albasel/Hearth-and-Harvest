#include "FoliageManager.h"
#include "Terrain.h"
#include "../Vendor/Shader.h"
#include <iostream>

FoliageManager::FoliageManager() {}

FoliageManager::~FoliageManager() {
    delete grassManager;
    delete grassShader;
}

void FoliageManager::Init(Terrain* terrain) {
    grassShader = new Shader("../src/res/shaders/grass.shader");
    
    grassManager = new GrassManager();
    grassManager->Init(200.0f, terrain);
    
    std::cout << "Foliage system initialized (grass only)" << std::endl;
}

void FoliageManager::Render(const glm::mat4& view, const glm::mat4& projection,
                            const glm::vec3& cameraPos, const glm::vec3& sunDirection, 
                            const glm::vec3& sunColor, const glm::vec3& ambientColor,
                            float time) {
    if (grassManager && grassShader) {
        grassShader->Bind();
        grassShader->SetUniform3v("cameraPos", cameraPos);
        
        // Lighting
        grassShader->SetUniform3v("lightDirection", sunDirection);
        grassShader->SetUniform3v("lightColor", sunColor);
        grassShader->SetUniform3v("ambientColor", ambientColor);

        grassManager->Render(*grassShader, view, projection, time);
    }
}

void FoliageManager::SetGrassDensity(float d) {
    if (grassManager) grassManager->SetDensity(d);
}
