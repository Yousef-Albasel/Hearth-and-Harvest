#include "Renderer.h"
#include "imgui/imgui.h"
#include <filesystem>
#include "NetworkManager.h"
#include "FoliageManager.h"
#include <exception>

Renderer::Renderer() 
    : camera(glm::vec3(10.0f, 5.0f, 30.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f))
{
}

Renderer::~Renderer() {
    Clean();
}

void Renderer::Init() {
    std::cout << "Current working directory: " << std::filesystem::current_path() << std::endl;
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);

    character = new Character();
    character->Init();
    character->SetState(CharacterState::Idle);
    character->worldPosition = glm::vec3(0.0f, 30.0f, 0.0f);
    characterShader = new Shader("../src/res/shaders/character.shader");

    terrain = new Terrain();
    terrain->Init(32.0f, 33);
    terrain->SetNoiseParams(0.02f, 4.0f);
    terrain->SetHillParams(0.005f, 30.0f, 2.0f);
    terrain->SetWaterParams(-20.0f, 3.0f);
    
    water = new Water();
    water->Init(-20.0f, 512.0f);
    
    foliage = new FoliageManager();
    foliage->Init(terrain);
    
    terrainShader = new Shader("../src/res/shaders/terrain.shader");
    waterShader = new Shader("../src/res/shaders/water.shader");

    camera.setCameraPos(glm::vec3(10.0f, 5.0f, 30.0f));
    sky.Init();
    skyShader = new Shader("../src/res/shaders/sky.shader");
    
    std::cout << "Scene centered at origin (0, 0, 0)" << std::endl;
    std::cout << "Terrain system initialized" << std::endl;
    std::cout << "Character at: " << character->worldPosition.x << ", " 
              << character->worldPosition.y << ", " << character->worldPosition.z << std::endl;

    // Set up network packet callback
    NetworkManager::Get().SetPacketCallback([this](const PacketHeader* header, const unsigned char* data) {
        this->OnNetworkPacket(header, data);
    });
}

void Renderer::OnNetworkPacket(const PacketHeader* header, const unsigned char* data) {
    if (header->type == PacketType::POSITION_UPDATE) {
        const PositionPacket* pkt = (const PositionPacket*)data;
        unsigned int playerId = pkt->header.playerId;
        
        if (playerId == NetworkManager::Get().GetMyPlayerId()) {
            return;
        }
        
        if (remotePlayers.find(playerId) == remotePlayers.end()) {
            std::cout << "Creating new remote player with ID: " << playerId << std::endl;
            Character* remoteChar = new Character();
            remoteChar->Init();
            remoteChar->SetState(CharacterState::Idle);
            remotePlayers[playerId] = remoteChar;
            
            RemotePlayerData data;
            data.targetPosition = pkt->position;
            data.previousPosition = pkt->position;
            data.targetRotation = pkt->rotationY;
            data.previousRotation = pkt->rotationY;
            data.interpolationProgress = 0.0f;
            remotePlayerData[playerId] = data;
        }
        
        Character* remoteChar = remotePlayers[playerId];
        RemotePlayerData& playerData = remotePlayerData[playerId];
        
        playerData.previousPosition = remoteChar->worldPosition;
        playerData.previousRotation = remoteChar->worldRotation;
        
        playerData.targetPosition = pkt->position;
        playerData.targetRotation = pkt->rotationY;
        playerData.interpolationProgress = 0.0f;
        
        remoteChar->physics.velocity = pkt->velocity;
        remoteChar->animationTime = pkt->animationTime;
        
        CharacterState newState = static_cast<CharacterState>(pkt->animState);
        if (remoteChar->GetCurrentState() != newState) {
            remoteChar->SetState(newState);
        }
        
        remoteChar->physics.isGrounded = pkt->isGrounded;
    }
}

void Renderer::Render() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    
    // Calculate delta time
    static float lastTime = 0.0f;
    float currentTime = glfwGetTime();
    float deltaTime = currentTime - lastTime;
    lastTime = currentTime;
    
    const float maxDeltaTime = 0.1f;
    if (deltaTime > maxDeltaTime) {
        deltaTime = maxDeltaTime;
    }
    
    sky.Update(deltaTime);
    
    // Update character physics
    character->Update(deltaTime);

    // Get terrain height at character position for collision
    float terrainHeight = terrain->GetHeightAt(character->worldPosition.x, character->worldPosition.z);
    const float characterHeightOffset = 1.25f;
    float characterFeetY = character->worldPosition.y - characterHeightOffset;

    if (characterFeetY < terrainHeight) {
        character->worldPosition.y = terrainHeight + characterHeightOffset;
        character->physics.velocity.y = 0.0f;
        character->physics.isGrounded = true;
    } else {
        if(character->physics.velocity.y <= 0.0f) 
            character->physics.isGrounded = false;
    }
    
    // Tree Collision
    AABB charAABB = character->GetAABB();
    TreeInstance* collidedTree = foliage->CheckTreeCollision(charAABB);
    if (collidedTree) {
        glm::vec3 penetration = GetPenetrationVector(charAABB, collidedTree->aabb);
        character->worldPosition += penetration;
        character->physics.ResolveCollision(penetration);
        character->UpdateAABB();
    }
    
    terrain->Update(camera.getCameraPos(), deltaTime);
    foliage->Update(camera.getCameraPos(), terrain);

    glm::mat4 projection = glm::perspective(glm::radians(45.0f), 1280.0f / 720.0f, 0.1f, 1000.0f);
    glm::mat4 view = camera.getViewMatrix();
    glm::vec3 sunDirection = glm::normalize(glm::vec3(0.5f, 0.8f, -0.5f));
    glm::vec3 sunColor = glm::vec3(1.0f, 1.0f, 1.0f);
    glm::vec3 cameraPosition = camera.getCameraPos();

    sky.Render(*skyShader, view, projection, sunDirection);    
    
    terrainShader->Bind();
    terrainShader->SetUniform3v("lightDirection", sunDirection);
    terrainShader->SetUniform3v("lightColor", sunColor);
    terrainShader->SetUniform3v("viewPos", cameraPosition); 
    terrain->Render(*terrainShader, view, projection);
    
    foliage->Render(view, projection, cameraPosition, sunDirection, currentTime);
    
    // Render character
    character->Render(*characterShader, view, projection);
    
    // Render water
    water->Update(deltaTime);
    water->Render(*waterShader, view, projection, cameraPosition);

    // Network update
    NetworkManager::Get().Update();
    
    // Send position updates
    static float networkTimer = 0.0f;
    networkTimer += deltaTime;
    if (networkTimer > 0.05f && NetworkManager::Get().IsConnected()) {
        PositionPacket pkt;
        pkt.header.type = PacketType::POSITION_UPDATE;
        pkt.header.playerId = NetworkManager::Get().GetMyPlayerId();
        pkt.position = character->worldPosition;
        pkt.velocity = character->physics.velocity;
        pkt.rotationY = character->worldRotation;
        pkt.animState = static_cast<NetworkCharacterState>(character->GetCurrentState());
        pkt.animationTime = character->GetAnimationTime();
        pkt.isGrounded = character->IsGrounded();
        
        NetworkManager::Get().SendPacket(&pkt, sizeof(PositionPacket), false);
        networkTimer = 0.0f;
    }

    // Render remote players with interpolation
    const float interpolationSpeed = 10.0f;
    for (auto& [id, remoteChar] : remotePlayers) {
        RemotePlayerData& playerData = remotePlayerData[id];
        
        playerData.interpolationProgress += deltaTime * interpolationSpeed;
        if (playerData.interpolationProgress > 1.0f) {
            playerData.interpolationProgress = 1.0f;
        }
        
        float t = playerData.interpolationProgress;
        remoteChar->worldPosition = glm::mix(playerData.previousPosition, playerData.targetPosition, t);
        
        float rotDiff = playerData.targetRotation - playerData.previousRotation;
        while (rotDiff > glm::pi<float>()) rotDiff -= 2.0f * glm::pi<float>();
        while (rotDiff < -glm::pi<float>()) rotDiff += 2.0f * glm::pi<float>();
        remoteChar->worldRotation = playerData.previousRotation + rotDiff * t;
        
        remoteChar->animationTime += deltaTime;
        remoteChar->sm.Update(deltaTime);
        
        remoteChar->skeleton.ResetPose();
        
        float blendNew = remoteChar->sm.GetBlend();
        float blendOld = remoteChar->sm.GetInverseBlend();

        remoteChar->animations[remoteChar->sm.current]->Apply(
            remoteChar->skeleton.pelvis, remoteChar->skeleton.chest, 
            remoteChar->skeleton.neck, remoteChar->skeleton.head,
            remoteChar->skeleton.leftUpperArm, remoteChar->skeleton.leftForearm, 
            remoteChar->skeleton.leftHand,
            remoteChar->skeleton.rightUpperArm, remoteChar->skeleton.rightForearm, 
            remoteChar->skeleton.rightHand,
            remoteChar->skeleton.leftThigh, remoteChar->skeleton.leftShin, 
            remoteChar->skeleton.leftFoot,
            remoteChar->skeleton.rightThigh, remoteChar->skeleton.rightShin, 
            remoteChar->skeleton.rightFoot,
            remoteChar->animationTime, blendNew
        );

        if (remoteChar->sm.isTransitioning) {
            remoteChar->animations[remoteChar->sm.previous]->Apply(
                remoteChar->skeleton.pelvis, remoteChar->skeleton.chest, 
                remoteChar->skeleton.neck, remoteChar->skeleton.head,
                remoteChar->skeleton.leftUpperArm, remoteChar->skeleton.leftForearm, 
                remoteChar->skeleton.leftHand,
                remoteChar->skeleton.rightUpperArm, remoteChar->skeleton.rightForearm, 
                remoteChar->skeleton.rightHand,
                remoteChar->skeleton.leftThigh, remoteChar->skeleton.leftShin, 
                remoteChar->skeleton.leftFoot,
                remoteChar->skeleton.rightThigh, remoteChar->skeleton.rightShin, 
                remoteChar->skeleton.rightFoot,
                remoteChar->animationTime, blendOld
            );
        }
        
        remoteChar->UpdateAABB();
        remoteChar->Render(*characterShader, view, projection);
    }
}

void Renderer::Clean() {
    delete character;
    delete characterShader;
    delete terrain; 
    delete terrainShader;
    delete foliage;
    
    for (auto& [id, remoteChar] : remotePlayers) {
        delete remoteChar;
    }
    remotePlayers.clear();
    remotePlayerData.clear();
}

void Renderer::processKeyboardInput(GLFWwindow* window, float deltaTime) {
    float adjustedDeltaTime = deltaTime * (movementSpeed / 50.0f);

    static bool f1Pressed = false;
    if (glfwGetKey(window, GLFW_KEY_F1) == GLFW_PRESS && !f1Pressed) {
        showDebugWindow = !showDebugWindow;
        f1Pressed = true;
    }
    if (glfwGetKey(window, GLFW_KEY_F1) == GLFW_RELEASE) {
        f1Pressed = false;
    }

    if (showDebugWindow) {
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
            camera.updateKeyboardInput(adjustedDeltaTime, 0);
        }
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
            camera.updateKeyboardInput(adjustedDeltaTime, 1);
        }
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
            camera.updateKeyboardInput(adjustedDeltaTime, 3);
        }
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
            camera.updateKeyboardInput(adjustedDeltaTime, 2);
        }
        if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) {
            camera.updateKeyboardInput(adjustedDeltaTime, 4);
        }
        if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS) {
            camera.updateKeyboardInput(adjustedDeltaTime, 5);
        }

        glm::vec3 moveDir(0.0f);
        if (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS) {
            moveDir.z -= 1.0f;
        }
        if (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS) {
            moveDir.z += 1.0f;
        }
        if (glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS) {
            moveDir.x -= 1.0f;
        }
        if (glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS) {
            moveDir.x += 1.0f;
        }

        bool isRunning = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
        float moveSpeed = isRunning ? 10.0f : 5.0f;

        character->Move(moveDir, moveSpeed, deltaTime, isRunning);

        static bool spacePressedDebug = false;
        if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS && !spacePressedDebug) {
            character->Jump(15.0f);
            spacePressedDebug = true;
        }
        if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_RELEASE) {
            spacePressedDebug = false;
        }

        static bool f3Pressed = false;
        if (glfwGetKey(window, GLFW_KEY_F3) == GLFW_PRESS && !f3Pressed) {
            enableMouseLook = !enableMouseLook;
            firstMouse = true;
            f3Pressed = true;
        }
        if (glfwGetKey(window, GLFW_KEY_F3) == GLFW_RELEASE) {
            f3Pressed = false;
        }

        if (enableMouseLook) {
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        }
        else {
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        }
    }
    else {
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        glm::vec3 forward = glm::normalize(glm::vec3(camera.getCameraFront().x, 0.0f, camera.getCameraFront().z));
        glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));

        glm::vec3 moveDir(0.0f);
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
            moveDir += forward;
        }
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
            moveDir -= forward;
        }
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
            moveDir -= right;
        }
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
            moveDir += right;
        }
        bool isRunning = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
        float moveSpeed = isRunning ? 10.0f : 5.0f;
        character->Move(moveDir, moveSpeed, deltaTime, isRunning);

        static bool spacePressedGame = false;
        if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS && !spacePressedGame) {
            character->Jump(15.0f);
            spacePressedGame = true;
        }
        if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_RELEASE) {
            spacePressedGame = false;
        }
        
        glm::vec3 cameraOffset = glm::vec3(0.0f, 3.0f, 8.0f);
        glm::vec3 targetCameraPos = character->worldPosition + cameraOffset;
        glm::vec3 currentCameraPos = camera.getCameraPos();
        glm::vec3 smoothedPos = currentCameraPos + (targetCameraPos - currentCameraPos) * deltaTime * 5.0f;
        camera.setCameraPos(smoothedPos);
    }
}

void Renderer::ProcessMouseInput(GLFWwindow* window, const float& dt) {
    glfwGetCursorPos(window, &mouseX, &mouseY);

    float xpos = static_cast<float>(mouseX);
    float ypos = static_cast<float>(mouseY);

    if (firstMouse) {
        lastX = xpos;
        lastY = ypos;
        firstMouse = false;
    }

    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos;

    lastX = xpos;
    lastY = ypos;

    if (showDebugWindow) {
        if (enableMouseLook) {
            camera.updateMouseInput(dt, xoffset * mouseSensitivity, yoffset * mouseSensitivity);
        }
    }
    else {
        camera.updateMouseInput(dt, xoffset * mouseSensitivity, yoffset * mouseSensitivity);
    }
}

void Renderer::RenderDebugUI(float deltaTime) {
    if (!showDebugWindow) return;

    frameCount++;
    fpsTimer += deltaTime;
    if (fpsTimer >= 1.0f) {
        currentFPS = frameCount / fpsTimer;
        frameCount = 0;
        fpsTimer = 0.0f;
    }

    ImGui::Begin("Debug Info", &showDebugWindow);
    
    ImGui::Text("Press F1 to toggle this window");
    ImGui::Separator();

    ImGui::Text("FPS: %.1f", currentFPS);
    ImGui::Text("Frame Time: %.3f ms", deltaTime * 1000.0f);
    ImGui::Separator();

    // Add grass control
    if (ImGui::CollapsingHeader("Grass Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
        static float grassDensity = 40.0f;
        if (ImGui::SliderFloat("Grass Density", &grassDensity, 10.0f, 100.0f)) {
            foliage->SetGrassDensity(grassDensity);
        }
        ImGui::Text("Blades per chunk: %.0f", grassDensity * grassDensity);
    }

    if (ImGui::CollapsingHeader("Network", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("Mode: %s", NetworkManager::Get().IsServer() ? "SERVER" : "CLIENT");
        ImGui::Text("Connected: %s", NetworkManager::Get().IsConnected() ? "YES" : "NO");
        ImGui::Text("My Player ID: %u", NetworkManager::Get().GetMyPlayerId());
        ImGui::Text("Remote Players: %zu", remotePlayers.size());
        
        if (!remotePlayers.empty()) {
            ImGui::Indent();
            for (const auto& [id, player] : remotePlayers) {
                ImGui::Text("Player %u: (%.1f, %.1f, %.1f)", 
                    id, player->worldPosition.x, player->worldPosition.y, player->worldPosition.z);
            }
            ImGui::Unindent();
        }
    }
    if (ImGui::CollapsingHeader("Tree Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
        static float treeDensity = 1.0f;
        if (ImGui::SliderFloat("Tree Density", &treeDensity, 0.5f, 10.0f)) {
            foliage->SetTreeDensity(treeDensity);
        }
        ImGui::Text("Trees per chunk: ~%.0f", treeDensity * treeDensity * 0.5f);
        
        std::vector<TreeInstance*> nearbyTrees = foliage->GetTreesNear(
            character->worldPosition, 10.0f);
        ImGui::Text("Nearby trees (10m): %zu", nearbyTrees.size());
    }

    if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
        glm::vec3 pos = camera.getCameraPos();
        ImGui::Text("Position: (%.1f, %.1f, %.1f)", pos.x, pos.y, pos.z);
        
        glm::vec3 front = camera.getCameraFront();
        ImGui::Text("Front: (%.2f, %.2f, %.2f)", front.x, front.y, front.z);
        
        ImGui::Separator();
        
        if (ImGui::Checkbox("Enable Mouse Look", &enableMouseLook)) {
            firstMouse = true;
        }
        
        ImGui::SliderFloat("Mouse Sensitivity", &mouseSensitivity, 0.01f, 1.0f);
        ImGui::SliderFloat("Movement Speed", &movementSpeed, 10.0f, 200.0f);
    }

    if (ImGui::CollapsingHeader("Character Physics", ImGuiTreeNodeFlags_DefaultOpen)) {
        glm::vec3 pos = character->worldPosition;
        ImGui::Text("Position: (%.2f, %.2f, %.2f)", pos.x, pos.y, pos.z);
        
        glm::vec3 vel = character->physics.velocity;
        ImGui::Text("Velocity: (%.2f, %.2f, %.2f)", vel.x, vel.y, vel.z);
        
        ImGui::Text("Grounded: %s", character->IsGrounded() ? "YES" : "NO");
        
        AABB charAABB = character->GetAABB();
        ImGui::Text("AABB Min: (%.2f, %.2f, %.2f)", charAABB.min.x, charAABB.min.y, charAABB.min.z);
        ImGui::Text("AABB Max: (%.2f, %.2f, %.2f)", charAABB.max.x, charAABB.max.y, charAABB.max.z);
    }

    if (ImGui::CollapsingHeader("Controls")) {
        ImGui::Text("Camera:");
        ImGui::BulletText("WASD - Move");
        ImGui::BulletText("Space - Move Up");
        ImGui::BulletText("Shift - Move Down");
        ImGui::BulletText("Mouse - Look Around (when enabled)");
        ImGui::Separator();
        ImGui::Text("Character:");
        ImGui::BulletText("Arrow Keys - Move Character");
        ImGui::Separator();
        ImGui::Text("Interface:");
        ImGui::BulletText("F1 - Toggle Debug Window");
        ImGui::BulletText("F3 - Toggle Mouse Look");
        ImGui::Separator();
        ImGui::Text("Mouse Look: %s", enableMouseLook ? "ENABLED" : "DISABLED");
    }

    if (ImGui::CollapsingHeader("System")) {
        ImGui::Text("OpenGL Version: %s", glGetString(GL_VERSION));
        ImGui::Text("GLSL Version: %s", glGetString(GL_SHADING_LANGUAGE_VERSION));
    }

    ImGui::End();
}