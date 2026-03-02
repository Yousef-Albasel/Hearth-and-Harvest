#pragma once
#include <GL/glew.h>
#include <glm/glm.hpp>
#include "../Vendor/Shader.h"

class PostProcess {
public:
    PostProcess();
    ~PostProcess();

    void Init(int width, int height);
    void Resize(int width, int height);
    
    void BeginRender();
    void EndRender();

private:
    void InitRenderData();

    GLuint FBO;
    GLuint textureColorBuffer;
    GLuint rbo; // Render Buffer Object for depth/stencil
    
    Shader* screenShader = nullptr;
    GLuint VAO = 0;
    GLuint VBO = 0;
    
    int screenWidth = 1280;
    int screenHeight = 720;
    
    // Post process settings
    float vignetteStrength = 0.0f; // Disabled 
    float contrast = 1.1f;          // Slight boost
    float saturation = 1.2f;        // More vibrant
};
