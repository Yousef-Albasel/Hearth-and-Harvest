#pragma once
#include "Vendor/Camera.h"
class Scene;
class PlayerInput {
public:
    void Update(GLFWwindow* window, Scene& scene, Camera& camera, float dt, bool active);
private:
    bool wasActive = false, spaceDown = false, interactDown = false, talkDown = false, dealDown[6] = {}, seedDown = false;
    bool upDown = false, downDown = false, enterDown = false; // the trade panel's keys last frame
    double lastX = 0, lastY = 0;
};
