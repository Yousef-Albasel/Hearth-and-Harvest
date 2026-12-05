#pragma once
#include "FarmState.h"
#include "Sky.h"
#include <glm/glm.hpp>
#include <vector>

class Shader;

// Flat, gently rippling water surfaces over the pond basins carved into the terrain.
// One shared disc mesh, drawn once per pond after the opaque scene (alpha blended).
class Water {
public:
    ~Water();
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection,
        const std::vector<Pond>& ponds, const SkyColors& sky, float time);
private:
    unsigned vao = 0, vbo = 0, ibo = 0;
    int indexCount = 0;
    void Build();
};
