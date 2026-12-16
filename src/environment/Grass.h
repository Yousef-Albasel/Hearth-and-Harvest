#pragma once

#include <glm/glm.hpp>
#include <vector>
#include <cstdint>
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
    float densityThreshold = 0;
};

class GrassManager {
public:
    GrassManager();
    ~GrassManager();
    
    void Init(float density, Terrain* terrain, uint32_t seed = 42);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection, float time);
    void SetDensity(float d);
    void UpdateTerrainMask(const Terrain& terrain);
    // Areas with no blades (house floors): centre x, z and half extents, each turned by its yaw.
    void SetClearings(const std::vector<glm::vec4>& areas, const std::vector<float>& yaws);
    static constexpr int maxClearings = 64; // grass.shader's clearBox array
    const VertexBuffer* InstanceBuffer() const { return instanceVB; }
    unsigned TerrainMask() const { return terrainMask; }
    
private:
    void GenerateInstances(Terrain* terrain);
    void BuildBuffers();
    
    VertexArray* va = nullptr;
    VertexBuffer* vb = nullptr;
    ElementBuffer* ib = nullptr;
    VertexBuffer* instanceVB = nullptr;
    unsigned int instanceCount = 0;
    
    float density;
    uint32_t seed = 42;
    unsigned terrainMask = 0;
    float worldSize = 0;
    bool buffersBuilt = false;
    std::vector<GrassInstance> instances;
    std::vector<glm::vec4> clearings, clearingRotations; // rotations: cos, sin of each yaw
};
