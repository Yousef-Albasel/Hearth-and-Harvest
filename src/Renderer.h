#pragma once
#include "GL/glew.h"
#include <glm/glm.hpp>
#include <vector>
#include "environment/Terrain.h"
#include "Vendor/Shader.h"
#include "Vendor/Camera.h"
#include "Vendor/Window.h"
#include "character/Character.h"
#include "environment/Surface.h"
#include <map>
#include "NetworkProtocol.h"
#include "Sky.h"
#include "environment/Grass.h"
#include "Water.h"


// Interpolation 
struct RemotePlayerData {
    glm::vec3 targetPosition;
    glm::vec3 previousPosition;
    float targetRotation;
    float previousRotation;
    float interpolationProgress;
};
class GrassManager;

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
    std::map<unsigned int, Character*> remotePlayers;
    void OnNetworkPacket(const PacketHeader* header, const unsigned char* data);
    std::map<unsigned int, RemotePlayerData> remotePlayerData;
    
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
    Terrain* terrain;
    Shader* skyShader;
    Shader* terrainShader;
    Sky sky;
    Water* water;
    Shader* waterShader;
    GrassManager* grassManager;
    Shader* grassShader;
};

