#include "Vendor/Model/AnimationRig.h"
#include "character/CharacterAssets.h"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {
void Require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}
glm::mat4 Matrix(const aiMatrix4x4& m) {
    return {m.a1,m.b1,m.c1,m.d1,m.a2,m.b2,m.c2,m.d2,
            m.a3,m.b3,m.c3,m.d3,m.a4,m.b4,m.c4,m.d4};
}
float Difference(const glm::mat4& a, const glm::mat4& b) {
    float result = 0.0f;
    for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) {
        Require(std::isfinite(a[c][r]) && std::isfinite(b[c][r]), "Non-finite transform");
        result = std::max(result, std::abs(a[c][r] - b[c][r]));
    }
    return result;
}
}

int main(int argc, char** argv) {
    try {
        Require(argc == 2, "Expected people_unity assets directory");
        const std::filesystem::path directory(argv[1]);
        std::vector<std::filesystem::path> clips;
        for (const auto& folder : {directory, directory / "animations"}) {
            if (!std::filesystem::exists(folder)) continue;
            for (const auto& entry : std::filesystem::directory_iterator(folder)) {
                if (entry.path().extension() != ".fbx") continue;
                Assimp::Importer importer;
                const auto* scene = importer.ReadFile(entry.path().string(), 0);
                if (scene && scene->HasAnimations()) clips.push_back(entry.path());
            }
        }
        int models = 0;
        for (const auto& entry : std::filesystem::directory_iterator(directory)) {
            if (entry.path().extension() != ".fbx" || entry.path().filename() == "Walking.fbx") continue;
            Assimp::Importer importer;
            const auto* scene = importer.ReadFile(entry.path().string(), 0);
            Require(scene && scene->mRootNode, "FBX import failed: " + entry.path().string());
            if (!scene->HasMeshes() && scene->HasAnimations()) continue;
            Require(scene->HasMeshes(), "Model has no meshes");
            vendor::AnimationRig rig;
            rig.Initialize(*scene);
            Require(rig.LoadClip((directory / "Walking.fbx").string(), GetCharacterAnimationBinding()), "Walk binding failed");
            Require(std::abs(rig.Duration() - 31.0 / 30.0) < 0.0001, "Incorrect clip timing");
            const auto bind = rig.Evaluate(0.0, 0.0f);
            const auto first = rig.Evaluate(0.0, 1.0f);
            const auto quarter = rig.Evaluate(0.25, 1.0f);
            const auto looped = rig.Evaluate(0.25 + rig.Duration() * 5.0, 1.0f);
            const auto negative = rig.Evaluate(0.25 - rig.Duration(), 1.0f);
            const auto stopped = rig.Evaluate(0.75, 0.0f);
            Require(rig.FindNode("Armature") >= 0 && rig.FindNode("Root") >= 0, "Missing unweighted parents");
            float movement = 0.0f, bindError = 0.0f;
            for (size_t n = 0; n < bind.size(); ++n) {
                Require(Difference(quarter[n], looped[n]) < 0.0001f, "Walk does not loop");
                Require(Difference(quarter[n], negative[n]) < 0.0001f, "Negative time does not wrap");
                Require(Difference(bind[n], stopped[n]) < 0.0001f, "Stop does not restore bind pose");
                movement = std::max(movement, Difference(first[n], quarter[n]));
            }
            Require(movement > 0.1f, "Walk did not animate");
            for (unsigned m = 0; m < scene->mNumMeshes; ++m) {
                const auto* mesh = scene->mMeshes[m];
                Require(mesh->mNumBones <= 100, "Shader bone limit exceeded");
                for (unsigned b = 0; b < mesh->mNumBones; ++b) {
                    const auto* bone = mesh->mBones[b];
                    const int node = rig.FindNode(bone->mName.C_Str());
                    Require(node >= 0, "Missing skinning node");
                    bindError = std::max(bindError, Difference(bind[node] * Matrix(bone->mOffsetMatrix), glm::mat4(1.0f)));
                }
            }
            Require(bindError < 0.005f, "Bind skinning is not identity: " + std::to_string(bindError));
            // Sample the entire clip and both sides of a transition. Local bone
            // lengths must remain those of the target, and root motion stays in place.
            for (int frame = 0; frame <= 60; ++frame) {
                const auto pose = rig.Evaluate(frame / 60.0 * rig.Duration(), 1.0f);
                const auto blended = rig.Evaluate(frame / 60.0 * rig.Duration(), 0.5f);
                for (size_t n = 0; n < pose.size(); ++n) {
                    Difference(pose[n], blended[n]);
                    const auto& node = rig.Nodes()[n];
                    if (node.parent < 0) continue;
                    const glm::mat4 local = glm::inverse(pose[node.parent]) * pose[n];
                    if (node.name == "Armature" || node.name == "Root" || node.name == "Pelvis") {
                        Require(std::abs(local[3].x - node.position.x) < 0.0001f &&
                                std::abs(local[3].z - node.position.z) < 0.0001f, "Horizontal root drift");
                    } else {
                        Require(glm::length(glm::vec3(local[3]) - node.position) < 0.0001f, "Target limb length changed");
                    }
                }
            }
            // A reload must drop old channel bindings and return to its own bind pose.
            rig.Initialize(*scene);
            Require(!rig.HasClip(), "Reload retained stale clip");
            const auto reset = rig.Evaluate(0.25, 1.0f);
            for (size_t n = 0; n < bind.size(); ++n)
                Require(Difference(reset[n], bind[n]) < 0.0001f, "Reload retained stale pose");
            Require(!rig.LoadClip((directory / "missing-animation.fbx").string()), "Missing clip reported success");
            Require(rig.LoadClip((directory / "Walking.fbx").string(), GetCharacterAnimationBinding()), "Cached clip reload failed");
            vendor::AnimationRig anotherClip = rig;
            Require(anotherClip.LoadClip((directory / "Walking.fbx").string(), GetCharacterAnimationBinding()), "Generic clip import failed");
            Require(anotherClip.HasClip(), "Generic clip missing");
            const auto endpoint = anotherClip.Evaluate(anotherClip.Duration(), 1.0f, {}, false);
            const auto held = anotherClip.Evaluate(anotherClip.Duration() + 10.0, 1.0f, {}, false);
            const auto beforeStart = anotherClip.Evaluate(-1.0, 1.0f, {}, false);
            const auto blendedLocal = anotherClip.EvaluateLocal(0.25, 0.5f);
            const auto blendedGlobal = anotherClip.ToModelSpace(blendedLocal);
            const auto directBlend = anotherClip.Evaluate(0.25, 0.5f);
            for (size_t n = 0; n < bind.size(); ++n) {
                Require(Difference(endpoint[n], held[n]) < 0.0001f, "One-shot did not hold last frame");
                Require(Difference(first[n], beforeStart[n]) < 0.0001f, "One-shot did not clamp negative time");
                Require(Difference(blendedGlobal[n], directBlend[n]) < 0.0001f, "Local-pose composition failed");
            }
            Require(!anotherClip.LoadClip(entry.path().string()), "Static mesh accepted as animation");
            Require(rig.HasClip(), "Loading another clip changed existing clip");
            for (const auto& path : clips) {
                vendor::AnimationRig clip = rig;
                Require(clip.LoadClip(path.string(), GetCharacterAnimationBinding()), "Additional clip failed: " + path.string());
                float animated = 0.0f;
                const auto start = clip.Evaluate(0.0, 1.0f);
                for (int frame = 1; frame <= 10; ++frame) {
                    const auto pose = clip.Evaluate(clip.Duration() * frame / 11.0, 1.0f);
                    for (size_t n = 0; n < pose.size(); ++n)
                        animated = std::max(animated, Difference(start[n], pose[n]));
                }
                Require(animated > 0.0001f, "Additional clip has no movement: " + path.string());
            }
            std::cout << "PASS " << entry.path().filename().string() << " bind error=" << bindError << '\n';
            ++models;
        }
        Require(models == 14, "Expected all 14 character assets");
        std::cout << "All 14 models passed; " << clips.size() << " animation clips checked per model.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
