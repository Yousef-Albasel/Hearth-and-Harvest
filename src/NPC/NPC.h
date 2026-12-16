#pragma once
#include "Persona.h"
#include "Action.h"
#include "Needs.h"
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
        bool hasBed = false, inBed = false; // inBed: asleep and drawn lying on the bed
        glm::vec3 bedSpot{0}, bedReturn{0}; // bedReturn: where the villager stood before lying down
        glm::vec2 bedHead{0, -1};
        float bedReturnYaw = 0;
        void LieDown();
        void GetUp();
        float sitAmount = 0.0f;    // 0 standing .. 1 seated (tavern visits); eases over ~0.4 s
        int storedCrops = 0;       // crops kept in the barn (saved with the world)
        float moveSpeed = 3.0f;

        // Needs-based life (UtilityPlanner.h). The scene drains needs with the clock and plans
        // when the queue runs dry; activities fill needs when they end.
        Needs needs;
        Chores chores;
        DailyGoal goal;
        double clockNow = 0;        // GameClock::totalHours, for chores done
        std::string planNote;      // the last plan's top options with scores, for the inspector
        // Animation beyond the state clips (names from activities.json, already checked on the model).
        std::string actionClip;     // playing while at an activity or working ("" = the state's clip)
        bool actionLoop = true;
        float actionTime = 0;       // seconds since actionClip started
        std::string queuedClip;     // loop clip after a one-shot intro (sitting down)
        std::string handProp;       // hand prop id while at an activity
        bool clipSeated = false;    // the seated pose comes from the clip, not the procedural overlay
        std::string emoteClip;      // a short gesture (wave, argue, talk) over everything else
        float emoteTimer = 0;
        struct MovementClips { std::string run, carry, tired, sitDown, standUp; } movementClips;
        // Cross-fade between clips (Render): the clip shown last frame, and the one fading out.
        std::string shownClip, fadeClip;
        double shownClipTime = 0, fadeClipTime = 0, fadeStart = 0;
        bool shownLoop = true, fadeLoop = true;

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
        NPCTraits& EditTraits() { return traits; } // coins and goods change hands in conversation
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
        // A bed inside the villager's own house (Doors::Beds): asleep, the villager lies on it instead of
        // vanishing indoors. spot: the mattress top centre; head: the direction the pillow end points.
        void SetBed(glm::vec3 spot, glm::vec2 head) { bedSpot = spot; bedHead = head; hasBed = true; }
        void ClearBed() { hasBed = false; }
        bool HasBed() const { return hasBed; }
        glm::vec3 BedSpot() const { return bedSpot; }
        bool InBed() const { return inBed; }
        bool IsSeated() const { return sitAmount > 0 || (activityHours > 0 && clipSeated); }
        // Walking the last stretch to a seat: seats sit inside their bench's collider, so the scene
        // lets the villager step through it instead of sliding around it forever.
        bool ApproachingSeat() const {
            if (jobs.empty() || activityHours > 0) return false;
            const Job& job = jobs.front();
            if (!(job.seated || job.type == JobType::VisitTavern) || job.spot == glm::vec3(0)) return false;
            const float dx = job.spot.x - worldPosition.x, dz = job.spot.z - worldPosition.z;
            return dx * dx + dz * dz < 1.6f * 1.6f;
        }
        int GetStoredCrops() const { return storedCrops; }
        void SetStoredCrops(int crops) { storedCrops = std::max(0, crops); }
        // True while the NPC is at, or on its way to, a job of this type (tavern seat reservations).
        bool Holds(JobType type) const;
        // What it agreed to do in conversation ("go to the tavern"); neighbours leave it be until done.
        std::string errand;
        bool OnErrand() const { return !errand.empty() && IsBusy(); }
        int tavernPayment = 0;         // coins paid at the end of a tavern visit; the scene hands them to the keeper
        float stuckTime = 0.0f;        // real seconds spent pushing against something without moving
        const std::string& GetLastJobResult() const { return lastJobResult; }
        float GetMoveSpeed() const { return moveSpeed; }
        void SetMoveSpeed(float speed) { moveSpeed = std::clamp(speed, .1f, 15.0f); }

        // Needs, plans and gestures.
        Needs& GetNeeds() { return needs; }
        const Needs& GetNeeds() const { return needs; }
        Chores& GetChores() { return chores; }
        const Chores& GetChores() const { return chores; }
        const DailyGoal& GetDailyGoal() const { return goal; }
        void SetDailyGoal(DailyGoal value) { goal = std::move(value); } // hook for an LLM's daily plan
        void PassTime(float gameHours, double now) {
            clockNow = now;
            const bool resting = activityHours > 0 && (activity.type == JobType::Rest || activity.seated ||
                activity.type == JobType::VisitTavern || activity.type == JobType::Eat);
            needs.Pass(gameHours, hidden, resting);
        }
        const std::string& GetPlanNote() const { return planNote; }
        void SetPlanNote(std::string note) { planNote = std::move(note); }
        void SetMovementClips(MovementClips clips) { movementClips = std::move(clips); }
        // Plays a clip the model has for a few seconds (only while not walking).
        void Emote(const std::string& clip, float seconds);
        bool IsEmoting() const { return emoteTimer > 0; }
        const std::string& GetHandProp() const { return handProp; }
        // World transform of a rig bone in the last drawn pose, without the model's scale.
        bool BoneTransform(const std::string& bone, glm::mat4& out) const;
        bool HoldsSpot(int spotIndex) const;       // at, or on the way to, this activity spot
        int HeldSpot() const;                      // the activity spot it is at or heading to (-1 none)
        bool IsChasing() const { return !jobs.empty() && jobs.front().type == JobType::Chase; }
        const Job* CurrentActivity() const { return activityHours > 0 ? &activity : nullptr; }

        // Actions
        void Move(const glm::vec3& targetPosition, float speed, float dt);
        void Idle();
        // Conversation: stand still (or stay seated) and turn toward the speaker. Jobs wait meanwhile.
        void Listen(const glm::vec3& speaker, float dt);

    private:
        std::string StateClip(CharacterState state) const;
        void PlayAction(const std::string& clip, bool loop);
        bool HasClip(const std::string& clip) const { return !clip.empty() && characterModel && characterModel->HasAnimation(clip); }
        mutable glm::mat4 lastModelTransform{1.0f}; // last Render transform (bones are relative to it)
        mutable bool drawn = false;
        std::vector<glm::vec3> route; // waypoints to the current job's tile
        int routeX = -1, routeZ = -1;
        bool DoJob(Farm& farm, const Job& job);

};
