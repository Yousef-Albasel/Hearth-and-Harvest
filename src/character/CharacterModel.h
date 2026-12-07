#pragma once
#include <optional>

#include "CharacterAssets.h"
#include "Vendor/Model/Model.h"

class Skeleton;

// Game-facing adapter: people assets and procedural body parts enter here.
// NPCs and the UI do not need to understand FBX, GPU buffers, or rig binding.
class CharacterModel {
public:
    bool LoadModel(ModelType type);
    void ReloadAnimations();
    bool HasAnimation(const std::string& name) const { return m_model.HasAnimation(name); }
    std::vector<std::string> GetAnimationNames() const { return m_model.GetAnimationNames(); }
    double GetAnimationDuration(const std::string& name) const { return m_model.GetAnimationDuration(name); }
    bool HasBones() const { return m_model.HasBones(); }
    int GetBoneCount() const { return m_model.GetBoneCount(); }
    float GetModelHeight() const { return m_model.GetModelHeight(); }
    glm::vec3 GetModelMin() const { return m_model.GetModelMin(); }
    // Seated pose measured once, in model units: how far the feet rise as the legs swing forward
    // (lower the body by this to keep the feet on the ground) and the pelvis height above the feet.
    struct SeatFit { float feetRise = 0, hipAboveFeet = 0; };
    SeatFit GetSeatFit() const;
    // A bone's transform in model space in the pose drawn last (false before the first draw).
    bool LastBoneTransform(const std::string& bone, glm::mat4& out) const;
    // sit: 0 standing .. 1 seated; bends hips and knees over the animated pose.
    void Render(Shader& shader, const glm::mat4& transform, const Skeleton& skeleton,
        const vendor::AnimationPlayback& playback, float sit = 0) const;

private:
    vendor::Model m_model;
    struct PoseCache {
        bool valid = false;
        vendor::AnimationPlayback playback;
        vendor::NodeRotations rotations;
        float sit = 0;
        std::vector<glm::mat4> pose;
    };
    mutable std::optional<SeatFit> seatFit;
    mutable PoseCache poseCache; // last evaluated pose, reused while playback is unchanged
    std::string m_path;
    static vendor::NodeRotations ProceduralRotations(const Skeleton& skeleton);
    static vendor::NodeRotations SitPose(float amount);
};
