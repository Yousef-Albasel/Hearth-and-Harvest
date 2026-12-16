#include "PlayerInput.h"
#include "scene/Scene.h"
#include <algorithm>

void PlayerInput::Update(GLFWwindow* window, Scene& scene, Camera& camera, float dt, bool active) {
    double x, y; glfwGetCursorPos(window, &x, &y);
    const bool jump = glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
    const bool interact = glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS;
    const bool talk = glfwGetKey(window, GLFW_KEY_T) == GLFW_PRESS;
    // While the chat box is open the keyboard types into it: no walking, looking or hotkeys.
    if (active && scene.dialogue.IsOpen()) {
        lastX = x; lastY = y; wasActive = active; spaceDown = jump; interactDown = interact; talkDown = talk;
        for (auto& d : dealDown) d = true; // a digit typed in the chat must not trade afterwards
        return;
    }
    // Asleep in bed: the clock races; Space wakes the player. No walking, looking or other keys.
    if (active && scene.sleeping) {
        camera.SetLookAngles(scene.player.GetLookAngles());
        if (wasActive && jump && !spaceDown) scene.WakeUp();
        lastX = x; lastY = y; wasActive = active; spaceDown = jump; interactDown = interact; talkDown = talk;
        return;
    }
    // The trade panel: W/S or the arrows pick a deal, Enter or Space takes it; the player stands still.
    const bool up = glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS;
    const bool down = glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS;
    const bool enter = glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_KP_ENTER) == GLFW_PRESS || jump;
    const bool trading = active && scene.tradeOpen;
    if (trading) {
        const int count = int(scene.TradeDeals().size());
        if (count > 0) {
            if (wasActive && up && !upDown) scene.tradeChoice = (scene.tradeChoice + count - 1) % count;
            if (wasActive && down && !downDown) scene.tradeChoice = (scene.tradeChoice + 1) % count;
            scene.tradeChoice = std::clamp(scene.tradeChoice, 0, count - 1);
            if (wasActive && enter && !enterDown) scene.Trade(scene.tradeChoice);
        }
    } else scene.tradeChoice = 0;
    upDown = up; downDown = down; enterDown = enter;
    if (active) {
        camera.SetLookAngles(scene.player.GetLookAngles());
        if (wasActive) camera.updateMouseInput(1.0f / 60, (x - lastX) * .5f, (lastY - y) * .5f);
        scene.player.SetLookAngles(camera.GetLookAngles());
        glm::vec3 forward(camera.getCameraFront().x, 0, camera.getCameraFront().z);
        if (glm::length(forward) > .001f) forward = glm::normalize(forward);
        const auto right = glm::cross(forward, glm::vec3(0, 1, 0));
        glm::vec3 direction(0);
        if (trading) {} // W/S move the trade panel's choice, not the player
        else {
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) direction += forward;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) direction -= forward;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) direction -= right;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) direction += right;
        }
        const auto previousPosition=scene.player.GetPosition();
        scene.player.Move(direction, glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ? 10.0f : 5.0f,
            std::clamp(dt, 0.0f, .1f));
        // Slide along walls, fences and trunks instead of stopping dead; stay on the map.
        auto moved=scene.player.GetPosition();
        const auto solved=scene.Colliders().Resolve({moved.x,moved.z},Scene::playerRadius);
        const float edge=scene.farm.GetWorldSize()*.5f-Scene::playerRadius;
        scene.player.SetPosition({std::clamp(solved.x,-edge,edge),moved.y,std::clamp(solved.y,-edge,edge)});
        (void)previousPosition;
        if (wasActive && jump && !spaceDown && !trading) scene.player.Jump();
        if (wasActive && interact && !interactDown) scene.Interact();
        if (wasActive && talk && !talkDown) scene.Talk();
        // Q: the next kind of seed to plant.
        const bool seedKey = glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS;
        if (wasActive && seedKey && !seedDown) scene.NextSeed();
        seedDown = seedKey;
        // Trade panel: 1-5 pick a deal.
        for (int i = 0; i < 6; ++i) {
            const bool down = glfwGetKey(window, GLFW_KEY_1 + i) == GLFW_PRESS;
            if (wasActive && scene.tradeOpen && down && !dealDown[i]) scene.Trade(i);
            dealDown[i] = down;
        }
    }
    lastX = x; lastY = y; wasActive = active; spaceDown = jump; interactDown = interact; talkDown = talk;
}
