#pragma once
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include "Camera.h"
#include "Character.h"
#include "Farm.h"
#include "Sky.h"
#include "Vendor/Shader.h"
class NPC;
class FoliageManager;

enum class CameraMode {
    ThirdPerson,
    FirstPerson
};

class Renderer {
public:
    Renderer();
    ~Renderer();

    void Init();
    void Render();
    void Clean();
    
    void processKeyboardInput(GLFWwindow* window, float deltaTime);
    void ProcessMouseInput(GLFWwindow* window, const float& dt);
    
    void RenderDebugUI(float deltaTime);
    
    Camera& GetCamera() { return camera; }

private:
    std::unique_ptr<Character> character;
    Farm *farm = nullptr;
    Sky sky;
    
    std::unique_ptr<Shader> characterShader;
    std::unique_ptr<Shader> terrainShader;
    std::unique_ptr<Shader> skyShader;
    
    // Camera
    Camera camera;
    CameraMode cameraMode = CameraMode::ThirdPerson;
    float cameraDistance = 8.0f;
    float cameraHeight = 1.7f;
    // Input state
    bool showDebugWindow = false;
    bool enableMouseLook = false;
    bool firstMouse = true;
    double mouseX = 0.0, mouseY = 0.0;
    double lastX = 640.0, lastY = 360.0;
    float mouseSensitivity = 0.5f;
    float movementSpeed = 50.0f;
    std::unique_ptr<NPC> npc;

    // Debug stats
    float fpsTimer = 0.0f;
    int frameCount = 0;
    float currentFPS = 0.0f;
    
    // Farm interaction
    bool eKeyPressed = false;
    std::string interactionMessage;
    float interactionMessageTimer = 0.0f;
    
    void RenderFarmHUD();

    // NPC control state
    enum class NPCAction { None, Wander, Plant, Water, Harvest, Idle };
    NPCAction npcCurrentAction = NPCAction::None;
    glm::vec3 npcTargetPosition = glm::vec3(0.0f);
    float npcSpeed = 3.0f;
    bool npcActionFired = false; // prevents Interact from firing every frame
};