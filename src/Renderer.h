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
#include "Vendor/Model.h"
#include "NetworkProtocol.h"
#include "engine/Inventory.h"
#include "engine/WorldItem.h"

class Shader;
#include "engine/PostProcess.h"

class Shader;
class FoliageManager;

enum class CameraMode {
    ThirdPerson,
    FirstPerson
};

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
    void InitShadowMap();
    void RenderShadowPass();
    
    Character* character = nullptr;
    Terrain* terrain = nullptr;
    Water* water = nullptr;
    Sky sky;
    FoliageManager* foliage = nullptr;
    
    Shader* characterShader = nullptr;
    Shader* terrainShader = nullptr;
    Shader* waterShader = nullptr;
    Shader* skyShader = nullptr;
    
    PostProcess* postProcess = nullptr;
    
    // Shadow mapping
    Shader* shadowDepthShader = nullptr;
    GLuint shadowMapFBO = 0;
    GLuint shadowMapTexture = 0;
    glm::mat4 lightSpaceMatrix;
    const unsigned int SHADOW_WIDTH = 2048;
    const unsigned int SHADOW_HEIGHT = 2048;
    
    // Remote players (multiplayer)
    std::map<unsigned int, Character*> remotePlayers;
    std::map<unsigned int, RemotePlayerData> remotePlayerData;
    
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
    float mouseSensitivity = 0.1f;
    float movementSpeed = 50.0f;
    
    // Debug stats
    float fpsTimer = 0.0f;
    int frameCount = 0;
    float currentFPS = 0.0f;
    
    // Inventory & Items
    Inventory* playerInventory = nullptr;
    std::vector<WorldItem*> worldItems;
    Model* pitchforkModel = nullptr;
    Shader* itemShader = nullptr;
    float pickupRange = 3.0f;
};