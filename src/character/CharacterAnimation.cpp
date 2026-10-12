#include "CharacterAnimation.h"
#include "BodyPart.h"
#include "Skeleton.h"

void Animation::Apply(Skeleton& skeleton, float time, float blend) {
    Apply(skeleton.pelvis, skeleton.chest, skeleton.neck, skeleton.head,
        skeleton.leftUpperArm, skeleton.leftForearm, skeleton.leftHand,
        skeleton.rightUpperArm, skeleton.rightForearm, skeleton.rightHand,
        skeleton.leftThigh, skeleton.leftShin, skeleton.leftFoot,
        skeleton.rightThigh, skeleton.rightShin, skeleton.rightFoot, time, blend);
}

#ifndef GLM_FORCE_RADIANS
#define GLM_FORCE_RADIANS
#endif
void IdleAnimation::Apply(BodyPart& pelvis, BodyPart& chest, BodyPart& neck, BodyPart& head,
          BodyPart& leftUpperArm, BodyPart& leftForearm, BodyPart& leftHand,
          BodyPart& rightUpperArm, BodyPart& rightForearm, BodyPart& rightHand,
          BodyPart& leftThigh, BodyPart& leftShin, BodyPart& leftFoot,
          BodyPart& rightThigh, BodyPart& rightShin, BodyPart& rightFoot,
          float time, float blend) {
    leftUpperArm.rotation.x += sin(time * 1.5f) * 0.05f * blend;
    rightUpperArm.rotation.x += sin(time * 1.5f + 3.14f) * 0.05f * blend;
}


void RunAnimation::Apply(BodyPart& pelvis, BodyPart& chest, BodyPart& neck, BodyPart& head,
          BodyPart& leftUpperArm, BodyPart& leftForearm, BodyPart& leftHand,
          BodyPart& rightUpperArm, BodyPart& rightForearm, BodyPart& rightHand,
          BodyPart& leftThigh, BodyPart& leftShin, BodyPart& leftFoot,
          BodyPart& rightThigh, BodyPart& rightShin, BodyPart& rightFoot,
          float time, float blend) {
    // Faster and more exaggerated walk cycle
    float runCycle = sin(time * 8.0f); // Faster cycle
    float speedFactor = 0.8f; // More swing

    // Arm swing
    leftUpperArm.rotation.x += runCycle * speedFactor * blend;
    rightUpperArm.rotation.x += -runCycle * speedFactor * blend;
    
    // Leg movement (more rotation)
    leftThigh.rotation.x += -runCycle * 0.7f * blend;
    rightThigh.rotation.x += runCycle * 0.7f * blend;
    
    // Shin follow-through (more exaggerated)
    leftShin.rotation.x += glm::max(0.0f, -runCycle * 0.4f) * blend;
    rightShin.rotation.x += glm::max(0.0f, runCycle * 0.4f) * blend;
    
    // Pelvis bounce (higher and faster)
    pelvis.position.y += abs(sin(time * 16.0f)) * 0.1f * blend;
    
    // Slight forward lean
    chest.rotation.x += 0.1f * blend;
    neck.rotation.x += 0.05f * blend;
}

void JumpAnimation::Apply(BodyPart& pelvis, BodyPart& chest, BodyPart& neck, BodyPart& head,
          BodyPart& leftUpperArm, BodyPart& leftForearm, BodyPart& leftHand,
          BodyPart& rightUpperArm, BodyPart& rightForearm, BodyPart& rightHand,
          BodyPart& leftThigh, BodyPart& leftShin, BodyPart& leftFoot,
          BodyPart& rightThigh, BodyPart& rightShin, BodyPart& rightFoot,
          float time, float blend) {

    // --- Mid-air bounce effect ---
    float airBounce = sin(time * 6.0f) * 0.1f * blend; // subtle oscillation


    // Arms up & slightly outward (mid-jump aesthetic)
    leftUpperArm.rotation.x  += -0.45f * blend;
    rightUpperArm.rotation.x += -0.45f * blend;

    leftUpperArm.rotation.z  += -0.25f * blend;
    rightUpperArm.rotation.z +=  0.25f * blend;

    // Forearms relaxed downward
    leftForearm.rotation.x  += 0.25f * blend;
    rightForearm.rotation.x += 0.25f * blend;
    // Feet pointed down slightly (natural while airborne)
    leftFoot.rotation.x  += -0.20f * blend;
    rightFoot.rotation.x += -0.20f * blend;
}

void WalkAnimation::Apply(BodyPart& pelvis, BodyPart& chest, BodyPart& neck, BodyPart& head,
          BodyPart& leftUpperArm, BodyPart& leftForearm, BodyPart& leftHand,
          BodyPart& rightUpperArm, BodyPart& rightForearm, BodyPart& rightHand,
          BodyPart& leftThigh, BodyPart& leftShin, BodyPart& leftFoot,
          BodyPart& rightThigh, BodyPart& rightShin, BodyPart& rightFoot,
          float time, float blend) {
    float walkCycle = sin(time * 5.0f);
    leftUpperArm.rotation.x += walkCycle * 0.5f * blend;
    rightUpperArm.rotation.x += -walkCycle * 0.5f * blend;
    leftThigh.rotation.x += -walkCycle * 0.4f * blend;
    rightThigh.rotation.x += walkCycle * 0.4f * blend;
    leftShin.rotation.x += glm::max(0.0f, -walkCycle * 0.3f) * blend;
    rightShin.rotation.x += glm::max(0.0f, walkCycle * 0.3f) * blend;
    pelvis.position.y += abs(sin(time * 10.0f)) * 0.05f * blend;
}

void ToolUseAnimation::Apply(BodyPart& pelvis, BodyPart& chest, BodyPart& neck, BodyPart& head,
          BodyPart& leftUpperArm, BodyPart& leftForearm, BodyPart& leftHand,
          BodyPart& rightUpperArm, BodyPart& rightForearm, BodyPart& rightHand,
          BodyPart& leftThigh, BodyPart& leftShin, BodyPart& leftFoot,
          BodyPart& rightThigh, BodyPart& rightShin, BodyPart& rightFoot,
          float time, float blend) {
    float toolCycle = sin(time * 8.0f);
    rightUpperArm.rotation.x += -1.2f * blend;
    rightUpperArm.rotation.z += toolCycle * 0.3f * blend;
    rightForearm.rotation.x += -0.3f * blend;
}
