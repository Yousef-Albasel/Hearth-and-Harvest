#include "NPC.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include "environment/Farm.h"
NPC::NPC() 
    : worldPosition(0.0f, 0.0f, 0.0f),
      worldRotation(0.0f),
      animationTime(0.0f),
      aabbSize(0.8f, 2.5f, 0.6f),
      sm(CharacterState::Idle)
{
    physics.mass = 70.0f;
    physics.useGravity = true;
    
    animations[CharacterState::Idle]     = std::make_unique<IdleAnimation>();
    animations[CharacterState::Walking]  = std::make_unique<WalkAnimation>();
    animations[CharacterState::Running]  = std::make_unique<RunAnimation>();
    animations[CharacterState::Jumping]  = std::make_unique<JumpAnimation>();
    animations[CharacterState::UsingTool] = std::make_unique<ToolUseAnimation>();
}

NPC::~NPC() {
    skeleton.Cleanup();
}

void NPC::Init() {
    skeleton.Init();
    UpdateAABB();
}

void NPC::Update(float dt) {
    physics.Update(dt);
    worldPosition.y += physics.velocity.y * dt;
    animationTime += dt;
    sm.Update(dt);
    
    skeleton.ResetPose();
    
    float blendNew = sm.GetBlend();
    float blendOld = sm.GetInverseBlend();

    animations[sm.current]->Apply(
        skeleton.pelvis, skeleton.chest, skeleton.neck, skeleton.head,
        skeleton.leftUpperArm, skeleton.leftForearm, skeleton.leftHand,
        skeleton.rightUpperArm, skeleton.rightForearm, skeleton.rightHand,
        skeleton.leftThigh, skeleton.leftShin, skeleton.leftFoot,
        skeleton.rightThigh, skeleton.rightShin, skeleton.rightFoot,
        animationTime, blendNew
    );

    if (sm.isTransitioning) {
        animations[sm.previous]->Apply(
            skeleton.pelvis, skeleton.chest, skeleton.neck, skeleton.head,
            skeleton.leftUpperArm, skeleton.leftForearm, skeleton.leftHand,
            skeleton.rightUpperArm, skeleton.rightForearm, skeleton.rightHand,
            skeleton.leftThigh, skeleton.leftShin, skeleton.leftFoot,
            skeleton.rightThigh, skeleton.rightShin, skeleton.rightFoot,
            animationTime, blendOld
        );
    }

    if (sm.current == CharacterState::Jumping && IsGrounded()) {
        sm.ChangeState(CharacterState::Idle, 0.15f); 
    }
    
    UpdateAABB();
}


void NPC::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection) {
    shader.Bind();
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    
    skeleton.Render(shader, GetWorldTransform());
}

glm::mat4 NPC::GetWorldTransform() const {
    glm::mat4 transform = glm::translate(glm::mat4(1.0f), worldPosition);
    transform = glm::rotate(transform, worldRotation, glm::vec3(0.0f, 1.0f, 0.0f));
    return transform;
}

void NPC::UpdateAABB() {
    glm::vec3 halfSize = aabbSize * 0.5f;
    aabb.min = worldPosition - halfSize;
    aabb.max = worldPosition + halfSize;
}

void NPC::ApplyForce(const glm::vec3& force) {
    physics.ApplyForce(force);
}

void NPC::HandleCollision(const AABB& otherAABB) {
    if (CheckAABBCollision(aabb, otherAABB)) {
        glm::vec3 penetration = GetPenetrationVector(aabb, otherAABB);
        worldPosition += penetration;
        UpdateAABB();
        physics.ResolveCollision(penetration);
    }
}

void NPC::Move(const glm::vec3& targetPosition, float speed, float dt)
{
    glm::vec3 direction = targetPosition - worldPosition;
    direction.y = 0.0f;

    float distance = glm::length(direction);
    const float stopDistance = 0.1f;

    if (distance <= stopDistance) {
        sm.ChangeState(CharacterState::Idle, 0.25f);
        return;
    }

    glm::vec3 dir = direction / distance;

    sm.ChangeState(CharacterState::Walking, 0.15f);
    float step = std::min(speed * dt, distance);
    worldPosition += dir * step;
    float targetRotation = atan2f(dir.x, dir.z);

    float angleDiff = targetRotation - worldRotation;

    while (angleDiff > glm::pi<float>())
        angleDiff -= 2.0f * glm::pi<float>();

    while (angleDiff < -glm::pi<float>())
        angleDiff += 2.0f * glm::pi<float>();

    float rotationSpeed = 10.0f;
    worldRotation += angleDiff *
        (1.0f - expf(-rotationSpeed * dt));
}

void NPC::Plant(Farm* farm, const glm::vec3& targetPosition, float speed, float dt) {
    glm::vec3 direction = targetPosition - worldPosition;
    direction.y = 0.0f;
    
    if (glm::length(direction) > 0.1f) {
        Move(targetPosition, speed, dt);
    } else {
        if (sm.current != CharacterState::UsingTool) {
            sm.ChangeState(CharacterState::UsingTool, 0.15f);
            if (farm) farm->Interact(targetPosition.x, targetPosition.z);
        }
    }
}

void NPC::Water(Farm* farm, const glm::vec3& targetPosition, float speed, float dt) {
    glm::vec3 direction = targetPosition - worldPosition;
    direction.y = 0.0f;
    
    if (glm::length(direction) > 0.1f) {
        Move(targetPosition, speed, dt);
    } else {
        if (sm.current != CharacterState::UsingTool) {
            sm.ChangeState(CharacterState::UsingTool, 0.15f);
            if (farm) farm->Interact(targetPosition.x, targetPosition.z);
            
        }
    }
}

void NPC::Harvest(Farm* farm, const glm::vec3& targetPosition, float speed, float dt) {
    glm::vec3 direction = targetPosition - worldPosition;
    direction.y = 0.0f;
    
    if (glm::length(direction) > 0.1f) {
        Move(targetPosition, speed, dt);
    } else {
        if (sm.current != CharacterState::UsingTool) {
            sm.ChangeState(CharacterState::UsingTool, 0.15f);
            if (farm) farm->Interact(targetPosition.x, targetPosition.z);
            
        }
    }
}

void NPC::Idle() {
    sm.ChangeState(CharacterState::Idle, 0.25f);
}

void NPC::Wander(const glm::vec3& targetPosition, float speed, float dt) {
    Move(targetPosition, speed, dt);
}
