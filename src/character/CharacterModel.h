#pragma once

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
    void Render(Shader& shader, const glm::mat4& transform, const Skeleton& skeleton,
        const vendor::AnimationPlayback& playback) const;

private:
    vendor::Model m_model;
    struct PoseCache {
        bool valid = false;
        vendor::AnimationPlayback playback;
        vendor::NodeRotations rotations;
        std::vector<glm::mat4> pose;
    };
    mutable PoseCache poseCache; // last evaluated pose, reused while playback is unchanged
    std::string m_path;
    static vendor::NodeRotations ProceduralRotations(const Skeleton& skeleton);
};
