#pragma once
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <map>
#include "Camera.h"
#include "Character.h"
#include "Terrain.h"
#include "Water.h"
#include "Sky.h"
#include "Vendor/Shader.h"
#include "NetworkProtocol.h"

class Shader;
class FoliageManager;

struct RemotePlayerData {
    glm::vec3 targetPosition;
    glm::vec3 previousPosition;
    float targetRotation;
    float previousRotation;
    float interpolationProgress;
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
    
    void OnNetworkPacket(const PacketHeader* header, const unsigned char* data);
    
    Camera& GetCamera() { return camera; }

private:
    Character* character = nullptr;
    Terrain* terrain = nullptr;
    Water* water = nullptr;
    Sky sky;
    FoliageManager* foliage = nullptr;
    
    Shader* characterShader = nullptr;
    Shader* terrainShader = nullptr;
    Shader* waterShader = nullptr;
    Shader* skyShader = nullptr;
    
    // Remote players (multiplayer)
    std::map<unsigned int, Character*> remotePlayers;
    std::map<unsigned int, RemotePlayerData> remotePlayerData;
    
    // Camera
    Camera camera;
    
    // Input state
    bool showDebugWindow = false;
    bool enableMouseLook = false;
    bool firstMouse = true;
    double mouseX = 0.0, mouseY = 0.0;
    double lastX = 640.0, lastY = 360.0;
    float mouseSensitivity = 0.1f;
    float movementSpeed = 50.0f;
    
    // Debug stats
    float fpsTimer = 0.0f;
    int frameCount = 0;
    float currentFPS = 0.0f;
};