#pragma once
#include "engine/aabb.h"

class FirstPersonController {
public:
    void SetPosition(const glm::vec3& feetPosition) { m_position = feetPosition; }
    void Move(const glm::vec3& direction, float speed, float dt);
    void Jump(float impulse = 15.0f);
    void Update(float dt, float groundHeight);

    glm::vec3 GetPosition() const { return m_position; }
    glm::vec3 GetEyePosition() const { return m_position + glm::vec3(0.0f, 2.3f, 0.0f); }
    glm::vec3 GetVelocity() const { return m_physics.velocity; }
    bool IsGrounded() const { return m_physics.isGrounded; }

private:
    glm::vec3 m_position{0.0f}; // feet
    PhysicsComponent m_physics;
};
