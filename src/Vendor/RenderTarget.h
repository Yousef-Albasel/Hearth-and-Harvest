#pragma once
#include <GL/glew.h>

// Single-sample color + depth target. Destroy with the GL context current.
class RenderTarget {
public:
    ~RenderTarget();
    RenderTarget() = default;
    RenderTarget(const RenderTarget&) = delete;
    RenderTarget& operator=(const RenderTarget&) = delete;
    void Resize(int width, int height);
    void Bind() const;
    GLuint Texture() const { return color; }
    int Width() const { return width; }
    int Height() const { return height; }
private:
    GLuint framebuffer = 0, color = 0, depth = 0;
    int width = 0, height = 0;
};
