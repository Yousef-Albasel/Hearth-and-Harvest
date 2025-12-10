#pragma once
#include <glm/glm.hpp>
#include "BodyPart.h"

class Skeleton {
public:
    BodyPart pelvis, chest, neck, head;
    BodyPart leftUpperArm, leftForearm, leftHand;
    BodyPart rightUpperArm, rightForearm, rightHand;
    BodyPart leftThigh, leftShin, leftFoot;
    BodyPart rightThigh, rightShin, rightFoot;

    void Init();
    void SetupHierarchy();
    void ResetPose();
    void Render(Shader& shader, const glm::mat4& worldTransform);
    void Cleanup();

private:
    void CreateBoxMesh(BodyPart& part, float width, float height, float depth, glm::vec3 color);
    void RenderBodyPart(BodyPart& part, glm::mat4 parentTransform, Shader& shader);
    void CleanupMesh(Mesh& mesh);
};