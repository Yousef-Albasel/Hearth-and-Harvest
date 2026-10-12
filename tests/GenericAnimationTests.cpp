#include "Vendor/Model/AnimationRig.h"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <cmath>
#include <iostream>
#include <stdexcept>

static void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main(int argc, char** argv) {
    try {
        Require(argc == 2, "Expected generic rig fixture");
        Assimp::Importer importer;
        const auto* scene = importer.ReadFile(argv[1], 0);
        Require(scene && scene->mRootNode, "Generic scene import failed");
        vendor::AnimationRig rig;
        rig.Initialize(*scene);
        // No people rig, no game binding, and only one animated joint.
        Require(rig.LoadClip(argv[1]), "Single-channel machine rig was rejected");
        const int lever = rig.FindNode("Lever");
        Require(lever >= 0, "Missing lever node");
        Require(std::abs(rig.Duration() - 2.0) < 0.0001, "Wrong clip duration");
        Require(std::abs(rig.Evaluate(1.0, 1.0f)[lever][3].y - 1.0f) < 0.0001f, "Generic translation was not sampled");
        Require(std::abs(rig.Evaluate(1.0, 0.5f)[lever][3].y - 0.5f) < 0.0001f, "Generic blending failed");
        const auto held = rig.Evaluate(5.0, 1.0f, {}, false);
        Require(std::abs(held[lever][3].y - 2.0f) < 0.0001f, "One-shot endpoint was not held");
        vendor::AnimationBinding incompatible;
        incompatible.requiredNodes = {"MissingJoint"};
        Require(!rig.LoadClip(argv[1], incompatible), "Cached clip bypassed caller's rig requirements");
        vendor::AnimationBinding restricted;
        restricted.translationNodes = {"Machine"};
        Require(rig.LoadClip(argv[1], restricted), "Explicit binding rejected");
        Require(std::abs(rig.Evaluate(1.0, 1.0f)[lever][3].y) < 0.0001f, "Translation policy ignored");
        std::cout << "PASS: reusable runtime animates a non-human single-joint rig without game code.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
