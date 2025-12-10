#include "Surface.h"
#include <glm/gtc/matrix_transform.hpp>

Surface::Surface() 
    : worldPosition(0.0f, 0.0f, 0.0f)
    , worldRotation(0.0f)
    , animationTime(0.0f)
    , surfaceSize(50.0f, 0.5f, 50.0f)
{
}

Surface::~Surface() {
    CleanupMesh(surface);
}

void Surface::Init() {
    CreateSurface(surfaceSize.x, surfaceSize.y, surfaceSize.z, glm::vec3(0.4f, 0.6f, 0.3f));
    worldPosition = glm::vec3(0.0f, -0.5f, 0.0f);
    UpdateAABB();
}

void Surface::Update(float deltaTime) {
    animationTime += deltaTime;
}

void Surface::UpdateAABB() {
    glm::vec3 halfSize = surfaceSize * 0.5f;
    aabb.min = worldPosition - halfSize;
    aabb.max = worldPosition + halfSize;
}

void Surface::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection) {
    shader.Bind();
    
    glm::mat4 model = glm::mat4(1.0f);
    model = glm::translate(model, worldPosition);
    model = glm::rotate(model, worldRotation, glm::vec3(0.0f, 1.0f, 0.0f));
    
    shader.SetUniformMat4f("model", model);
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    shader.SetUniform3f("color", surface.color.x, surface.color.y, surface.color.z);

    surface.va->Bind();
    surface.ib->Bind();
    
    glDrawElements(GL_TRIANGLES, surface.indexCount, GL_UNSIGNED_INT, nullptr);
    
    surface.va->Unbind();
    surface.ib->Unbind();
    shader.Unbind();
}

void Surface::CreateSurface(float width, float height, float depth, glm::vec3 color) {
    float halfWidth = width / 2.0f;
    float halfHeight = height / 2.0f;
    float halfDepth = depth / 2.0f;
    
    std::vector<float> vertices = {
        // Front face (z+)
        -halfWidth, -halfHeight,  halfDepth,  0.0f,  0.0f,  1.0f,
         halfWidth, -halfHeight,  halfDepth,  0.0f,  0.0f,  1.0f,
         halfWidth,  halfHeight,  halfDepth,  0.0f,  0.0f,  1.0f,
        -halfWidth,  halfHeight,  halfDepth,  0.0f,  0.0f,  1.0f,
        
        // Back face (z-)
        -halfWidth, -halfHeight, -halfDepth,  0.0f,  0.0f, -1.0f,
         halfWidth, -halfHeight, -halfDepth,  0.0f,  0.0f, -1.0f,
         halfWidth,  halfHeight, -halfDepth,  0.0f,  0.0f, -1.0f,
        -halfWidth,  halfHeight, -halfDepth,  0.0f,  0.0f, -1.0f,
        
        // Top face (y+)
        -halfWidth,  halfHeight, -halfDepth,  0.0f,  1.0f,  0.0f,
         halfWidth,  halfHeight, -halfDepth,  0.0f,  1.0f,  0.0f,
         halfWidth,  halfHeight,  halfDepth,  0.0f,  1.0f,  0.0f,
        -halfWidth,  halfHeight,  halfDepth,  0.0f,  1.0f,  0.0f,
        
        // Bottom face (y-)
        -halfWidth, -halfHeight, -halfDepth,  0.0f, -1.0f,  0.0f,
         halfWidth, -halfHeight, -halfDepth,  0.0f, -1.0f,  0.0f,
         halfWidth, -halfHeight,  halfDepth,  0.0f, -1.0f,  0.0f,
        -halfWidth, -halfHeight,  halfDepth,  0.0f, -1.0f,  0.0f,
        
        // Right face (x+)
         halfWidth, -halfHeight, -halfDepth,  1.0f,  0.0f,  0.0f,
         halfWidth,  halfHeight, -halfDepth,  1.0f,  0.0f,  0.0f,
         halfWidth,  halfHeight,  halfDepth,  1.0f,  0.0f,  0.0f,
         halfWidth, -halfHeight,  halfDepth,  1.0f,  0.0f,  0.0f,
        
        // Left face (x-)
        -halfWidth, -halfHeight, -halfDepth, -1.0f,  0.0f,  0.0f,
        -halfWidth,  halfHeight, -halfDepth, -1.0f,  0.0f,  0.0f,
        -halfWidth,  halfHeight,  halfDepth, -1.0f,  0.0f,  0.0f,
        -halfWidth, -halfHeight,  halfDepth, -1.0f,  0.0f,  0.0f
    };
    
    std::vector<unsigned int> indices = {
        // Front face
        0, 1, 2,  2, 3, 0,
        // Back face
        4, 6, 5,  6, 4, 7,
        // Top face
        8, 9, 10,  10, 11, 8,
        // Bottom face
        12, 14, 13,  14, 12, 15,
        // Right face
        16, 17, 18,  18, 19, 16,
        // Left face
        20, 22, 21,  22, 20, 23
    };
    
    surface.va = new VertexArray();
    surface.vb = new VertexBuffer(vertices.data(), vertices.size() * sizeof(float));
    surface.ib = new ElementBuffer(indices.data(), indices.size() * sizeof(unsigned int));
    
    VertexBufferLayout layout;
    layout.Push<float>(3); // Position
    layout.Push<float>(3); // Normal
    
    surface.va->AddBuffer(*surface.vb, layout);
    
    surface.indexCount = indices.size();
    surface.color = color;
}

void Surface::CleanupMesh(SurfaceMesh& mesh) {
    if (mesh.va) {
        delete mesh.va;
        mesh.va = nullptr;
    }
    if (mesh.vb) {
        delete mesh.vb;
        mesh.vb = nullptr;
    }
    if (mesh.ib) {
        delete mesh.ib;
        mesh.ib = nullptr;
    }
    mesh.indexCount = 0;
}