#pragma once
#include "Vendor/Shader.h"
#include <GL/glew.h>
#include <glm/glm.hpp>

// Frame-wide lighting shared by every lit shader (terrain, grass, crops, flowers, props, NPCs,
// water). The Renderer fills it once per frame; each draw calls ApplyLighting on its shader.
// Every lit fragment shader declares the same uniforms (see "Shared lighting" in model.shader).
namespace render {
struct Lighting {
    glm::vec3 sunDirection{0, 1, 0}, sunColor{1}, skyAmbient{.35f, .4f, .55f}, groundAmbient{.2f, .18f, .14f};
    glm::vec3 fogColor{.7f, .8f, .9f}, viewPos{0};
    float fogDensity = 0;           // 0 disables fog
    glm::mat4 lightSpace{1};        // world -> sun shadow map clip space
    bool shadows = false;           // the shadow map holds this frame's sun depth
    // Lanterns at night: the nearest lit lanterns to the camera (no shadows).
    static constexpr int MaxPointLights = 16;
    int pointLightCount = 0;
    glm::vec4 pointLightPos[MaxPointLights];   // xyz position, w radius
    glm::vec4 pointLightColor[MaxPointLights]; // rgb color x intensity x night, w flicker phase
    float time = 0;                 // seconds, for flame flicker
    float glow = 0;                 // 0 by day .. 1 at night: lantern meshes shine (model shader)
};

inline Lighting& CurrentLighting() { static Lighting lighting; return lighting; }

constexpr int ShadowTextureUnit = 5; // the shadow map stays bound here for the whole frame

inline void ApplyLighting(Shader& shader) {
    const Lighting& l = CurrentLighting();
    shader.SetUniform3v("lightDirection", l.sunDirection);
    shader.SetUniform3v("lightColor", l.sunColor);
    shader.SetUniform3v("ambientColor", l.skyAmbient);
    shader.SetUniform3v("groundAmbient", l.groundAmbient);
    shader.SetUniform3v("fogColor", l.fogColor);
    shader.SetUniform1f("fogDensity", l.fogDensity);
    shader.SetUniform3v("viewPos", l.viewPos);
    shader.SetUniformMat4f("lightSpace", l.lightSpace);
    shader.SetUniform1i("shadowsOn", l.shadows ? 1 : 0);
    shader.SetUniform1i("shadowMap", ShadowTextureUnit);
    // Arrays go straight to GL: every lit shader declares them, and missing ones are simply skipped.
    shader.Bind();
    const unsigned id = shader.GetID();
    glUniform1i(glGetUniformLocation(id, "pointLightCount"), l.pointLightCount);
    glUniform1f(glGetUniformLocation(id, "lightTime"), l.time);
    if (l.pointLightCount > 0) {
        glUniform4fv(glGetUniformLocation(id, "pointLightPos"), l.pointLightCount, &l.pointLightPos[0].x);
        glUniform4fv(glGetUniformLocation(id, "pointLightColor"), l.pointLightCount, &l.pointLightColor[0].x);
    }
}
}
