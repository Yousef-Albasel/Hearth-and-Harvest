#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <vector>

struct aiScene;

namespace vendor {
struct AnimationClip;

// Optional retargeting policy supplied by the caller, never by the importer.
struct AnimationBinding {
    std::vector<std::string> requiredNodes;
    std::vector<std::string> translationNodes; // empty: allow translation on any node
    std::vector<std::string> scaleReferenceNodes; // sum of local lengths for motion scaling
    unsigned minimumMatchedChannels = 1;
};

// CPU-only hierarchy, immutable cached keyframes, and local-pose sampling.
class AnimationRig {
public:
    struct Node {
        std::string name;
        int parent = -1;
        glm::mat4 local{1.0f};
        glm::vec3 position{0.0f}, scale{1.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    };

    void Initialize(const aiScene& scene);
    bool LoadClip(const std::string& path, const AnimationBinding& binding = {});
    bool HasClip() const { return m_clip != nullptr; }
    double Duration() const;
    int FindNode(const std::string& name) const;
    const std::vector<Node>& Nodes() const { return m_nodes; }

    std::vector<glm::mat4> Evaluate(double seconds, float blend,
        const std::vector<glm::mat4>& localPose = {}, bool loop = true, bool inPlace = true) const;
    std::vector<glm::mat4> EvaluateLocal(double seconds, float blend,
        const std::vector<glm::mat4>& localPose = {}, bool loop = true, bool inPlace = true) const;
    std::vector<glm::mat4> ToModelSpace(const std::vector<glm::mat4>& localPose) const;

private:
    std::vector<Node> m_nodes;
    std::vector<int> m_channels;
    std::vector<bool> m_translateNode;
    std::shared_ptr<const AnimationClip> m_clip;
    glm::mat4 m_inverseRoot{1.0f};
    float m_translationScale = 1.0f;
};
} // namespace vendor
