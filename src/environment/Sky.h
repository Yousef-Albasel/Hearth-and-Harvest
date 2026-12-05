// Sky.h
#pragma once
#include <GL/glew.h>   // or your GL loader
#include <glm/glm.hpp>

class Shader; // forward

// Sky gradient for the current time of day (computed by the Scene from the game clock).
struct SkyColors {
    glm::vec3 zenith{0.25f, 0.45f, 0.9f}, horizon{0.7f, 0.82f, 0.95f};
    float night = 0; // 0 = day, 1 = full night (stars, dark clouds)
};

class Sky {
public:
    Sky();
    ~Sky();

    void Init();
    void Update(float dt);
    void SetTime(float value) { time=value; }
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection, const glm::vec3& sunDir,
        const SkyColors& colors = {});

private:
    void GenerateCloudTexture();

    GLuint VAO;
    GLuint VBO;
    GLuint cloudTexture;
    float time;
};
