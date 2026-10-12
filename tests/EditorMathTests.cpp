#include "editor/EditorMath.h"
#include <iostream>
#include <stdexcept>
static void Check(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
int main() {
    try {
        auto view = glm::lookAt(glm::vec3(0,0,5), glm::vec3(0), glm::vec3(0,1,0));
        auto projection = glm::perspective(glm::radians(60.f), 2.f, .1f, 100.f);
        auto ray = EditorMath::ViewRay({.5f,.5f}, view, projection);
        Check(glm::length(ray - glm::vec3(0,0,-1)) < .0001f, "Center picking ray points away from scene");
        Check(EditorMath::ViewRay({.25f,.25f},view,projection).x < 0 &&
            EditorMath::ViewRay({.25f,.25f},view,projection).y > 0, "Viewport picking is flipped");
        AABB bounds({-1,-1,-1},{1,1,1});
        Check(EditorMath::RayBox({0,0,5},ray,bounds), "Front object not picked");
        Check(!EditorMath::RayBox({0,0,-5},ray,bounds), "Object behind camera picked");
        Check(!EditorMath::RayBox({2,0,5},ray,bounds), "Parallel ray outside slab picked");
        Check(EditorMath::RayBox({0,0,0},{1,0,0},bounds), "Ray starting inside object failed");
        std::cout << "PASS: viewport coordinates and ray-box selection\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
