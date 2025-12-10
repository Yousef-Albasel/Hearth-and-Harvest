#pragma once
#include <glm/glm.hpp>
#include <cmath>

// Forward declaration instead of including Character.h
struct BodyPart;

class Animation {
public:
    virtual ~Animation() = default;
    virtual void Apply(BodyPart& pelvis, BodyPart& chest, BodyPart& neck, BodyPart& head,
                      BodyPart& leftUpperArm, BodyPart& leftForearm, BodyPart& leftHand,
                      BodyPart& rightUpperArm, BodyPart& rightForearm, BodyPart& rightHand,
                      BodyPart& leftThigh, BodyPart& leftShin, BodyPart& leftFoot,
                      BodyPart& rightThigh, BodyPart& rightShin, BodyPart& rightFoot,
                      float time, float blend) = 0;
};

class IdleAnimation : public Animation {
public:
    void Apply(BodyPart& pelvis, BodyPart& chest, BodyPart& neck, BodyPart& head,
              BodyPart& leftUpperArm, BodyPart& leftForearm, BodyPart& leftHand,
              BodyPart& rightUpperArm, BodyPart& rightForearm, BodyPart& rightHand,
              BodyPart& leftThigh, BodyPart& leftShin, BodyPart& leftFoot,
              BodyPart& rightThigh, BodyPart& rightShin, BodyPart& rightFoot,
              float time, float blend) override;
};

class WalkAnimation : public Animation {
public:
    void Apply(BodyPart& pelvis, BodyPart& chest, BodyPart& neck, BodyPart& head,
              BodyPart& leftUpperArm, BodyPart& leftForearm, BodyPart& leftHand,
              BodyPart& rightUpperArm, BodyPart& rightForearm, BodyPart& rightHand,
              BodyPart& leftThigh, BodyPart& leftShin, BodyPart& leftFoot,
              BodyPart& rightThigh, BodyPart& rightShin, BodyPart& rightFoot,
              float time, float blend) override;
};

class ToolUseAnimation : public Animation {
public:
    void Apply(BodyPart& pelvis, BodyPart& chest, BodyPart& neck, BodyPart& head,
              BodyPart& leftUpperArm, BodyPart& leftForearm, BodyPart& leftHand,
              BodyPart& rightUpperArm, BodyPart& rightForearm, BodyPart& rightHand,
              BodyPart& leftThigh, BodyPart& leftShin, BodyPart& leftFoot,
              BodyPart& rightThigh, BodyPart& rightShin, BodyPart& rightFoot,
              float time, float blend) override;
};

class RunAnimation : public Animation {
public:
    void Apply(BodyPart& pelvis, BodyPart& chest, BodyPart& neck, BodyPart& head,
              BodyPart& leftUpperArm, BodyPart& leftForearm, BodyPart& leftHand,
              BodyPart& rightUpperArm, BodyPart& rightForearm, BodyPart& rightHand,
              BodyPart& leftThigh, BodyPart& leftShin, BodyPart& leftFoot,
              BodyPart& rightThigh, BodyPart& rightShin, BodyPart& rightFoot,
              float time, float blend) override;
};

class JumpAnimation : public Animation {
public:
    void Apply(BodyPart& pelvis, BodyPart& chest, BodyPart& neck, BodyPart& head,
              BodyPart& leftUpperArm, BodyPart& leftForearm, BodyPart& leftHand,
              BodyPart& rightUpperArm, BodyPart& rightForearm, BodyPart& rightHand,
              BodyPart& leftThigh, BodyPart& leftShin, BodyPart& leftFoot,
              BodyPart& rightThigh, BodyPart& rightShin, BodyPart& rightFoot,
              float time, float blend) override;
};