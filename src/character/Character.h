#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>
#include "Vendor/Shader.h"
#include "Vendor/VertexArray.h"
#include "Vendor/VertexBufferLayout.h"
#include "Vendor/Shader.h"
#include <Vendor/ElementBuffer.h>
#include "character/CharacterAnimation.h"
#include "engine/aabb.h"
#include "character/StateMachine.h"
#include <map>
#include "Skeleton.h"


#pragma once

class Character {
public:
    // Components
    Skeleton skeleton;
    StateMachine sm;
    PhysicsComponent physics;
    
    // Transform
    glm::vec3 worldPosition;
    float worldRotation;
    
    // Collision
    AABB aabb;
    glm::vec3 aabbSize;
    
    // Animation
    float animationTime;
    std::map<CharacterState, std::unique_ptr<Animation>> animations;
    friend class Renderer;
    
    Character();
    ~Character();
    
    void Init();
    void Update(float dt);
    void Move(const glm::vec3& direction, float speed, float dt, bool isRunning);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection);
    void Jump(float jumpForce);
    bool IsJumping() const { return sm.current == CharacterState::Jumping; }
    void HandleCollision(const AABB& otherAABB);
    void ApplyForce(const glm::vec3& force);
    void UpdateAABB();

    CharacterState GetCurrentState() const { return sm.current; }
    float GetAnimationTime() const { return animationTime; }
    void SetState(CharacterState newState) { 
        sm.ChangeState(newState, 0.15f); 
    }
    
    glm::mat4 GetWorldTransform() const;

    bool IsGrounded() const { return physics.isGrounded; }
    AABB GetAABB() const { return aabb; }
};