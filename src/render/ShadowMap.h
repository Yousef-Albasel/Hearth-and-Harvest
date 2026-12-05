#pragma once
#include <glm/glm.hpp>

// Depth texture rendered from the sun. One cascade: an orthographic box of `distance` world units
// around a point just ahead of the camera, snapped to whole texels so edges don't shimmer.
class ShadowMap {
public:
    ~ShadowMap();
    // (Re)creates the depth texture when the size changes. Needs a current GL context.
    void Resize(int size);
    // Light view-projection for this frame; also used by the receiving shaders.
    glm::mat4 Fit(glm::vec3 sunDirection, glm::vec3 cameraPos, glm::vec3 cameraFront, float distance) const;
    void BeginDepthPass() const;  // binds the framebuffer, viewport and depth bias; color writes off
    void EndDepthPass() const;    // restores default state (the caller rebinds its own target)
    unsigned Texture() const { return texture; }
    int Size() const { return size; }
private:
    unsigned framebuffer = 0, texture = 0;
    int size = 0;
};
