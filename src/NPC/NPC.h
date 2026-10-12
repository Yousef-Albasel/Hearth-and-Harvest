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
#include "character/CharacterModel.h"

class NPC{
    private:
        std::string m_name;
        // Components - keep skeleton for animation data (rotations)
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
        std::string previewAnimation;
        float previewTime = 0.0f;
        float previewSpeed = 1.0f;
        bool previewLoop = true;
        std::map<CharacterState, std::unique_ptr<Animation>> animations;

        // 3D Model
        std::unique_ptr<CharacterModel> characterModel;
        ModelType currentModelType;
        float modelScale;
        bool useModel;  // true = render FBX model, false = render skeleton boxes

        float worldScale = 1.0f;
        bool previewPaused = false;
    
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
            previewAnimation.clear();
            sm.ChangeState(newState, 0.15f); 
        }
        
        glm::mat4 GetWorldTransform() const;
        bool IsGrounded() const { return physics.isGrounded; }
        AABB GetAABB() const { return aabb; }

        // Model management
        void LoadModel(ModelType type);
        ModelType GetModelType() const { return currentModelType; }
        bool IsUsingModel() const { return useModel; }
        void SetUseModel(bool use) { useModel = use; }
        bool HasBones() const { return characterModel && characterModel->HasBones(); }

        // Public game API used by the scene/editor; UI code never reaches into components.
        glm::vec3 GetPosition() const { return worldPosition; }
        float GetRotation() const { return worldRotation; }
        float GetScale() const { return worldScale; }
        float GetGroundOffset() const { return aabbSize.y * worldScale * 0.5f; }
        void SetTransform(glm::vec3 position, float yaw, float scale);
        void ResolveGround(Farm& farm);
        const PhysicsComponent& GetPhysics() const { return physics; }
        CharacterModel* GetModel() { return characterModel.get(); }
        const CharacterModel* GetModel() const { return characterModel.get(); }
        void StartPreview(const std::string& clip);
        void StopPreview() { previewAnimation.clear(); previewPaused = false; }
        void AdvancePreview(float dt);
        const std::string& GetPreviewClip() const { return previewAnimation; }
        float GetPreviewTime() const { return previewTime; }
        void SetPreviewTime(float time) { previewTime = time < 0 ? 0 : time; }
        float GetPreviewSpeed() const { return previewSpeed; }
        void SetPreviewSpeed(float speed) { previewSpeed = speed; }
        bool IsPreviewLooping() const { return previewLoop; }
        void SetPreviewLooping(bool loop) { previewLoop = loop; }
        bool IsPreviewPaused() const { return previewPaused; }
        void SetPreviewPaused(bool paused) { previewPaused = paused; }

        // Actions
        void Move(const glm::vec3& targetPosition, float speed, float dt);
        void Move(int x, int y, float speed, float dt);
        void Plant(Farm* farm, const glm::vec3& targetPosition, float speed, float dt);
        void Water(Farm* farm, const glm::vec3& targetPosition, float speed, float dt);
        void Harvest(Farm* farm, const glm::vec3& targetPosition, float speed, float dt);
        void Idle();
        void Wander(const glm::vec3& targetPosition, float speed, float dt);

    

};
