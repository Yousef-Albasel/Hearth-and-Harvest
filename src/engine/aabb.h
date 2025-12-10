#pragma once
#include <glm/glm.hpp>

struct AABB {
    glm::vec3 min;
    glm::vec3 max;
    
    AABB() : min(0.0f), max(0.0f) {}
    AABB(const glm::vec3& min, const glm::vec3& max) : min(min), max(max) {}
    
    glm::vec3 getCenter() const {
        return (min + max) * 0.5f;
    }
    
    glm::vec3 getSize() const {
        return max - min;
    }
    
    void setCenter(const glm::vec3& center) {
        glm::vec3 halfSize = getSize() * 0.5f;
        min = center - halfSize;
        max = center + halfSize;
    }
};

inline bool CheckAABBCollision(const AABB& a, const AABB& b) {
    return (a.min.x <= b.max.x && a.max.x >= b.min.x) &&
           (a.min.y <= b.max.y && a.max.y >= b.min.y) &&
           (a.min.z <= b.max.z && a.max.z >= b.min.z);
}

inline glm::vec3 GetPenetrationVector(const AABB& a, const AABB& b) {
    glm::vec3 penetration(0.0f);
    
    float xOverlap = glm::min(a.max.x, b.max.x) - glm::max(a.min.x, b.min.x);
    float yOverlap = glm::min(a.max.y, b.max.y) - glm::max(a.min.y, b.min.y);
    float zOverlap = glm::min(a.max.z, b.max.z) - glm::max(a.min.z, b.min.z);
    
    if (xOverlap < yOverlap && xOverlap < zOverlap) {
        penetration.x = (a.getCenter().x < b.getCenter().x) ? -xOverlap : xOverlap;
    } else if (yOverlap < zOverlap) {
        penetration.y = (a.getCenter().y < b.getCenter().y) ? -yOverlap : yOverlap;
    } else {
        penetration.z = (a.getCenter().z < b.getCenter().z) ? -zOverlap : zOverlap;
    }
    
    return penetration;
}

struct PhysicsComponent {
    glm::vec3 velocity;
    glm::vec3 acceleration;
    float mass;
    bool isGrounded;
    bool useGravity;
    
    PhysicsComponent() 
        : velocity(0.0f)
        , acceleration(0.0f)
        , mass(1.0f)
        , isGrounded(false)
        , useGravity(true)
    {}
    
    void ApplyForce(const glm::vec3& force) {
        acceleration += force;
    }
    
    void Update(float deltaTime) {
        isGrounded = false;
        acceleration.y -= 9.81f * 5.0f;
        velocity += acceleration * deltaTime;
        acceleration = glm::vec3(0.0f);
    }
    void ApplyJumpImpulse(float jumpPower) {
        velocity.y = jumpPower;
        isGrounded = false;
    }
    
    void ResolveCollision(const glm::vec3& penetration) {
        if (penetration.x != 0.0f) velocity.x = 0.0f;
        if (penetration.y != 0.0f) {
            velocity.y = 0.0f;
            if (penetration.y > 0.0f) {
                isGrounded = true;
            }
        }
        if (penetration.z != 0.0f) velocity.z = 0.0f;
    }
};