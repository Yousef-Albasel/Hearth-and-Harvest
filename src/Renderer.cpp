#include "Renderer.h"
#include "imgui/imgui.h"
#include <filesystem>

void Renderer::Init() {
    std::cout << "Current working directory: " << std::filesystem::current_path() << std::endl;
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
    
    character = new Character();
    character->Init();
    character->SetState(CharacterState::Idle);
    character->worldPosition = glm::vec3(0.0f, 30.0f, 0.0f);
    characterShader = new Shader("../src/res/shaders/character.shader");

    // Surface at orign
    surface = new Surface();
    surface->Init();
    surfaceShader = new Shader("../src/res/shaders/character.shader");
    
    camera.setCameraPos(glm::vec3(10.0f, 5.0f, 30.0f));
    
    std::cout << "Scene centered at origin (0, 0, 0)" << std::endl;
    std::cout << "Character at: " << character->worldPosition.x << ", " 
              << character->worldPosition.y << ", " << character->worldPosition.z << std::endl;
    std::cout << "Surface at: (0, -0.5, 0)" << std::endl;
}

void Renderer::Render() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    
    // Calculate delta time
    static float lastTime = 0.0f;
    float currentTime = glfwGetTime();
    float deltaTime = currentTime - lastTime;
    lastTime = currentTime;
    
    // Update character physics
    character->Update(deltaTime);
    
    // Handle collision between character and surface
    character->HandleCollision(surface->GetAABB());
    
    // Update surface (if needed)
    surface->Update(deltaTime);
    
    // Render scene
    glm::mat4 projection = glm::perspective(glm::radians(45.0f), 1280.0f / 720.0f, 0.1f, 1000.0f);
    glm::mat4 view = camera.getViewMatrix();
    
    character->Render(*characterShader, view, projection);
    surface->Render(*surfaceShader, view, projection);
}

void Renderer::Clean() {
    delete character;
    delete characterShader;
    delete surface;
    delete surfaceShader;
}

void Renderer::processKeyboardInput(GLFWwindow* window, float deltaTime) {
    float adjustedDeltaTime = deltaTime * (movementSpeed / 50.0f);

    // Toggle debug mode first
    static bool f1Pressed = false;
    if (glfwGetKey(window, GLFW_KEY_F1) == GLFW_PRESS && !f1Pressed) {
        showDebugWindow = !showDebugWindow;
        f1Pressed = true;
    }
    if (glfwGetKey(window, GLFW_KEY_F1) == GLFW_RELEASE) {
        f1Pressed = false;
    }

    if (showDebugWindow) {
        // DEBUG MODE: Control camera with WASD and mouse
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

        // Character movement with arrow keys in debug mode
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

        // Build movement direction relative to camera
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
        // Make camera follow character with offset
        glm::vec3 cameraOffset = glm::vec3(0.0f, 3.0f, 8.0f);
        glm::vec3 targetCameraPos = character->worldPosition + cameraOffset;

        // Smooth camera following (lerp)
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
        // DEBUG MODE: Mouse controls camera (only if mouse look enabled)
        if (enableMouseLook) {
            camera.updateMouseInput(dt, xoffset * mouseSensitivity, yoffset * mouseSensitivity);
        }
    }
    else {
        // GAME MODE: Mouse always controls camera
        camera.updateMouseInput(dt, xoffset * mouseSensitivity, yoffset * mouseSensitivity);
    }
}

void Renderer::RenderDebugUI(float deltaTime) {
    if (!showDebugWindow) return;

    // Calculate FPS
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

    // Performance
    ImGui::Text("FPS: %.1f", currentFPS);
    ImGui::Text("Frame Time: %.3f ms", deltaTime * 1000.0f);
    ImGui::Separator();

    // Camera info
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

    // Character physics info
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

    // Controls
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

    // System info
    if (ImGui::CollapsingHeader("System")) {
        ImGui::Text("OpenGL Version: %s", glGetString(GL_VERSION));
        ImGui::Text("GLSL Version: %s", glGetString(GL_SHADING_LANGUAGE_VERSION));
    }

    ImGui::End();
}