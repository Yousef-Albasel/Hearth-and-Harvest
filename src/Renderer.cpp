#include "Renderer.h"
#include "imgui/imgui.h"
#include "engine/Inventory.h"
#include "engine/WorldItem.h"
#include <filesystem>
#include "NetworkManager.h"
#include "FoliageManager.h"
#include <cmath>
#include <exception>

// File-scope hand attachment tuning params (shared between Render and DebugUI)
static float handOffX = 0.004f, handOffY = 0.243f, handOffZ = 1.583f;
static float handRotX = -10.0f, handRotY = 0.0f;
static float handScale = 0.359f;

// Increase shadow resolution for better quality
#undef SHADOW_WIDTH
#undef SHADOW_HEIGHT
const unsigned int SHADOW_WIDTH = 4096;
const unsigned int SHADOW_HEIGHT = 4096;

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
    
    // Initialize shadow mapping
    InitShadowMap();
    
    // Initialize Post Processing
    postProcess = new PostProcess();
    int width, height;
    // Assuming we can get window size, or usage hardcoded 1280x720 as seen in projection
    // Ideally we should pass window to Init, but for now:
    postProcess->Init(1280, 720);
    
    // Initialize Inventory
    playerInventory = new Inventory();
    
    // Load pitchfork model
    pitchforkModel = new Model("../src/res/assets/pitchfork.obj");
    itemShader = new Shader("../src/res/shaders/item.shader");
    
    // Spawn some pitchforks in the world near spawn
    glm::vec3 spawnPositions[] = {
        glm::vec3(2.0f, 30.0f, 2.0f),
        glm::vec3(-3.0f, 30.0f, 0.0f),
        glm::vec3(0.0f, 30.0f, -3.0f)
    };
    
    for (int i = 0; i < 3; i++) {
        WorldItem* item = new WorldItem();
        item->Init(pitchforkModel, ItemType::Pitchfork, spawnPositions[i], 0.2f);
        worldItems.push_back(item);
    }
    
    std::cout << "Inventory and item system initialized" << std::endl;
}

void Renderer::InitShadowMap() {
    // Create shadow depth shader
    shadowDepthShader = new Shader("../src/res/shaders/shadow_depth.shader");
    
    // Create framebuffer for shadow map
    glGenFramebuffers(1, &shadowMapFBO);
    
    // Create depth texture
    glGenTextures(1, &shadowMapTexture);
    glBindTexture(GL_TEXTURE_2D, shadowMapTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, SHADOW_WIDTH, SHADOW_HEIGHT, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);
    
    // Attach depth texture to framebuffer
    glBindFramebuffer(GL_FRAMEBUFFER, shadowMapFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowMapTexture, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    
    std::cout << "Shadow map initialized (" << SHADOW_WIDTH << "x" << SHADOW_HEIGHT << ")" << std::endl;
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

void Renderer::RenderShadowPass() {
    // Save current viewport
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    
    // Bind shadow framebuffer and render
    glViewport(0, 0, SHADOW_WIDTH, SHADOW_HEIGHT);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowMapFBO);
    glClear(GL_DEPTH_BUFFER_BIT);
    
    // Enable front-face culling to reduce shadow acne
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT);
    
    shadowDepthShader->Bind();
    shadowDepthShader->SetUniformMat4f("u_LightSpaceMatrix", lightSpaceMatrix);
    
    // Render trees to shadow map (they cast shadows on terrain)
    foliage->RenderShadow(*shadowDepthShader, lightSpaceMatrix);
    
    // Restore culling
    glCullFace(GL_BACK);
    
    // Unbind framebuffer, restore viewport
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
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
    
    // Update world items
    for (auto* item : worldItems) {
        if (item->IsActive()) {
            item->Update(deltaTime, terrain);
        }
    }

    glm::mat4 projection = glm::perspective(glm::radians(45.0f), 1280.0f / 720.0f, 0.1f, 1000.0f);
    glm::mat4 view = camera.getViewMatrix();
    glm::vec3 sunDirection = glm::normalize(glm::vec3(0.5f, 0.8f, -0.5f));
    // Warm sun color (golden)
    glm::vec3 sunColor = glm::vec3(1.1f, 0.95f, 0.8f); 
    // Cool ambient color (brighter blue)
    glm::vec3 ambientColor = glm::vec3(0.35f, 0.4f, 0.55f);

    glm::vec3 cameraPosition = camera.getCameraPos();

    // Calculate light space matrix with stabilization
    glm::vec3 lightDir = glm::normalize(sunDirection);
    
    // Stabilize shadow map (snap to texels)
    float orthoSize = 100.0f;
    float shadowTexelSize = (orthoSize * 2.0f) / SHADOW_WIDTH;
    
    // Stabilize shadow map by snapping projection to texels (Light Space Snapping)
    glm::vec3 lightPos = cameraPosition + lightDir * 80.0f;
    glm::mat4 lightView = glm::lookAt(lightPos, cameraPosition, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 lightProj = glm::ortho(-orthoSize, orthoSize, -orthoSize, orthoSize, 1.0f, 200.0f);
    
    // Shadow swimming fix - Snap to texel grid
    glm::mat4 shadowMatrix = lightProj * lightView;
    glm::vec4 shadowOrigin = shadowMatrix * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    shadowOrigin = shadowOrigin * (SHADOW_WIDTH / 2.0f);
    
    glm::vec2 roundedOrigin = glm::round(glm::vec2(shadowOrigin));
    glm::vec2 roundOffset = roundedOrigin - glm::vec2(shadowOrigin);
    roundOffset = roundOffset * (2.0f / SHADOW_WIDTH);
    
    lightProj[3][0] += roundOffset.x;
    lightProj[3][1] += roundOffset.y;
    
    lightSpaceMatrix = lightProj * lightView;

    lightSpaceMatrix = lightProj * lightView;

    // Shadow pass - render scene from light's perspective
    RenderShadowPass();

    // Begin Post-Processing (Bind Scene FBO)
    if (postProcess) postProcess->BeginRender();

    sky.Render(*skyShader, view, projection, sunDirection);    
    
    // Fog Parameters
    glm::vec3 fogColor = glm::vec3(0.6f, 0.7f, 0.8f); // Light warm fog matching sky
    float fogDensity = 0.007f;
    float fogStart = 20.0f;
    float fogEnd = 150.0f;
    int fogType = 1; // Exponential
    
    terrainShader->Bind();
    // ... (uniforms setup is same) ...
    terrainShader->SetUniform3v("lightDirection", sunDirection);
    terrainShader->SetUniform3v("lightColor", sunColor);
    terrainShader->SetUniform3v("ambientColor", ambientColor);
    terrainShader->SetUniform3v("viewPos", cameraPosition);
    terrainShader->SetUniformMat4f("u_LightSpaceMatrix", lightSpaceMatrix);
    terrainShader->SetUniform3v("fogColor", fogColor);
    terrainShader->SetUniform1f("fogDensity", fogDensity);
    terrainShader->SetUniform1f("fogStart", fogStart);
    terrainShader->SetUniform1f("fogEnd", fogEnd);
    terrainShader->SetUniform1i("fogType", fogType);
    
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadowMapTexture);
    terrainShader->SetUniform1i("u_ShadowMap", 1);
    terrain->Render(*terrainShader, view, projection);
    
    foliage->Render(view, projection, cameraPosition, sunDirection, sunColor, ambientColor, 
                   fogColor, fogDensity, fogStart, fogEnd, currentTime, lightSpaceMatrix);
                   
    characterShader->Bind();
    characterShader->SetUniform3v("fogColor", fogColor);
    characterShader->SetUniform1f("fogDensity", fogDensity);
    characterShader->SetUniform1f("fogStart", fogStart);
    characterShader->SetUniform1f("fogEnd", fogEnd);
    character->Render(*characterShader, view, projection);
    
    waterShader->Bind();
    waterShader->SetUniform3v("fogColor", fogColor);
    waterShader->SetUniform1f("fogDensity", fogDensity);
    waterShader->SetUniform1f("fogStart", fogStart);
    waterShader->SetUniform1f("fogEnd", fogEnd);
    water->Update(deltaTime);
    water->Render(*waterShader, view, projection, cameraPosition);
    
    // Render world items
    if (itemShader) {
        itemShader->Bind();
        itemShader->SetUniform3f("viewPos", cameraPosition.x, cameraPosition.y, cameraPosition.z);
        itemShader->SetUniform1i("u_RimEnabled", 1);  // Rim on for world items
        
        for (auto* item : worldItems) {
            if (item->IsActive()) {
                item->Render(*itemShader, view, projection);
            }
        }
        
        // Render held item attached to animated right hand
        if (playerInventory && playerInventory->GetActiveItem() != ItemType::None) {
            ItemType held = playerInventory->GetActiveItem();
            Model* heldModel = nullptr;
            if (held == ItemType::Pitchfork) heldModel = pitchforkModel;
            
            if (heldModel) {
                // Use the skeleton's cached right hand world transform
                glm::mat4 handMatrix = character->skeleton.rightHand.cachedWorldTransform;
                
                // Apply tunable offset/rotation relative to the hand
                handMatrix = glm::translate(handMatrix, glm::vec3(handOffX, handOffY, handOffZ));
                handMatrix = glm::rotate(handMatrix, glm::radians(handRotX), glm::vec3(1, 0, 0));
                handMatrix = glm::rotate(handMatrix, glm::radians(handRotY), glm::vec3(0, 0, 1));
                handMatrix = glm::scale(handMatrix, glm::vec3(handScale));
                
                handMatrix = handMatrix * heldModel->GetCorrectionTransform();
                
                itemShader->Bind();
                itemShader->SetUniform1i("u_RimEnabled", 0);  // No rim on held item
                itemShader->SetUniformMat4f("model", handMatrix);
                itemShader->SetUniformMat4f("view", view);
                itemShader->SetUniformMat4f("projection", projection);
                heldModel->DrawWithColors(*itemShader);
            }
        }
    }
    
    // Render remote players (missing from my snippet but should be preserved? Use existing code flow if possible?
    // Wait, my replacement chunk in previous steps might have cut off remote players?
    // No, I'm replacing a block. I need to check where remote players are rendered.
    // They are rendered at the end of Render().
    // I should ensure I don't delete them.
    // Remote players loop starts around line 293 in original.
    // My previous edit ended at line 264+.
    
    // Let's just wrap the EndRender at the VERY END of Render().
    
    // I will replace the start of rendering block first.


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
    
    // End Post-Processing (Render Quad)
    if (postProcess) postProcess->EndRender();
    
    // ============= Always-Visible Inventory HUD =============
    {
        ImGui::SetNextWindowPos(ImVec2(1280.0f / 2.0f - 150.0f, 720.0f - 70.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(300.0f, 60.0f), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 8));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.6f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.3f));
        
        ImGui::Begin("##InventoryHUD", nullptr, 
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | 
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNav);
        
        if (playerInventory) {
            for (int i = 0; i < Inventory::NUM_SLOTS; i++) {
                if (i > 0) ImGui::SameLine();
                
                bool isActive = (i == playerInventory->GetActiveSlot());
                ImVec4 bgColor = isActive ? ImVec4(0.3f, 0.6f, 0.3f, 0.8f) : ImVec4(0.2f, 0.2f, 0.2f, 0.8f);
                ImVec4 borderColor = isActive ? ImVec4(1.0f, 1.0f, 0.0f, 1.0f) : ImVec4(0.5f, 0.5f, 0.5f, 0.5f);
                
                ImGui::PushStyleColor(ImGuiCol_Button, bgColor);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, bgColor);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, bgColor);
                ImGui::PushStyleColor(ImGuiCol_Border, borderColor);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, isActive ? 2.0f : 1.0f);
                
                char label[64];
                if (playerInventory->HasItem(i)) {
                    snprintf(label, sizeof(label), "%d\n%s", i + 1, ItemTypeName(playerInventory->GetItem(i)));
                } else {
                    snprintf(label, sizeof(label), "%d\n---", i + 1);
                }
                
                ImGui::Button(label, ImVec2(88.0f, 40.0f));
                
                ImGui::PopStyleVar(1);
                ImGui::PopStyleColor(4);
            }
            
            // Pickup prompt
            WorldItem* nearest = nullptr;
            float nearestDist = pickupRange;
            for (auto* item : worldItems) {
                if (item->IsActive()) {
                    float dist = item->GetDistanceTo(character->worldPosition);
                    if (dist < nearestDist) {
                        nearestDist = dist;
                        nearest = item;
                    }
                }
            }
            if (nearest) {
                ImGui::SetNextWindowPos(ImVec2(1280.0f / 2.0f - 100.0f, 720.0f - 100.0f), ImGuiCond_Always);
                ImGui::SetNextWindowSize(ImVec2(200.0f, 25.0f), ImGuiCond_Always);
                ImGui::Begin("##PickupPrompt", nullptr,
                    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | 
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNav |
                    ImGuiWindowFlags_NoBackground);
                    
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.3f, 1.0f), 
                    "[E] Pick up %s", ItemTypeName(nearest->GetItemType()));
                ImGui::End();
            }
        }
        
        ImGui::End();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
    }
}

void Renderer::Clean() {
    delete character;
    delete characterShader;
    delete terrain; 
    delete terrainShader;
    delete foliage;
    delete postProcess;
    delete playerInventory;
    delete pitchforkModel;
    delete itemShader;
    
    for (auto* item : worldItems) {
        delete item;
    }
    worldItems.clear();
    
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
        // PLAYER MODE (First/Third Person)
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        
        // Handle F5 to toggle camera mode
        static bool f5Pressed = false;
        if (glfwGetKey(window, GLFW_KEY_F5) == GLFW_PRESS && !f5Pressed) {
            cameraMode = (cameraMode == CameraMode::ThirdPerson) ? 
                          CameraMode::FirstPerson : CameraMode::ThirdPerson;
            f5Pressed = true;
        }
        if (glfwGetKey(window, GLFW_KEY_F5) == GLFW_RELEASE) {
            f5Pressed = false;
        }

        // Camera calculations based on mode
        if (cameraMode == CameraMode::ThirdPerson) {
            // Orbit Camera: Position based on character + offset rotated by camera yaw/pitch
            glm::vec3 targetPos = character->worldPosition;
            targetPos.y += 2.0f; // Look at head height
            
            // Calculate direction from camera to target (inverse of front)
            glm::vec3 front = camera.getCameraFront();
            glm::vec3 offset = -front * cameraDistance; // Move BACK from target
            
            // Smoothed camera following
            glm::vec3 desiredPos = targetPos + offset;
            glm::vec3 currentPos = camera.getCameraPos();
            glm::vec3 smoothedPos = currentPos + (desiredPos - currentPos) * deltaTime * 10.0f;
            
            camera.setCameraPos(smoothedPos);
            // View matrix is handled by Camera::getViewMatrix using Pos + Front
        }
        else {
            // First Person Camera: Position at eye level
            glm::vec3 eyePos = character->worldPosition;
            eyePos.y += cameraHeight;
            camera.setCameraPos(eyePos);
        }

        // Movement Logic (Relative to Camera View)
        glm::vec3 forward = glm::normalize(glm::vec3(camera.getCameraFront().x, 0.0f, camera.getCameraFront().z));
        glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));
 
        glm::vec3 moveDir(0.0f);
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) moveDir += forward;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) moveDir -= forward;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) moveDir -= right;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) moveDir += right;
        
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
        
        // ---- Inventory Controls ----
        // Slot switching with 1/2/3
        if (glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS) {
            playerInventory->SetActiveSlot(0);
        }
        if (glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS) {
            playerInventory->SetActiveSlot(1);
        }
        if (glfwGetKey(window, GLFW_KEY_3) == GLFW_PRESS) {
            playerInventory->SetActiveSlot(2);
        }
        
        // Pickup with E
        static bool ePressed = false;
        if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS && !ePressed) {
            ePressed = true;
            // Find nearest active world item within pickup range
            WorldItem* nearest = nullptr;
            float nearestDist = pickupRange;
            for (auto* item : worldItems) {
                if (item->IsActive()) {
                    float dist = item->GetDistanceTo(character->worldPosition);
                    if (dist < nearestDist) {
                        nearestDist = dist;
                        nearest = item;
                    }
                }
            }
            if (nearest && playerInventory->AddItem(nearest->GetItemType())) {
                nearest->SetActive(false);
            }
        }
        if (glfwGetKey(window, GLFW_KEY_E) == GLFW_RELEASE) {
            ePressed = false;
        }
        
        // Drop with Q
        static bool qPressed = false;
        if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS && !qPressed) {
            qPressed = true;
            ItemType dropped = playerInventory->RemoveActive();
            if (dropped != ItemType::None) {
                // Spawn item in front of character
                glm::vec3 forward = glm::vec3(
                    sinf(character->worldRotation),
                    0.0f,
                    cosf(character->worldRotation)
                );
                glm::vec3 dropPos = character->worldPosition + forward * 2.0f;
                dropPos.y += 1.0f; // Drop from hand height
                
                // Find an inactive world item or create new one
                WorldItem* reused = nullptr;
                for (auto* item : worldItems) {
                    if (!item->IsActive()) {
                        reused = item;
                        break;
                    }
                }
                
                Model* dropModel = nullptr;
                if (dropped == ItemType::Pitchfork) dropModel = pitchforkModel;
                
                if (dropModel) {
                    if (reused) {
                        reused->Init(dropModel, dropped, dropPos, 0.2f);
                    } else {
                        WorldItem* newItem = new WorldItem();
                        newItem->Init(dropModel, dropped, dropPos, 0.2f);
                        worldItems.push_back(newItem);
                    }
                }
            }
        }
        if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_RELEASE) {
            qPressed = false;
        }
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
        
        static float leafDensity = 10.0f;
        if (ImGui::SliderFloat("Leaf Density", &leafDensity, 5.0f, 20.0f)) {
            foliage->SetLeafDensity(leafDensity);
        }
        ImGui::Text("Leaf density multiplier: %.1fx", leafDensity);
        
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
        ImGui::Separator();
        ImGui::Text("Inventory:");
        ImGui::BulletText("1/2/3 - Switch Slot");
        ImGui::BulletText("E - Pick Up Item");
        ImGui::BulletText("Q - Drop Item");
    }
    
    if (ImGui::CollapsingHeader("Inventory", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (playerInventory) {
            for (int i = 0; i < Inventory::NUM_SLOTS; i++) {
                bool isActive = (i == playerInventory->GetActiveSlot());
                if (isActive) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 0.0f, 1.0f));
                }
                
                const char* itemName = playerInventory->HasItem(i) 
                    ? ItemTypeName(playerInventory->GetItem(i)) 
                    : "Empty";
                ImGui::Text("[%d] %s%s", i + 1, itemName, isActive ? " <--" : "");
                
                if (isActive) {
                    ImGui::PopStyleColor();
                }
            }
            
            // Show pickup hint
            WorldItem* nearest = nullptr;
            float nearestDist = pickupRange;
            for (auto* item : worldItems) {
                if (item->IsActive()) {
                    float dist = item->GetDistanceTo(character->worldPosition);
                    if (dist < nearestDist) {
                        nearestDist = dist;
                        nearest = item;
                    }
                }
            }
            if (nearest) {
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.0f, 1.0f), 
                    "Press E to pick up %s (%.1fm)", 
                    ItemTypeName(nearest->GetItemType()), nearestDist);
            }
        }
    }

    if (ImGui::CollapsingHeader("System")) {
        ImGui::Text("OpenGL Version: %s", glGetString(GL_VERSION));
        ImGui::Text("GLSL Version: %s", glGetString(GL_SHADING_LANGUAGE_VERSION));
    }
    
    if (ImGui::CollapsingHeader("Item Debug", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("=== Hand Attachment ===");
        ImGui::SliderFloat("Hand Off X", &handOffX, -2.0f, 2.0f);
        ImGui::SliderFloat("Hand Off Y", &handOffY, -2.0f, 3.0f);
        ImGui::SliderFloat("Hand Off Z", &handOffZ, -2.0f, 2.0f);
        ImGui::SliderFloat("Hand Rot X", &handRotX, -180.0f, 180.0f);
        ImGui::SliderFloat("Hand Rot Y", &handRotY, -180.0f, 180.0f);
        ImGui::SliderFloat("Hand Scale", &handScale, 0.01f, 1.0f);
        
        ImGui::Separator();
        ImGui::Text("=== World Items ===");
        ImGui::Text("Total items: %zu", worldItems.size());
        for (size_t i = 0; i < worldItems.size(); i++) {
            auto* item = worldItems[i];
            ImGui::Text("[%zu] %s pos(%.1f, %.1f, %.1f) %s", 
                i,
                item->IsActive() ? "ACTIVE" : "INACTIVE",
                item->GetPosition().x, item->GetPosition().y, item->GetPosition().z,
                item->IsGrounded() ? "grounded" : "falling");
        }
        
        ImGui::Separator();
        ImGui::Text("Character: (%.1f, %.1f, %.1f) rot=%.2f",
            character->worldPosition.x, character->worldPosition.y, character->worldPosition.z,
            character->worldRotation);
    }

    ImGui::End();
}