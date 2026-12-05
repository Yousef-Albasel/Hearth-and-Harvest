#include "Water.h"
#include "render/Lighting.h"
#include "Vendor/Shader.h"
#include <GL/glew.h>
#include <cmath>

Water::~Water() {
    if (ibo) glDeleteBuffers(1, &ibo);
    if (vbo) glDeleteBuffers(1, &vbo);
    if (vao) glDeleteVertexArrays(1, &vao);
}

// A unit disc (x, z) made of rings, so the shader has vertices to interpolate across the shore.
void Water::Build() {
    constexpr int segments = 64, rings = 8;
    std::vector<float> vertices{0, 0};
    std::vector<unsigned> indices;
    for (int r = 1; r <= rings; ++r)
        for (int s = 0; s < segments; ++s) {
            const float a = 6.2831853f * s / segments, radius = float(r) / rings;
            vertices.push_back(std::cos(a) * radius);
            vertices.push_back(std::sin(a) * radius);
        }
    const auto at = [&](int ring, int s) { return ring == 0 ? 0u : unsigned(1 + (ring - 1) * segments + (s % segments)); };
    for (int s = 0; s < segments; ++s) indices.insert(indices.end(), {at(0, 0), at(1, s), at(1, s + 1)});
    for (int r = 1; r < rings; ++r)
        for (int s = 0; s < segments; ++s)
            indices.insert(indices.end(), {at(r, s), at(r + 1, s), at(r + 1, s + 1), at(r, s), at(r + 1, s + 1), at(r, s + 1)});
    indexCount = int(indices.size());
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned), indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glBindVertexArray(0);
}

void Water::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection,
    const std::vector<Pond>& ponds, const SkyColors& sky, float time) {
    if (ponds.empty()) return;
    if (!vao) Build();
    shader.Bind();
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    shader.SetUniform1f("time", time);
    shader.SetUniform3v("skyZenith", sky.zenith);
    shader.SetUniform3v("skyHorizon", sky.horizon);
    shader.SetUniform1f("pondDepth", Pond::depth);
    shader.SetUniform1f("pondBank", Pond::bank);
    shader.SetUniform1f("waterLevel", Pond::waterLevel);
    render::ApplyLighting(shader);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(vao);
    for (const auto& pond : ponds) {
        shader.SetUniform3f("pondCenter", pond.center.x, 0, pond.center.y);
        shader.SetUniform1f("pondRadius", pond.radius);
        glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
    }
    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}
