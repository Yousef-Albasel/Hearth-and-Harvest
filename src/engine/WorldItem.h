#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include "aabb.h"
#include "Inventory.h"
#include "../Vendor/Shader.h"

class Model;
class Terrain;

class WorldItem {
public:
    WorldItem();
    ~WorldItem();
    
    void Init(Model* sharedModel, ItemType itemType, const glm::vec3& pos, float scale = 0.01f);
    void Update(float dt, Terrain* terrain);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection);
    
    bool IsActive() const { return active; }
    void SetActive(bool a) { active = a; }
    bool IsGrounded() const { return physics.isGrounded; }
    
    ItemType GetItemType() const { return type; }
    glm::vec3 GetPosition() const { return position; }
    AABB GetAABB() const { return aabb; }
    
    float GetDistanceTo(const glm::vec3& point) const;
    
private:
    void UpdateAABB();
    
    Model* model = nullptr;  // Shared, not owned
    ItemType type = ItemType::None;
    glm::vec3 position;
    float rotation;
    float scale;
    float bobTime = 0.0f;     // For hover bobbing animation
    PhysicsComponent physics;
    AABB aabb;
    bool active = false;
    
    glm::vec3 aabbHalfSize;
};
