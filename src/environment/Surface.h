#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>
#include "Vendor/Shader.h"
#include "Vendor/VertexArray.h"
#include "Vendor/VertexBufferLayout.h"
#include "Vendor/Shader.h"
#include <Vendor/ElementBuffer.h>
#include <engine/aabb.h>


struct SurfaceMesh {
    VertexArray* va;
    VertexBuffer* vb;
    ElementBuffer* ib;
    unsigned int indexCount;
    glm::vec3 color;
    SurfaceMesh() : va(nullptr), vb(nullptr), ib(nullptr), indexCount(0), color(1.0f) {}
};

class Surface{
    public:
    SurfaceMesh surface;
    glm::vec3 worldPosition;
    float worldRotation;
    float animationTime;
    Surface();
    
    ~Surface();
    
    AABB GetAABB() const { return aabb; }
    void Init();
    void Update(float deltaTime);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection);
    private:
        void CreateSurface(float width, float height, float depth, glm::vec3 color);
        void CleanupMesh(SurfaceMesh& mesh);
        void UpdateAABB();
        AABB aabb;
        glm::vec3 surfaceSize;


};
