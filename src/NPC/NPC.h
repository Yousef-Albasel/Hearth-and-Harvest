#pragma once
#include "Persona.h"
#include "Action.h"
#include "environment/Tile.h"

class Farm;

#include <string>
#include <memory>
#include <map>
#include <vector>
#include <algorithm>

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
        // Identity and persona. The id is the persona filename and never changes.
        std::string id = "npc_01";
        NPCTraits traits;

        // Work
        JobQueue jobs;
        std::string lastJobResult;
        float workTimer = 0.0f;   // > 0 while playing the tool animation after a job
        float planTimer = 0.0f;   // seconds until the idle NPC asks for new jobs
        Job activity;              // the activity in progress while activityHours > 0
        float activityHours = 0.0f; // game hours left at the current activity
        bool hidden = false;       // asleep indoors
        float sitAmount = 0.0f;    // 0 standing .. 1 seated (tavern visits); eases over ~0.4 s
        int storedCrops = 0;       // crops kept in the barn (saved with the world)
        float moveSpeed = 3.0f;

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

        float worldScale = 1.0f;
        bool previewPaused = false;
    
    public:
    
        NPC();
        ~NPC();
        void Init(ModelType type = ModelType::Peasant1);
        void Init(ModelType type, std::unique_ptr<CharacterModel> loadedModel);
        const std::string& GetId() const { return id; }
        void SetId(std::string value) { id = std::move(value); }
        const NPCTraits& GetTraits() const { return traits; }
        void SetTraits(NPCTraits value) { traits = std::move(value); }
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
        bool HasBones() const { return characterModel && characterModel->HasBones(); }

        // Public game API used by the scene/editor; UI code never reaches into components.
        glm::vec3 GetPosition() const { return worldPosition; }
        float GetRotation() const { return worldRotation; }
        float GetScale() const { return worldScale; }
        float GetGroundOffset() const { return aabbSize.y * worldScale * 0.5f; }
        void SetTransform(glm::vec3 position, float yaw, float scale);
        void RestoreModel(ModelType type, std::unique_ptr<CharacterModel> loadedModel) noexcept;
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

        // Jobs: the NPC works through its queue one job at a time.
        const JobQueue& GetJobs() const { return jobs; }
        void QueueJob(const Job& job) { jobs.push_back(job); }
        void ClearJobs();
        void FailJob(const std::string& reason);
        bool IsBusy() const { return !jobs.empty() || workTimer > 0 || activityHours > 0; }
        bool ReadyToPlan(float dt);
        // dt: real seconds (walking, tool animation); gameHours: clock time that passed (activities);
        // hourOfDay: the clock now, for activities that last until a set hour.
        void UpdateJobs(Farm& farm, float dt, float gameHours, float hourOfDay);
        // What the NPC is doing now, for the inspector: "Sleep (5.2 h left)", "Water tile (51, 24)"...
        std::string CurrentJobText() const;
        bool IsHidden() const { return hidden; }
        bool IsSeated() const { return sitAmount > 0; }
        static constexpr float SeatHeight = .48f; // stool top, world units
        static constexpr float HipHeight = .92f;  // pelvis above the feet when standing (people_unity models)
        int GetStoredCrops() const { return storedCrops; }
        void SetStoredCrops(int crops) { storedCrops = std::max(0, crops); }
        // True while the NPC is at, or on its way to, a job of this type (tavern seat reservations).
        bool Holds(JobType type) const;
        int tavernPayment = 0;         // coins paid at the end of a tavern visit; the scene hands them to the keeper
        float stuckTime = 0.0f;        // real seconds spent pushing against something without moving
        float hoursSinceWell = 100.0f; // game hours; the planner sends the NPC to the well every 8 h
        const std::string& GetLastJobResult() const { return lastJobResult; }
        float GetMoveSpeed() const { return moveSpeed; }
        void SetMoveSpeed(float speed) { moveSpeed = std::clamp(speed, .1f, 15.0f); }

        // Actions
        void Move(const glm::vec3& targetPosition, float speed, float dt);
        void Idle();

    private:
        std::string StateClip(CharacterState state) const;
        std::vector<glm::vec3> route; // waypoints to the current job's tile
        int routeX = -1, routeZ = -1;
        bool DoJob(Farm& farm, const Job& job);

};
