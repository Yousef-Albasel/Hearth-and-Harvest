#include "Renderer.h"
#include "imgui/imgui.h"

void Renderer::Init() {
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
}

void Renderer::Render() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Renderer::Clean() {
}

void Renderer::processKeyboardInput(GLFWwindow* window, float deltaTime) {
    float adjustedDeltaTime = deltaTime * (movementSpeed / 50.0f);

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

    static bool f1Pressed = false;
    if (glfwGetKey(window, GLFW_KEY_F1) == GLFW_PRESS && !f1Pressed) {
        showDebugWindow = !showDebugWindow;
        f1Pressed = true;
    }
    if (glfwGetKey(window, GLFW_KEY_F1) == GLFW_RELEASE) {
        f1Pressed = false;
    }
    
    static bool tabPressed = false;
    if (glfwGetKey(window, GLFW_KEY_F3) == GLFW_PRESS && !tabPressed) {
        enableMouseLook = !enableMouseLook;
        firstMouse = true;
        tabPressed = true;
    }
    if (glfwGetKey(window, GLFW_KEY_F3) == GLFW_RELEASE) {
        tabPressed = false;
    }
    
    if (enableMouseLook) {
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    } else {
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    }
}

void Renderer::ProcessMouseInput(GLFWwindow* window, const float& dt) {
    if (!enableMouseLook) {
        return;
    }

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

    camera.updateMouseInput(dt, xoffset * mouseSensitivity, yoffset * mouseSensitivity);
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

    ImGui::Text("FPS: %.1f", currentFPS);
    ImGui::Text("Frame Time: %.3f ms", deltaTime * 1000.0f);
    ImGui::Separator();

    if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
        glm::vec3 pos = camera.getCameraPos();
        ImGui::Text("Position: (%.1f, %.1f, %.1f)", pos.x, pos.y, pos.z);
        
        glm::vec3 front = camera.getCameraFront();
        ImGui::Text("Front: (%.2f, %.2f, %.2f)", front.x, front.y, front.z);
        
        ImGui::Separator();
        
        // Mouse Look Toggle
        if (ImGui::Checkbox("Enable Mouse Look", &enableMouseLook)) {
            // Reset mouse position when toggling to prevent jumps
            firstMouse = true;
        }
        
        ImGui::SliderFloat("Mouse Sensitivity", &mouseSensitivity, 0.01f, 1.0f);
        ImGui::SliderFloat("Movement Speed", &movementSpeed, 10.0f, 200.0f);
    }

    // Controls Info
    if (ImGui::CollapsingHeader("Controls")) {
        ImGui::BulletText("WASD - Move");
        ImGui::BulletText("Space - Move Up");
        ImGui::BulletText("Shift - Move Down");
        ImGui::BulletText("Mouse - Look Around (when enabled)");
        ImGui::BulletText("F1 - Toggle Debug Window");
        ImGui::BulletText("TAB - Toggle Mouse Look");
        ImGui::Separator();
        ImGui::Text("Mouse Look: %s", enableMouseLook ? "ENABLED" : "DISABLED");
    }

    // System Info
    if (ImGui::CollapsingHeader("System")) {
        ImGui::Text("OpenGL Version: %s", glGetString(GL_VERSION));
        ImGui::Text("GLSL Version: %s", glGetString(GL_SHADING_LANGUAGE_VERSION));
    }

    ImGui::End();
}