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
      sm(CharacterState::Idle),
      currentModelType(ModelType::Peasant1),
      modelScale(1.0f),
      useModel(true)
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

    // Load default model
    LoadModel(currentModelType);
}

void NPC::LoadModel(ModelType type) {
    currentModelType = type;

    characterModel = std::make_unique<CharacterModel>();

    if (characterModel->LoadModel(type)) {
        // Scale model to approximately 2.5 units tall (matching our skeleton)
        float modelHeight = characterModel->GetModelHeight();
        if (modelHeight > 0.001f) {
            modelScale = 2.5f / modelHeight;
        }
        useModel = true;
        if (!previewAnimation.empty() && !characterModel->HasAnimation(previewAnimation)) previewAnimation.clear();
        std::cout << "[NPC] Loaded model: " << GetModelTypeName(type)
                  << " (scale: " << modelScale << ")" << std::endl;
    } else {
        std::cerr << "[NPC] Failed to load model, falling back to skeleton" << std::endl;
        characterModel.reset();
        useModel = false;
    }
}

void NPC::Update(float dt) {
    physics.Update(dt);
    worldPosition.y += physics.velocity.y * dt;
    animationTime += dt;
    AdvancePreview(dt);
    sm.Update(dt);
    
    // Always update skeleton for animation data (even when rendering model)
    skeleton.ResetPose();
    
    float blendNew = sm.GetBlend();
    float blendOld = sm.GetInverseBlend();

    const auto hasClip = [this](CharacterState state) {
        return useModel && characterModel && characterModel->HasAnimation(GetCharacterStateClip(state));
    };
    if (!hasClip(sm.current)) animations[sm.current]->Apply(skeleton, animationTime, blendNew);
    if (sm.isTransitioning && !hasClip(sm.previous))
        animations[sm.previous]->Apply(skeleton, animationTime, blendOld);

    if (sm.current == CharacterState::Jumping && IsGrounded()) {
        sm.ChangeState(CharacterState::Idle, 0.15f); 
    }
    
    UpdateAABB();
}


void NPC::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection) {
    shader.Bind();
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    
    if (useModel && characterModel) {
        glm::vec3 renderPos = worldPosition;
        renderPos.y -= GetGroundOffset();
        glm::mat4 transform = glm::translate(glm::mat4(1.0f), renderPos);
        transform = glm::rotate(transform, worldRotation, glm::vec3(0.0f, 1.0f, 0.0f));
        transform = glm::scale(transform, glm::vec3(modelScale * worldScale));

        // Offset so model's lowest point sits exactly at render position
        glm::vec3 modelMin = characterModel->GetModelMin();
        transform = glm::translate(transform, glm::vec3(0.0f, -modelMin.y, 0.0f));

        const bool preview = !previewAnimation.empty() && characterModel->HasAnimation(previewAnimation);
        vendor::AnimationPlayback playback;
        playback.clip = preview ? previewAnimation : GetCharacterStateClip(sm.current);
        playback.previousClip = !preview && sm.isTransitioning ? GetCharacterStateClip(sm.previous) : "";
        playback.timeSeconds = preview ? previewTime : animationTime;
        playback.previousTimeSeconds = animationTime;
        playback.blend = preview ? 1.0f : sm.GetBlend();
        playback.loop = preview ? previewLoop : true;
        playback.inPlace = true;
        characterModel->Render(shader, transform, skeleton, playback);
    } else {
        // Fallback to skeleton rendering
        skeleton.Render(shader, GetWorldTransform());
    }
}

glm::mat4 NPC::GetWorldTransform() const {
    glm::mat4 transform = glm::translate(glm::mat4(1.0f), worldPosition);
    transform = glm::rotate(transform, worldRotation, glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::scale(transform, glm::vec3(worldScale));
}

void NPC::UpdateAABB() {
    glm::vec3 halfSize = aabbSize * worldScale * 0.5f;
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
    previewAnimation.clear();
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
    previewAnimation.clear();
    sm.ChangeState(CharacterState::Idle, 0.25f);
}

void NPC::Wander(const glm::vec3& targetPosition, float speed, float dt) {
    Move(targetPosition, speed, dt);
}

void NPC::SetTransform(glm::vec3 position, float yaw, float scale) {
    worldPosition = position;
    worldRotation = yaw;
    worldScale = std::clamp(scale, 0.1f, 5.0f);
    physics.velocity = glm::vec3(0);
    UpdateAABB();
}
void NPC::ResolveGround(Farm& farm) {
    farm.ResolveTerrainCollision(worldPosition, physics, GetGroundOffset());
    UpdateAABB();
}
void NPC::StartPreview(const std::string& clip) {
    if (!characterModel || !characterModel->HasAnimation(clip)) return;
    Idle();
    previewAnimation = clip;
    previewTime = 0;
    previewPaused = false;
}
void NPC::AdvancePreview(float dt) {
    if (!previewAnimation.empty() && !previewPaused) previewTime += dt * previewSpeed;
}
