#pragma once

class Farm;

#include <string>
#include <memory>
#include <map>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Vendor/Shader.h"
#include "Vendor/VertexArray.h"
#include "Vendor/VertexBufferLayout.h"
#include "Vendor/ElementBuffer.h"

#include "character/CharacterAnimation.h"
#include "character/StateMachine.h"
#include "character/Skeleton.h"
#include "engine/aabb.h"
class NPC{
    private:
        std::string m_name;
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
    
    public:
    
        NPC();
        ~NPC();
        void Init();
        void Update(float dt);
        void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection);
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

        // Actions
        void Move(const glm::vec3& targetPosition, float speed, float dt);
        void Move(int x, int y, float speed, float dt);
        void Plant(Farm* farm, const glm::vec3& targetPosition, float speed, float dt);
        void Water(Farm* farm, const glm::vec3& targetPosition, float speed, float dt);
        void Harvest(Farm* farm, const glm::vec3& targetPosition, float speed, float dt);
        void Idle();
        void Wander(const glm::vec3& targetPosition, float speed, float dt);

    

};