#include "PlayerInput.h"
#include "scene/Scene.h"
#include <algorithm>

void PlayerInput::Update(GLFWwindow* window, Scene& scene, Camera& camera, float dt, bool active) {
    double x, y; glfwGetCursorPos(window, &x, &y);
    const bool jump = glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
    const bool interact = glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS;
    if (active) {
        if (wasActive) camera.updateMouseInput(1.0f / 60, (x - lastX) * .5f, (lastY - y) * .5f);
        glm::vec3 forward(camera.getCameraFront().x, 0, camera.getCameraFront().z);
        if (glm::length(forward) > .001f) forward = glm::normalize(forward);
        const auto right = glm::cross(forward, glm::vec3(0, 1, 0));
        glm::vec3 direction(0);
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) direction += forward;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) direction -= forward;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) direction -= right;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) direction += right;
        scene.player.Move(direction, glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ? 10.0f : 5.0f,
            std::clamp(dt, 0.0f, .1f));
        if (wasActive && jump && !spaceDown) scene.player.Jump();
        if (wasActive && interact && !interactDown) scene.Interact();
    }
    lastX = x; lastY = y; wasActive = active; spaceDown = jump; interactDown = interact;
}
