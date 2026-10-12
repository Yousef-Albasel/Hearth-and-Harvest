#include "AnimationRig.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <glm/gtc/matrix_transform.hpp>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>

namespace vendor {
namespace {
glm::mat4 ToGlm(const aiMatrix4x4& m) {
    return {m.a1,m.b1,m.c1,m.d1, m.a2,m.b2,m.c2,m.d2,
            m.a3,m.b3,m.c3,m.d3, m.a4,m.b4,m.c4,m.d4};
}
glm::vec3 ToGlm(const aiVector3D& v) { return {v.x, v.y, v.z}; }
glm::quat ToGlm(const aiQuaternion& q) { return glm::normalize(glm::quat(q.w,q.x,q.y,q.z)); }
std::string Key(std::string name) {
    const auto colon = name.find_last_of(':');
    if (colon != std::string::npos) name.erase(0, colon + 1);
    std::transform(name.begin(), name.end(), name.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name;
}
template<typename T> struct Keyframe { double time; T value; };
template<typename T, typename Interpolate>
T Sample(const std::vector<Keyframe<T>>& keys, double time, const T& fallback, Interpolate interpolate) {
    if (keys.empty()) return fallback;
    if (time <= keys.front().time) return keys.front().value;
    if (time >= keys.back().time) return keys.back().value;
    auto next = std::upper_bound(keys.begin(), keys.end(), time,
        [](double t, const Keyframe<T>& k) { return t < k.time; });
    const auto& previous = *(next - 1);
    const double span = next->time - previous.time;
    return interpolate(previous.value, next->value,
        span > 0.0 ? static_cast<float>((time - previous.time) / span) : 0.0f);
}
glm::mat4 Compose(const glm::vec3& p, const glm::quat& q, const glm::vec3& s) {
    return glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(q) * glm::scale(glm::mat4(1.0f), s);
}
}

struct AnimationClip {
    struct Channel {
        std::string name;
        glm::vec3 bindPosition{0.0f};
        glm::quat bindRotation{1.0f,0.0f,0.0f,0.0f};
        std::vector<Keyframe<glm::vec3>> positions;
        std::vector<Keyframe<glm::quat>> rotations;
    };
    double duration = 0.0, ticksPerSecond = 30.0;
    std::map<std::string, glm::vec3> bindPositions;
    std::vector<Channel> channels;
};

void AnimationRig::Initialize(const aiScene& scene) {
    m_nodes.clear();
    m_channels.clear();
    m_translateNode.clear();
    m_clip.reset();
    m_translationScale = 1.0f;
    m_inverseRoot = glm::inverse(ToGlm(scene.mRootNode->mTransformation));
    std::function<void(const aiNode*, int)> visit = [&](const aiNode* source, int parent) {
        Node node;
        node.name = source->mName.C_Str();
        node.parent = parent;
        node.local = ToGlm(source->mTransformation);
        aiVector3D scale, position;
        aiQuaternion rotation;
        source->mTransformation.Decompose(scale, rotation, position);
        node.position = ToGlm(position);
        node.rotation = ToGlm(rotation);
        node.scale = ToGlm(scale);
        const int index = static_cast<int>(m_nodes.size());
        m_nodes.push_back(node);
        for (unsigned i = 0; i < source->mNumChildren; ++i) visit(source->mChildren[i], index);
    };
    visit(scene.mRootNode, -1);

    // Some exports store a posed node tree alongside a different skin bind
    // pose. The inverse-bind matrices are authoritative for weighted bones.
    std::map<int, glm::mat4> skinBind;
    const auto root = glm::inverse(m_inverseRoot);
    for (unsigned m = 0; m < scene.mNumMeshes; ++m) {
        for (unsigned b = 0; b < scene.mMeshes[m]->mNumBones; ++b) {
            const auto* bone = scene.mMeshes[m]->mBones[b];
            const int node = FindNode(bone->mName.C_Str());
            if (node >= 0) skinBind.emplace(node, root * glm::inverse(ToGlm(bone->mOffsetMatrix)));
        }
    }
    std::vector<glm::mat4> globals(m_nodes.size(), glm::mat4(1.0f));
    for (size_t i = 0; i < m_nodes.size(); ++i) {
        auto& node = m_nodes[i];
        const auto parent = node.parent >= 0 ? globals[node.parent] : glm::mat4(1.0f);
        const auto bind = skinBind.find(static_cast<int>(i));
        globals[i] = bind == skinBind.end() ? parent * node.local : bind->second;
        node.local = glm::inverse(parent) * globals[i];
        glm::vec3 skew;
        glm::vec4 perspective;
        glm::decompose(node.local, node.scale, node.rotation, node.position, skew, perspective);
        node.rotation = glm::normalize(node.rotation);
    }
}

int AnimationRig::FindNode(const std::string& name) const {
    const auto key = Key(name);
    for (size_t i = 0; i < m_nodes.size(); ++i)
        if (Key(m_nodes[i].name) == key) return static_cast<int>(i);
    return -1;
}

bool AnimationRig::LoadClip(const std::string& path, const AnimationBinding& binding) {
    m_clip.reset();
    m_channels.assign(m_nodes.size(), -1);
    m_translateNode.assign(m_nodes.size(), binding.translationNodes.empty());
    m_translationScale = 1.0f;
    // Keep a single immutable copy across model switches and NPC instances.
    struct CachedClip {
        std::filesystem::file_time_type modified;
        std::shared_ptr<const AnimationClip> clip;
    };
    static std::map<std::string, CachedClip> cache;
    const auto cacheKey = std::filesystem::absolute(path).lexically_normal().string();
    std::error_code error;
    const auto modified = std::filesystem::last_write_time(path, error);
    auto found = cache.find(cacheKey);
    std::shared_ptr<const AnimationClip> clip;
    if (!error && found != cache.end() && found->second.modified == modified) {
        clip = found->second.clip;
    } else {
        Assimp::Importer importer;
        const aiScene* scene = importer.ReadFile(path, 0);
        if (!scene || !scene->mRootNode || !scene->HasAnimations()) {
            std::cerr << "[Animation] Cannot load clip: " << path << " " << importer.GetErrorString() << '\n';
            return false;
        }
        const aiAnimation& animation = *scene->mAnimations[0];
        if (animation.mDuration <= 0.0) return false;
        auto loaded = std::make_shared<AnimationClip>();
        loaded->duration = animation.mDuration;
        loaded->ticksPerSecond = animation.mTicksPerSecond > 0.0 ? animation.mTicksPerSecond : 30.0;
        AnimationRig sourceRig;
        sourceRig.Initialize(*scene);
        for (const auto& node : sourceRig.Nodes())
            loaded->bindPositions.emplace(Key(node.name), node.position);
        for (unsigned i = 0; i < animation.mNumChannels; ++i) {
            const aiNodeAnim& source = *animation.mChannels[i];
            const int node = sourceRig.FindNode(source.mNodeName.C_Str());
            if (node < 0) continue;
            AnimationClip::Channel channel;
            channel.name = Key(source.mNodeName.C_Str());
            channel.bindPosition = sourceRig.Nodes()[node].position;
            channel.bindRotation = sourceRig.Nodes()[node].rotation;
            for (unsigned k = 0; k < source.mNumPositionKeys; ++k)
                channel.positions.push_back({source.mPositionKeys[k].mTime, ToGlm(source.mPositionKeys[k].mValue)});
            for (unsigned k = 0; k < source.mNumRotationKeys; ++k)
                channel.rotations.push_back({source.mRotationKeys[k].mTime, ToGlm(source.mRotationKeys[k].mValue)});
            loaded->channels.push_back(std::move(channel));
        }
        clip = loaded;
        cache[cacheKey] = {modified, clip};
    }
    for (const auto& required : binding.requiredNodes) {
        if (FindNode(required) < 0 || clip->bindPositions.count(Key(required)) == 0) {
            std::cerr << "[Animation] Incompatible rig: missing " << required << '\n';
            return false;
        }
    }
    for (const auto& name : binding.translationNodes) {
        const int node = FindNode(name);
        if (node >= 0) m_translateNode[node] = true;
    }
    int matches = 0;
    for (size_t i = 0; i < m_nodes.size(); ++i) {
        for (size_t c = 0; c < clip->channels.size(); ++c) {
            if (Key(m_nodes[i].name) == clip->channels[c].name) {
                m_channels[i] = static_cast<int>(c);
                ++matches;
                break;
            }
        }
    }
    if (matches < static_cast<int>(std::max(1u, binding.minimumMatchedChannels))) return false;
    float sourceLength = 0.0f, targetLength = 0.0f;
    for (const auto& name : binding.scaleReferenceNodes) {
        const auto source = clip->bindPositions.find(Key(name));
        const int target = FindNode(name);
        if (source == clip->bindPositions.end() || target < 0) return false;
        sourceLength += glm::length(source->second);
        targetLength += glm::length(m_nodes[target].position);
    }
    if (sourceLength > 0.0001f) m_translationScale = targetLength / sourceLength;
    m_clip = clip;
    std::cout << "[Animation] Clip ready (" << matches << " channels, " << Duration() << " seconds)\n";
    return true;
}

double AnimationRig::Duration() const {
    return m_clip ? m_clip->duration / m_clip->ticksPerSecond : 0.0;
}

std::vector<glm::mat4> AnimationRig::EvaluateLocal(double seconds, float clipBlend,
    const std::vector<glm::mat4>& localPose, bool loop, bool inPlace) const {
    std::vector<glm::mat4> locals(m_nodes.size(), glm::mat4(1.0f));
    const float blend = m_clip ? glm::clamp(clipBlend, 0.0f, 1.0f) : 0.0f;
    double tick = 0.0;
    if (m_clip && std::isfinite(seconds)) {
        tick = seconds * m_clip->ticksPerSecond;
        if (loop) {
            tick = std::fmod(tick, m_clip->duration);
            if (tick < 0.0) tick += m_clip->duration;
        } else {
            tick = std::clamp(tick, 0.0, m_clip->duration);
        }
    }
    for (size_t i = 0; i < m_nodes.size(); ++i) {
        const auto& node = m_nodes[i];
        glm::mat4 local = localPose.size() == m_nodes.size() ? localPose[i] : node.local;
        if (blend > 0.0f && m_channels[i] >= 0) {
            const auto& channel = m_clip->channels[m_channels[i]];
            const auto rotation = Sample(channel.rotations, tick, channel.bindRotation,
                [](const glm::quat& a, const glm::quat& b, float t) { return glm::normalize(glm::slerp(a,b,t)); });
            // Apply the source's rotation delta to each model's own rest pose.
            const auto targetRotation = glm::normalize(node.rotation * glm::inverse(channel.bindRotation) * rotation);
            glm::vec3 targetPosition = node.position;
            // Translation policy and motion scale are supplied by the caller.
            if (m_translateNode[i]) {
                const auto p = Sample(channel.positions, tick, channel.bindPosition,
                    [](const glm::vec3& a, const glm::vec3& b, float t) { return glm::mix(a,b,t); });
                // Keep vertical bounce; discard horizontal root travel so the
                // clip cannot move the rendered mesh away from its collider.
                targetPosition.y += (p.y - channel.bindPosition.y) * m_translationScale;
                if (!inPlace) {
                    targetPosition.x += (p.x - channel.bindPosition.x) * m_translationScale;
                    targetPosition.z += (p.z - channel.bindPosition.z) * m_translationScale;
                }
            }
            glm::vec3 baseScale, basePosition, skew;
            glm::vec4 perspective;
            glm::quat baseRotation;
            glm::decompose(local, baseScale, baseRotation, basePosition, skew, perspective);
            local = Compose(glm::mix(basePosition, targetPosition, blend),
                glm::normalize(glm::slerp(baseRotation, targetRotation, blend)),
                glm::mix(baseScale, node.scale, blend));
        }
        locals[i] = local;
    }
    return locals;
}

std::vector<glm::mat4> AnimationRig::ToModelSpace(const std::vector<glm::mat4>& localPose) const {
    std::vector<glm::mat4> globals(m_nodes.size(), glm::mat4(1.0f));
    for (size_t i = 0; i < m_nodes.size(); ++i) {
        const auto& node = m_nodes[i];
        const auto& local = localPose.size() == m_nodes.size() ? localPose[i] : node.local;
        globals[i] = node.parent >= 0 ? globals[node.parent] * local : local;
    }
    for (auto& global : globals) global = m_inverseRoot * global;
    return globals;
}

std::vector<glm::mat4> AnimationRig::Evaluate(double seconds, float blend,
    const std::vector<glm::mat4>& localPose, bool loop, bool inPlace) const {
    return ToModelSpace(EvaluateLocal(seconds, blend, localPose, loop, inPlace));
}

} // namespace vendor
