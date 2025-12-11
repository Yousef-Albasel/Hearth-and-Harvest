#pragma once
#include <glm/glm.hpp>
#include "Vendor/VertexArray.h"
#include "Vendor/VertexBuffer.h"
#include "Vendor/VertexBufferLayout.h"
#include "Vendor/ElementBuffer.h"
#include "Shader.h"

class Water {
public:
    Water();
    ~Water();
    
    void Init(float waterLevel, float size);
    void Update(float deltaTime);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection, const glm::vec3& cameraPos);
    
private:
    void BuildMesh(float size);
    
    VertexArray* va = nullptr;
    VertexBuffer* vb = nullptr;
    ElementBuffer* ib = nullptr;
    
    float waterHeight = -20.0f;
    float time = 0.0f;
    int indexCount = 0;
};