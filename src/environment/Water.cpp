#include "Water.h"
#include <vector>

Water::Water() {}

Water::~Water() {
    delete va;
    delete vb;
    delete ib;
}

void Water::Init(float waterLevel, float size) {
    waterHeight = waterLevel;
    BuildMesh(size);
}

void Water::BuildMesh(float size) {
    std::vector<float> vertices;
    std::vector<unsigned int> indices;
    
    int resolution = 100; // Grid resolution for the water plane
    float step = size / (float)(resolution - 1);
    float halfSize = size * 0.5f;
    
    // Generate a grid at water height
    for (int z = 0; z < resolution; ++z) {
        for (int x = 0; x < resolution; ++x) {
            float xPos = -halfSize + (x * step);
            float zPos = -halfSize + (z * step);
            
            // Position
            vertices.push_back(xPos);
            vertices.push_back(waterHeight);
            vertices.push_back(zPos);
            
            // UV coordinates for wave animation
            vertices.push_back((float)x / (resolution - 1));
            vertices.push_back((float)z / (resolution - 1));
        }
    }
    
    // Generate indices
    for (int z = 0; z < resolution - 1; ++z) {
        for (int x = 0; x < resolution - 1; ++x) {
            int topLeft = z * resolution + x;
            int topRight = topLeft + 1;
            int bottomLeft = (z + 1) * resolution + x;
            int bottomRight = bottomLeft + 1;
            
            indices.push_back(topLeft);
            indices.push_back(bottomLeft);
            indices.push_back(topRight);
            
            indices.push_back(topRight);
            indices.push_back(bottomLeft);
            indices.push_back(bottomRight);
        }
    }
    
    va = new VertexArray();
    vb = new VertexBuffer(vertices.data(), vertices.size() * sizeof(float));
    VertexBufferLayout layout;
    layout.Push<float>(3); // Position
    layout.Push<float>(2); // UV
    va->AddBuffer(*vb, layout);
    
    ib = new ElementBuffer(indices.data(), indices.size() * sizeof(unsigned int));
    indexCount = indices.size();
}

void Water::Update(float deltaTime) {
    time += deltaTime;
}

void Water::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection, const glm::vec3& cameraPos) {
    shader.Bind();
    shader.SetUniformMat4f("model", glm::mat4(1.0f));
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    shader.SetUniform1f("time", time);
    shader.SetUniform3f("cameraPos", cameraPos.x, cameraPos.y, cameraPos.z);
    shader.SetUniform1f("waterHeight", waterHeight);
    
    // Enable blending for transparency
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE); // Don't write to depth buffer (for transparency)
    
    va->Bind();
    ib->Bind();
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
    
    glDepthMask(GL_TRUE); // Re-enable depth writing
    glDisable(GL_BLEND);
}
