#pragma once
#include <glm/glm.hpp>
#include <cmath>

// Game-specific procedural animations used when an NPC clip is unavailable.
struct BodyPart;
class Skeleton;

class Animation {
public:
    virtual ~Animation() = default;
    void Apply(Skeleton& skeleton, float time, float blend);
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
