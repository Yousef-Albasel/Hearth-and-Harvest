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
                            const glm::vec3& fogColor, float fogDensity, float fogStart, float fogEnd,
                            float time) {
    if (grassManager && grassShader) {
        grassShader->Bind();
        grassShader->SetUniform3v("cameraPos", cameraPos);
        
        // Lighting
        grassShader->SetUniform3v("lightDirection", sunDirection);
        grassShader->SetUniform3v("lightColor", sunColor);
        grassShader->SetUniform3v("ambientColor", ambientColor);
        
        // Fog
        grassShader->SetUniform3v("fogColor", fogColor);
        grassShader->SetUniform1f("fogDensity", fogDensity);
        grassShader->SetUniform1f("fogStart", fogStart);
        grassShader->SetUniform1f("fogEnd", fogEnd);

        grassManager->Render(*grassShader, view, projection, time);
    }
}

void FoliageManager::SetGrassDensity(float d) {
    if (grassManager) grassManager->SetDensity(d);
}
