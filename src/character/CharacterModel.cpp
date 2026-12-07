#include "CharacterModel.h"
#include "Skeleton.h"
#include <algorithm>

bool CharacterModel::LoadModel(ModelType type) {
    const auto path = GetModelPath(type);
    if (!m_model.LoadModel(path)) return false;
    m_path = path;
    m_model.SetTexture(LoadCharacterTexture(path));
    ReloadAnimations();
    return true;
}

void CharacterModel::ReloadAnimations() {
    m_model.ClearAnimations();
    if (m_path.empty()) return;
    const auto binding = GetCharacterAnimationBinding();
    for (const auto& clip : DiscoverCharacterAnimations(m_path))
        m_model.LoadAnimation(clip.first, clip.second, binding);
}

vendor::NodeRotations CharacterModel::ProceduralRotations(const Skeleton& skeleton) {
    const std::pair<const char*, const BodyPart*> parts[] = {
        {"Pelvis", &skeleton.pelvis}, {"Spine_02", &skeleton.chest},
        {"Neck_01", &skeleton.neck}, {"Head", &skeleton.head},
        {"Upperarm_L", &skeleton.leftUpperArm}, {"Lowerarm_L", &skeleton.leftForearm},
        {"Hand_L", &skeleton.leftHand}, {"Upperarm_R", &skeleton.rightUpperArm},
        {"Lowerarm_R", &skeleton.rightForearm}, {"Hand_R", &skeleton.rightHand},
        {"Thigh_L", &skeleton.leftThigh}, {"Calf_L", &skeleton.leftShin},
        {"Foot_L", &skeleton.leftFoot}, {"Thigh_R", &skeleton.rightThigh},
        {"Calf_R", &skeleton.rightShin}, {"Foot_R", &skeleton.rightFoot}
    };
    vendor::NodeRotations rotations;
    for (const auto& part : parts) {
        const auto& r = part.second->rotation;
        rotations.emplace(part.first,
            glm::angleAxis(r.x, glm::vec3(1, 0, 0)) *
            glm::angleAxis(r.y, glm::vec3(0, 1, 0)) *
            glm::angleAxis(r.z, glm::vec3(0, 0, 1)));
    }
    return rotations;
}

// Seated: thighs forward, shins down, a slight lean toward the table, hands in the lap.
// Angles are in each bone's local frame of the people_unity rig; amount blends from standing.
vendor::NodeRotations CharacterModel::SitPose(float amount) {
    vendor::NodeRotations pose;
    if (amount <= 0) return pose;
    const auto bend = [&](const char* bone, glm::vec3 axis, float degrees) {
        pose.emplace(bone, glm::angleAxis(glm::radians(degrees) * amount, axis));
    };
    const glm::vec3 x{1, 0, 0};
    // Signs checked on the rig: negative x swings a thigh or upper arm forward.
    bend("Thigh_L", x, -90);     // thighs forward, level with the seat
    bend("Thigh_R", x, -90);
    bend("Calf_L", x, 90);       // shins straight down, feet on the ground
    bend("Calf_R", x, 90);
    bend("Spine_02", x, 8);      // a slight lean
    bend("Upperarm_L", x, -20);  // hands resting in the lap
    bend("Upperarm_R", x, -20);
    bend("Lowerarm_L", x, -40);
    bend("Lowerarm_R", x, -40);
    return pose;
}

// Bone position in model space, from a skinning matrix (global * offset).
static glm::vec3 BonePosition(const vendor::Model& model, const std::vector<glm::mat4>& pose, const std::string& name) {
    const auto& bones = model.GetBones();
    for (size_t i = 0; i < bones.size() && i < pose.size(); ++i)
        if (bones[i].name == name) return glm::vec3(pose[i] * glm::inverse(bones[i].offsetMatrix)[3]);
    return glm::vec3(0);
}

bool CharacterModel::LastBoneTransform(const std::string& bone, glm::mat4& out) const {
    if (!poseCache.valid) return false;
    const auto& bones = m_model.GetBones();
    for (size_t i = 0; i < bones.size() && i < poseCache.pose.size(); ++i)
        if (bones[i].name == bone) { out = poseCache.pose[i] * glm::inverse(bones[i].offsetMatrix); return true; }
    return false;
}

CharacterModel::SeatFit CharacterModel::GetSeatFit() const {
    if (seatFit) return *seatFit;
    vendor::AnimationPlayback idle;
    idle.clip = HasAnimation("Idle") ? "Idle" : "";
    const auto standing = m_model.EvaluatePose(idle);
    const auto seated = m_model.EvaluatePose(idle, {}, SitPose(1));
    const auto feet = [&](const std::vector<glm::mat4>& pose) {
        return std::min(BonePosition(m_model, pose, "Foot_L").y, BonePosition(m_model, pose, "Foot_R").y);
    };
    SeatFit fit;
    fit.feetRise = std::max(0.0f, feet(seated) - feet(standing));
    fit.hipAboveFeet = BonePosition(m_model, seated, "Pelvis").y - feet(seated);
    seatFit = fit;
    return fit;
}

void CharacterModel::Render(Shader& shader, const glm::mat4& transform,
    const Skeleton& skeleton, const vendor::AnimationPlayback& playback, float sit) const {
    // The shadow pass and the main pass draw the same pose in one frame: evaluate it once.
    auto rotations = ProceduralRotations(skeleton);
    const auto& p = poseCache.playback;
    const bool same = poseCache.valid && p.clip == playback.clip && p.previousClip == playback.previousClip &&
        p.timeSeconds == playback.timeSeconds && p.previousTimeSeconds == playback.previousTimeSeconds &&
        p.blend == playback.blend && p.loop == playback.loop && p.previousLoop == playback.previousLoop &&
        p.inPlace == playback.inPlace && poseCache.rotations == rotations && poseCache.sit == sit;
    if (!same) {
        poseCache.pose = m_model.EvaluatePose(playback, rotations, SitPose(sit));
        poseCache.sit = sit;
        poseCache.playback = playback;
        poseCache.rotations = std::move(rotations);
        poseCache.valid = true;
    }
    m_model.RenderWithBones(shader, transform, poseCache.pose);
}
