#pragma once
#include "GL/glew.h"
#include <glm/glm.hpp>
#include <vector>
#include "Vendor/Shader.h"
#include "Vendor/Camera.h"
#include "Vendor/Window.h"
#include "character/Character.h"
#include "environment/Surface.h"

class Renderer
{
    float lastX = 800 / 2.0f;
    float lastY = 600/ 2.0f;
    double mouseX=0.0, mouseY=0.0;
    float rotationAngle = 0.0f;
    bool firstMouse = true;
    Camera camera{ glm::vec3(150.f, 0.f, 30.f), glm::vec3(0.f, 0.f, 1.f), glm::vec3(0.f, 1.f, 0.f) };
    bool showDebugWindow = true;
    float mouseSensitivity = 0.1f;
    float movementSpeed = 50.0f;
    int frameCount = 0;
    float fpsTimer = 0.0f;
    float currentFPS = 0.0f;
    bool enableMouseLook = false;
    
public:

    Renderer() {};
    ~Renderer() {
        Clean();
    };
 
    void Init();
    void Render();
    void Clean();
    void processKeyboardInput(GLFWwindow* window, float deltaTime);
    void ProcessMouseInput(GLFWwindow* window,const float &dt);
    void RenderDebugUI(float deltaTime);

private:
    Character* character;
    Shader* characterShader;
    Surface* surface;
    Shader* surfaceShader;
};

