#pragma once

#include <glm/glm.hpp>
#include <vector>
#include "Vendor/VertexArray.h"
#include "Vendor/VertexBuffer.h"
#include "Vendor/ElementBuffer.h"
#include "Vendor/Shader.h"

class Terrain;

struct GrassInstance {
    glm::vec3 position;
    float rotation;
    float scale;
    float tilt;
    glm::vec2 bendDir;
    glm::vec3 groundColor;
};

class GrassManager {
public:
    GrassManager();
    ~GrassManager();
    
    void Init(float density, Terrain* terrain);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection, float time);
    void SetDensity(float d);
    
private:
    void GenerateInstances(Terrain* terrain);
    void BuildBuffers();
    
    VertexArray* va = nullptr;
    VertexBuffer* vb = nullptr;
    ElementBuffer* ib = nullptr;
    VertexBuffer* instanceVB = nullptr;
    unsigned int instanceCount = 0;
    
    float density;
    bool buffersBuilt = false;
    std::vector<GrassInstance> instances;
};