#include "FirstPersonController.h"
#include <algorithm>

void FirstPersonController::Move(const glm::vec3& direction, float speed, float dt) {
    const glm::vec3 horizontal(direction.x, 0.0f, direction.z);
    const float length = glm::length(horizontal);
    if (length > 0.0001f)
        m_position += horizontal / length * speed * std::max(dt, 0.0f);
}

void FirstPersonController::Jump(float impulse) {
    if (m_physics.isGrounded) m_physics.ApplyJumpImpulse(impulse);
}

void FirstPersonController::Update(float dt, float groundHeight) {
    dt = std::max(dt, 0.0f);
    m_physics.Update(dt);
    m_position.y += m_physics.velocity.y * dt;
    if (m_position.y <= groundHeight) {
        m_position.y = groundHeight;
        m_physics.velocity.y = 0.0f;
        m_physics.isGrounded = true;
    }
}
