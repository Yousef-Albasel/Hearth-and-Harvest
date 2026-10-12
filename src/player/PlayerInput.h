#pragma once
#include "Vendor/Camera.h"
class Scene;
class PlayerInput {
public:
    void Update(GLFWwindow* window, Scene& scene, Camera& camera, float dt, bool active);
private:
    bool wasActive = false, spaceDown = false, interactDown = false;
    double lastX = 0, lastY = 0;
};
