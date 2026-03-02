#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>
#include "Vendor/Shader.h"
#include "Vendor/VertexArray.h"
#include "Vendor/VertexBufferLayout.h"
#include <Vendor/ElementBuffer.h>
#include <map>

struct Mesh {
    VertexArray* va;
    VertexBuffer* vb;
    ElementBuffer* ib;
    unsigned int indexCount;
    glm::vec3 color;
    
    Mesh() : va(nullptr), vb(nullptr), ib(nullptr), indexCount(0), color(1.0f) {}
};

// Body parts data structure
struct BodyPart{
    Mesh mesh;
    glm::vec3 position;
    glm::vec3 rotation;
    glm::vec3 pivotPoint;
    glm::vec3 scale;
    BodyPart* parent;
    glm::mat4 cachedWorldTransform;  // Stored during render for item attachment
        BodyPart() : position(0.0f), rotation(0.0f), pivotPoint(0.0f), 
        scale(1.0f), parent(nullptr), cachedWorldTransform(1.0f) {}
};