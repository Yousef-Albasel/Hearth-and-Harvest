#include "Renderer.h"
#include "imgui/imgui.h"
#include <filesystem>
#include "FoliageManager.h"
#include <cmath>
#include <exception>
#include <algorithm>
#include "NPC/NPC.h"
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

    modelShader = std::make_unique<Shader>("../src/res/shaders/model.shader");

    farm = new Farm();
    farm->Init(32,2.0f);
    
    terrainShader = std::make_unique<Shader>("../src/res/shaders/terrain.shader");

    player.SetPosition(glm::vec3(0.0f, farm->GetHeightAt(0.0f, 6.0f), 6.0f));
    player.Update(0.0f, farm->GetHeightAt(0.0f, 6.0f));
    camera.setCameraPos(player.GetEyePosition());
    sky.Init();
    skyShader = std::make_unique<Shader>("../src/res/shaders/sky.shader");


    npc = std::make_unique<NPC>();

    npc->Init();
    npc->worldPosition = glm::vec3(0.0f, 5.0f, 0.0f);
    npc->worldRotation = 0.0f;

    
    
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
    farm->Update(deltaTime);
    
    if (interactionMessageTimer > 0.0f) {
        interactionMessageTimer -= deltaTime;
        if (interactionMessageTimer <= 0.0f) {
            interactionMessage.clear();
        }
    }
    
    if (!showDebugWindow) {
        const auto position = player.GetPosition();
        player.Update(deltaTime, farm->GetHeightAt(position.x, position.z));
        camera.setCameraPos(player.GetEyePosition());
    }
    
    if (npc) {
        npc->Update(deltaTime);
        farm->ResolveTerrainCollision(npc->worldPosition, npc->physics);
        npc->UpdateAABB();
    }

    glm::mat4 projection = glm::perspective(glm::radians(45.0f), 1280.0f / 720.0f, 0.1f, 1000.0f);
    glm::mat4 view = camera.getViewMatrix();
    glm::vec3 sunDirection = glm::normalize(glm::vec3(0.5f, 0.8f, -0.5f));
    glm::vec3 sunColor = glm::vec3(1.1f, 0.95f, 0.8f); 
    glm::vec3 ambientColor = glm::vec3(0.35f, 0.4f, 0.55f);

    glm::vec3 cameraPosition = camera.getCameraPos();

    sky.Render(*skyShader, view, projection, sunDirection);    
    
    terrainShader->Bind();
    terrainShader->SetUniform3v("lightDirection", sunDirection);
    terrainShader->SetUniform3v("lightColor", sunColor);
    terrainShader->SetUniform3v("ambientColor", ambientColor);
    terrainShader->SetUniform3v("viewPos", cameraPosition);
    
    float time = (float)glfwGetTime();
    farm->Render(*terrainShader, view, projection, cameraPosition, sunDirection, sunColor, ambientColor, time);
                   
    
    if (npc) {
        modelShader->Bind();
        modelShader->SetUniformMat4f("view", view);
        modelShader->SetUniformMat4f("projection", projection);
        npc->Render(*modelShader, view, projection);

        // Dispatch current NPC action
        if (npcCurrentAction != NPCAction::None) npc->previewAnimation.clear();
        switch (npcCurrentAction) {
        case NPCAction::Plant:
            npc->Plant(farm, npcTargetPosition, npcSpeed, deltaTime);
            break;
        case NPCAction::Water:
            npc->Water(farm, npcTargetPosition, npcSpeed, deltaTime);
            break;
        case NPCAction::Harvest:
            npc->Harvest(farm, npcTargetPosition, npcSpeed, deltaTime);
            break;
        case NPCAction::Wander:
            npc->Wander(npcTargetPosition, npcSpeed, deltaTime);
            break;
        case NPCAction::Idle:
            npc->Idle();
            npcCurrentAction = NPCAction::None;
            break;
        default:
            break;
        }
    }

    RenderFarmHUD();
}

void Renderer::RenderFarmHUD()
{
    if (showDebugWindow) return;
    float px = player.GetPosition().x;
    float pz = player.GetPosition().z;
    
    bool onFarm = farm->IsOnFarmPlot(px, pz);
    
    if (onFarm || !interactionMessage.empty())
    {
        // Position HUD at bottom center of screen
        ImVec2 windowSize(350, 0);
        ImGui::SetNextWindowPos(ImVec2(640 - windowSize.x * 0.5f, 600), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(windowSize.x, 0), ImGuiCond_Always);
        
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.65f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.4f, 0.7f, 0.3f, 0.8f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 10));
        
        ImGui::Begin("FarmHUD", nullptr, 
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | 
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_AlwaysAutoResize);
        
        if (onFarm)
        {
            std::string status = farm->GetTileStatusText(px, pz);
            std::string hint = farm->GetInteractionHint(px, pz);
            
            if (!status.empty())
            {
                // Status with colored icon
                TileType type = farm->GetTileTypeAt(px, pz);
                ImVec4 statusColor;
                const char* icon = "";
                
                switch (type)
                {
                case TileType::Plot:     statusColor = ImVec4(0.7f, 0.5f, 0.3f, 1.0f); icon = "[ ]"; break;
                case TileType::Seeded:   statusColor = ImVec4(0.9f, 0.8f, 0.4f, 1.0f); icon = "[.]"; break;
                case TileType::Watered:  statusColor = ImVec4(0.4f, 0.6f, 0.9f, 1.0f); icon = "[~]"; break;
                case TileType::Growing:  statusColor = ImVec4(0.5f, 0.8f, 0.4f, 1.0f); icon = "[^]"; break;
                case TileType::Grown:    statusColor = ImVec4(0.9f, 0.85f, 0.3f, 1.0f); icon = "[*]"; break;
                case TileType::Withered: statusColor = ImVec4(0.7f, 0.4f, 0.3f, 1.0f); icon = "[x]"; break;
                default: statusColor = ImVec4(1, 1, 1, 1); icon = ""; break;
                }
                
                ImGui::TextColored(statusColor, "%s %s", icon, status.c_str());
            }
            
            if (!hint.empty())
            {
                ImGui::TextColored(ImVec4(0.8f, 0.9f, 0.8f, 0.9f), "%s", hint.c_str());
            }
        }
        
        // Show interaction message (fades out)
        if (!interactionMessage.empty() && interactionMessageTimer > 0.0f)
        {
            float alpha = std::min(interactionMessageTimer / 0.5f, 1.0f);
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, alpha), "%s", interactionMessage.c_str());
        }
        
        ImGui::End();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(2);
    }
}

void Renderer::Clean() {
    npc.reset();

    modelShader.reset();
    terrainShader.reset();
    skyShader.reset();

    delete farm;
    farm = nullptr;
}

void Renderer::processKeyboardInput(GLFWwindow* window, float deltaTime) {
    deltaTime = std::clamp(deltaTime, 0.0f, 0.1f);
    static bool f1Pressed = false, f3Pressed = false, spacePressed = false;
    const bool f1Down = glfwGetKey(window, GLFW_KEY_F1) == GLFW_PRESS;
    if (f1Down && !f1Pressed) {
        showDebugWindow = !showDebugWindow;
        firstMouse = true;
    }
    f1Pressed = f1Down;

    const bool f3Down = glfwGetKey(window, GLFW_KEY_F3) == GLFW_PRESS;
    if (showDebugWindow && f3Down && !f3Pressed) {
        enableMouseLook = !enableMouseLook;
        firstMouse = true;
    }
    f3Pressed = f3Down;
    const int cursor = !showDebugWindow || enableMouseLook ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL;
    if (glfwGetInputMode(window, GLFW_CURSOR) != cursor) {
        glfwSetInputMode(window, GLFW_CURSOR, cursor);
        firstMouse = true;
    }

    const bool spaceDown = glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
    if (showDebugWindow) {
        // F1 keeps the existing detached free-roam camera. The gameplay
        // controller stays parked; no hidden player animation is updated.
        if (!ImGui::GetIO().WantCaptureKeyboard) {
            const float step = deltaTime * movementSpeed / 50.0f;
            if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) camera.updateKeyboardInput(step, 0);
            if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) camera.updateKeyboardInput(step, 1);
            if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) camera.updateKeyboardInput(step, 3);
            if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) camera.updateKeyboardInput(step, 2);
            if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) camera.updateKeyboardInput(step, 4);
            if (spaceDown) camera.updateKeyboardInput(step, 5);
        }
    } else {
        glm::vec3 forward(camera.getCameraFront().x, 0.0f, camera.getCameraFront().z);
        if (glm::length(forward) > 0.0001f) forward = glm::normalize(forward);
        const auto right = glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f));
        glm::vec3 direction(0.0f);
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) direction += forward;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) direction -= forward;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) direction -= right;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) direction += right;
        const bool running = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
        player.Move(direction, running ? 10.0f : 5.0f, deltaTime);
        if (spaceDown && !spacePressed) player.Jump();
    }
    spacePressed = spaceDown;

    const bool interactDown = glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS;
    if (!showDebugWindow && interactDown && !eKeyPressed) {
        const auto position = player.GetPosition();
        const auto result = farm->Interact(position.x, position.z);
        if (!result.message.empty()) {
            interactionMessage = result.message;
            interactionMessageTimer = 2.5f;
        }
    }
    eKeyPressed = interactDown;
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
    
    ImGui::Text("Free-roam camera - F1 returns to first person");
    ImGui::Separator();

    ImGui::Text("FPS: %.1f", currentFPS);
    ImGui::Text("Frame Time: %.3f ms", deltaTime * 1000.0f);
    ImGui::Separator();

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

    if (ImGui::CollapsingHeader("First-Person Controller")) {
        const auto pos = player.GetPosition();
        const auto vel = player.GetVelocity();
        ImGui::Text("Feet: (%.2f, %.2f, %.2f)", pos.x, pos.y, pos.z);
        ImGui::Text("Velocity: (%.2f, %.2f, %.2f)", vel.x, vel.y, vel.z);
        ImGui::Text("Grounded: %s", player.IsGrounded() ? "YES" : "NO");
        ImGui::TextWrapped("Controller paused while the free-roam camera is active.");
    }

    if (ImGui::CollapsingHeader("Farm Status", ImGuiTreeNodeFlags_DefaultOpen)) {
        float px = player.GetPosition().x;
        float pz = player.GetPosition().z;
        bool onFarm = farm->IsOnFarmPlot(px, pz);
        ImGui::Text("On Farm Plot: %s", onFarm ? "YES" : "NO");
        
        if (onFarm) {
            std::string status = farm->GetTileStatusText(px, pz);
            std::string hint = farm->GetInteractionHint(px, pz);
            ImGui::Text("Plot Status: %s", status.c_str());
            ImGui::Text("Action: %s", hint.c_str());
        }
    }

    if (npc && ImGui::CollapsingHeader("NPC Controls", ImGuiTreeNodeFlags_DefaultOpen)) {
        glm::vec3 npcPos = npc->worldPosition;
        ImGui::Text("Position: (%.2f, %.2f, %.2f)", npcPos.x, npcPos.y, npcPos.z);
        
        const char* stateNames[] = { "Idle", "Walking", "Running", "UsingTool", "Jumping" };
        int stateIdx = (int)npc->GetCurrentState();
        if (stateIdx >= 0 && stateIdx < 5)
            ImGui::Text("State: %s", stateNames[stateIdx]);

        ImGui::Separator();
        ImGui::Text("Target Position:");
        ImGui::DragFloat3("##npc_target", &npcTargetPosition.x, 0.5f);
        ImGui::SliderFloat("Speed##npc", &npcSpeed, 1.0f, 15.0f);
        ImGui::Separator();

        static int farmTileX = 0, farmTileZ = 0;
        ImGui::Text("Pick Farm Tile (relative):");
        ImGui::SliderInt("Tile X##npc", &farmTileX, 0, 3);
        ImGui::SliderInt("Tile Z##npc", &farmTileZ, 0, 3);
        if (ImGui::Button("Set Target to Tile")) {
            float halfSize = 32.0f;
            float tileSize = 2.0f;
            int baseTileX = 16 - 2;
            int baseTileZ = 16 - 2;
            npcTargetPosition.x = -halfSize + (baseTileX + farmTileX) * tileSize + tileSize * 0.5f;
            npcTargetPosition.z = -halfSize + (baseTileZ + farmTileZ) * tileSize + tileSize * 0.5f;
            npcTargetPosition.y = farm->GetHeightAt(npcTargetPosition.x, npcTargetPosition.z) + 1.25f;
        }

        ImGui::Separator();
        ImGui::Text("Actions:");
        if (ImGui::Button("Plant##npc"))  { npcCurrentAction = NPCAction::Plant;   npcActionFired = false; }
        ImGui::SameLine();
        if (ImGui::Button("Water##npc"))  { npcCurrentAction = NPCAction::Water;   npcActionFired = false; }
        ImGui::SameLine();
        if (ImGui::Button("Harvest##npc")){ npcCurrentAction = NPCAction::Harvest; npcActionFired = false; }
        if (ImGui::Button("Wander##npc")) { npcCurrentAction = NPCAction::Wander;  npcActionFired = false; }
        ImGui::SameLine();
        if (ImGui::Button("Idle##npc"))   { npcCurrentAction = NPCAction::Idle;    npcActionFired = false; }
        ImGui::SameLine();
        if (ImGui::Button("Stop##npc"))   { npcCurrentAction = NPCAction::None; npc->Idle(); }

        const char* actionLabel = "None";
        switch (npcCurrentAction) {
        case NPCAction::Plant:   actionLabel = "Plant";   break;
        case NPCAction::Water:   actionLabel = "Water";   break;
        case NPCAction::Harvest: actionLabel = "Harvest"; break;
        case NPCAction::Wander:  actionLabel = "Wander";  break;
        case NPCAction::Idle:    actionLabel = "Idle";    break;
        default: break;
        }
        ImGui::Text("Current Action: %s", actionLabel);

        ImGui::Separator();
        ImGui::Text("Model:");

        // Model type selector
        const char* modelNames[(int)ModelType::COUNT];
        for (int i = 0; i < (int)ModelType::COUNT; i++) {
            modelNames[i] = GetModelTypeName((ModelType)i);
        }
        if (ImGui::Combo("Character Model", &npcSelectedModel, modelNames, (int)ModelType::COUNT)) {
            npc->LoadModel((ModelType)npcSelectedModel);
        }

        bool useModel = npc->IsUsingModel();
        if (ImGui::Checkbox("Use 3D Model (vs Skeleton)", &useModel)) {
            npc->SetUseModel(useModel);
        }

        if (npc->HasBones()) {
            int boneCount = npc->IsUsingModel() && npc->characterModel ? npc->characterModel->GetBoneCount() : 0;
            ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "Bones: %d (animation mapped)", boneCount);
            if (ImGui::Button("Reload Animations")) {
                npc->characterModel->ReloadAnimations();
                if (!npc->characterModel->HasAnimation(npc->previewAnimation)) npc->previewAnimation.clear();
                npc->previewTime = 0.0f;
            }
            const auto clipNames = npc->characterModel->GetAnimationNames();
            static std::string selectedClip = "Walking";
            if (!clipNames.empty() && !npc->characterModel->HasAnimation(selectedClip))
                selectedClip = clipNames.front();
            if (ImGui::BeginCombo("Animation", clipNames.empty() ? "No clips loaded" : selectedClip.c_str())) {
                for (const auto& name : clipNames) {
                    if (ImGui::Selectable(name.c_str(), name == selectedClip)) selectedClip = name;
                }
                ImGui::EndCombo();
            }
            if (!clipNames.empty()) {
                ImGui::SliderFloat("Playback Speed", &npc->previewSpeed, 0.1f, 2.0f, "%.2fx");
                ImGui::Checkbox("Loop Preview", &npc->previewLoop);
                if (ImGui::Button("Play Animation")) {
                    npcCurrentAction = NPCAction::None;
                    npc->Idle();
                    npc->previewAnimation = selectedClip;
                    npc->previewTime = 0.0f;
                }
                ImGui::SameLine();
                if (ImGui::Button("Stop Preview")) npc->previewAnimation.clear();
            }
            if (!npc->previewAnimation.empty()) ImGui::Text("Preview: %s", npc->previewAnimation.c_str());
            ImGui::TextWrapped("Add compatible FBX clips to people_unity/animations, then Reload Animations.");
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f), "No bones found - static render");
        }
    }

    if (ImGui::CollapsingHeader("Controls")) {
        ImGui::Text("First person:");
        ImGui::BulletText("WASD - Move");
        ImGui::BulletText("Space - Jump");
        ImGui::BulletText("Shift - Run");
        ImGui::BulletText("Mouse - Look Around");
        ImGui::Separator();
        ImGui::Text("Farming:");
        ImGui::BulletText("E - Interact with farm plot");
        ImGui::BulletText("Walk to farm area near center");
        ImGui::Separator();
        ImGui::Text("Interface:");
        ImGui::BulletText("F1 - Free-roam camera / first person");
        ImGui::BulletText("Free roam: WASD move, Space up, Shift down");
        ImGui::BulletText("F3 - Mouse look in free roam");
    }

    if (ImGui::CollapsingHeader("System")) {
        ImGui::Text("OpenGL Version: %s", glGetString(GL_VERSION));
        ImGui::Text("GLSL Version: %s", glGetString(GL_SHADING_LANGUAGE_VERSION));
    }

    ImGui::End();
}
