#pragma once

#include "AnimationRig.h"
#include <GL/glew.h>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

class Shader;
class Texture;

namespace vendor {
struct ModelVertex {
    glm::vec3 position{0.0f}, normal{0.0f};
    glm::vec2 texCoord{0.0f};
    int boneIDs[4] = {-1, -1, -1, -1};
    float boneWeights[4] = {};
};

struct BoneInfo {
    std::string name;
    glm::mat4 offsetMatrix{1.0f};
    int nodeIndex = -1;
};

struct AnimationPlayback {
    std::string clip, previousClip;
    double timeSeconds = 0.0, previousTimeSeconds = 0.0;
    float blend = 1.0f;
    bool loop = true, previousLoop = true, inPlace = true;
};

using NodeRotations = std::map<std::string, glm::quat>;

// Owns GPU meshes and named clips. The caller supplies asset paths, textures,
// rig policy, playback, and a shader; no character/state knowledge lives here.
// Create/destroy with a current OpenGL context. GPU resources are non-copyable.
class Model {
public:
    Model();
    ~Model();
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    // Called before each file is read, so a long load can keep the window answering (the game pumps
    // window events here while it loads the village; Debug Assimp takes about a minute).
    static inline std::function<void()> onLoadStep;

    // Static assets bake node transforms and load their authored material textures.
    bool LoadModel(const std::string& filepath, bool staticAsset = false);
    void SetTexture(std::shared_ptr<Texture> texture);
    void BindTexture(unsigned int slot = 0) const;
    void Render(Shader& shader, const glm::mat4& worldTransform) const;
    // Draws one static (unskinned) copy per transform; sets each mesh's material once.
    // Much cheaper than calling Render per copy when a model is placed many times (trees, fences).
    void RenderMany(Shader& shader, const std::vector<glm::mat4>& worldTransforms) const;
    void RenderWithBones(Shader& shader, const glm::mat4& worldTransform,
        const std::vector<glm::mat4>& boneTransforms) const;
    void Cleanup();

    bool LoadAnimation(const std::string& name, const std::string& filepath,
        const AnimationBinding& binding = {});
    void ClearAnimations() { m_clips.clear(); }
    bool HasAnimation(const std::string& name) const;
    std::vector<std::string> GetAnimationNames() const;
    double GetAnimationDuration(const std::string& name) const {
        const auto clip = m_clips.find(name);
        return clip == m_clips.end() ? 0.0 : clip->second.Duration();
    }
    // rotations apply before the clips (clips may replace them); overlay applies after the clips,
    // on top of the animated pose (e.g. a seated pose over Idle).
    std::vector<glm::mat4> EvaluatePose(const AnimationPlayback& playback,
        const NodeRotations& rotations = {}, const NodeRotations& overlay = {}) const;
    std::vector<glm::mat4> GetBindPoseTransforms() const;

    bool HasBones() const { return !m_bones.empty(); }
    int GetBoneCount() const { return static_cast<int>(m_bones.size()); }
    const std::vector<BoneInfo>& GetBones() const { return m_bones; }
    glm::vec3 GetModelMin() const { return m_boundsMin; }
    glm::vec3 GetModelMax() const { return m_boundsMax; }
    float GetModelHeight() const { return m_boundsMax.y - m_boundsMin.y; }

private:
    struct Mesh {
        GLuint VAO = 0, VBO = 0, EBO = 0;
        unsigned indexCount = 0;
        glm::vec3 diffuseColor{0.8f};
        bool hasTexCoords = false;
        bool woody = false; // bark, wood or trunk material: stays still when the model sways in the wind
        std::shared_ptr<Texture> texture;
    };
    std::vector<Mesh> m_meshes;
    std::vector<BoneInfo> m_bones;
    std::map<std::string, int> m_boneNameToIndex;
    AnimationRig m_rig;
    std::map<std::string, AnimationRig> m_clips;
    std::shared_ptr<Texture> m_texture;
    glm::vec3 m_boundsMin, m_boundsMax;

    std::vector<glm::mat4> SkinningMatrices(const std::vector<glm::mat4>& globals) const;
};
} // namespace vendor
