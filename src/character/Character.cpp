#include "Character.h"

Character::Character() 
    : worldPosition(0.0f, 0.0f, 0.0f),
      worldRotation(0.0f),
      animationTime(0.0f),
      aabbSize(0.8f, 2.5f, 0.6f),
      sm(CharacterState::Idle)
{
    physics.mass = 70.0f;
    physics.useGravity = true;
    
    animations[CharacterState::Idle] = std::make_unique<IdleAnimation>();
    animations[CharacterState::Walking] = std::make_unique<WalkAnimation>();
    animations[CharacterState::Running] = std::make_unique<RunAnimation>();
    animations[CharacterState::Jumping] = std::make_unique<JumpAnimation>();
}

Character::~Character() {
    skeleton.Cleanup();
}

void Character::Init() {
    skeleton.Init();
    UpdateAABB();
}

void Character::Update(float dt) {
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

void Character::Move(const glm::vec3& direction, float speed, float dt, bool isRunning) {
    float len = glm::length(direction);
    
    if (len > 0.01f) {
        if (isRunning) {
            sm.ChangeState(CharacterState::Running, 0.1f);
        } else {
            sm.ChangeState(CharacterState::Walking, 0.15f);
        }
        
        glm::vec3 dir = glm::normalize(direction);
        worldPosition += dir * speed * dt;
        
        float targetRotation = atan2f(dir.x, dir.z);
        float angleDiff = targetRotation - worldRotation;
        
        while (angleDiff > glm::pi<float>()) angleDiff -= 2.0f * glm::pi<float>();
        while (angleDiff < -glm::pi<float>()) angleDiff += 2.0f * glm::pi<float>();
        
        worldRotation += angleDiff * 10.0f * dt;
    }
    else {
        sm.ChangeState(CharacterState::Idle, 0.25f);
    }
}

void Character::Jump(float jumpForce) {
    if (IsGrounded()) { 
        physics.ApplyJumpImpulse(jumpForce);
        sm.ChangeState(CharacterState::Jumping, 0.1f);
    }
}

void Character::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection) {
    shader.Bind();
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    
    skeleton.Render(shader, GetWorldTransform());
}

glm::mat4 Character::GetWorldTransform() const {
    glm::mat4 transform = glm::translate(glm::mat4(1.0f), worldPosition);
    transform = glm::rotate(transform, worldRotation, glm::vec3(0.0f, 1.0f, 0.0f));
    return transform;
}

void Character::UpdateAABB() {
    glm::vec3 halfSize = aabbSize * 0.5f;
    aabb.min = worldPosition - halfSize;
    aabb.max = worldPosition + halfSize;
}

void Character::ApplyForce(const glm::vec3& force) {
    physics.ApplyForce(force);
}

void Character::HandleCollision(const AABB& otherAABB) {
    if (CheckAABBCollision(aabb, otherAABB)) {
        glm::vec3 penetration = GetPenetrationVector(aabb, otherAABB);
        worldPosition += penetration;
        UpdateAABB();
        physics.ResolveCollision(penetration);
    }
}