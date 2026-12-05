#include "CharacterModel.h"
#include "Skeleton.h"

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

// Seated: thighs forward, knees bent back, a slight lean toward the table, hands toward the lap.
// Angles are in each bone's local frame of the people_unity rig; amount blends from standing.
vendor::NodeRotations CharacterModel::SitPose(float amount) {
    vendor::NodeRotations pose;
    if (amount <= 0) return pose;
    const auto bend = [&](const char* bone, glm::vec3 axis, float degrees) {
        pose.emplace(bone, glm::angleAxis(glm::radians(degrees) * amount, axis));
    };
    const glm::vec3 x{1, 0, 0};
    bend("Thigh_L", x, -90);   // thighs forward, level with the seat
    bend("Thigh_R", x, -90);
    bend("Calf_L", x, 90);     // shins straight down
    bend("Calf_R", x, 90);
    bend("Spine_02", x, 8);    // a slight lean
    bend("Upperarm_L", x, 30); // hands toward the lap
    bend("Upperarm_R", x, 30);
    return pose;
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
