#include "WorldItem.h"
#include "../Vendor/Model.h"
#include "../environment/Terrain.h"
#include <iostream>

WorldItem::WorldItem()
    : position(0.0f), rotation(0.0f), scale(0.01f),
      active(false), aabbHalfSize(0.3f, 0.5f, 0.3f)
{
    physics.useGravity = true;
    physics.mass = 2.0f;
}

WorldItem::~WorldItem() {
    // Model is shared, don't delete
}

void WorldItem::Init(Model* sharedModel, ItemType itemType, const glm::vec3& pos, float itemScale) {
    model = sharedModel;
    type = itemType;
    position = pos;
    scale = itemScale;
    rotation = 0.0f;
    active = true;
    physics.velocity = glm::vec3(0.0f);
    physics.isGrounded = false;
    
    // Set AABB size based on item type
    switch (type) {
        case ItemType::Pitchfork:
            aabbHalfSize = glm::vec3(0.3f, 0.4f, 0.3f);
            break;
        default:
            aabbHalfSize = glm::vec3(0.3f, 0.3f, 0.3f);
            break;
    }
    
    UpdateAABB();
    std::cout << "WorldItem spawned at (" << pos.x << ", " << pos.y << ", " << pos.z << ")" << std::endl;
}

void WorldItem::Update(float dt, Terrain* terrain) {
    if (!active) return;
    
    // Apply gravity
    if (!physics.isGrounded) {
        physics.Update(dt);
        position.y += physics.velocity.y * dt;
    }
    
    // Ground collision
    if (terrain) {
        float terrainHeight = terrain->GetHeightAt(position.x, position.z);
        if (position.y <= terrainHeight + 0.3f) {
            position.y = terrainHeight + 0.3f;
            physics.velocity.y = 0.0f;
            physics.isGrounded = true;
        }
    }
    
    // Gentle bobbing when on ground (no rotation)
    if (physics.isGrounded) {
        bobTime += dt;
    }
    
    UpdateAABB();
}

void WorldItem::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection) {
    if (!active || !model) return;
    
    shader.Bind();
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    
    // Bob offset when on ground
    float bobOffset = physics.isGrounded ? sinf(bobTime * 2.0f) * 0.08f : 0.0f;
    glm::vec3 renderPos = position + glm::vec3(0.0f, bobOffset, 0.0f);
    
    glm::mat4 modelMatrix = glm::mat4(1.0f);
    modelMatrix = glm::translate(modelMatrix, renderPos);
    modelMatrix = glm::scale(modelMatrix, glm::vec3(scale));
    modelMatrix = modelMatrix * model->GetCorrectionTransform();
    
    shader.SetUniformMat4f("model", modelMatrix);
    model->DrawWithColors(shader);
}

float WorldItem::GetDistanceTo(const glm::vec3& point) const {
    glm::vec3 diff = position - point;
    return glm::length(diff);
}

void WorldItem::UpdateAABB() {
    aabb.min = position - aabbHalfSize;
    aabb.max = position + aabbHalfSize;
}
