#pragma once
#include "Needs.h"
#include <glm/glm.hpp>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

// What villagers can do at an activity spot, which clip plays, what it fills and what they hold.
// Loaded from assets/world/activities.json (see docs/living-villagers.md). No GL here.
struct ActivityKind {
    std::string id, label;           // "fish", "Fish at the pond"
    std::vector<std::string> clips;  // first clip the model has wins; none: the job's fallback clips
    bool seated = false;             // sit down here (stools, benches)
    float hours = .5f;               // game hours spent at the spot
    float fills[NeedCount] = {};     // added to the needs when done
    float money = 0;                 // coins earned (selling fish...)
    std::string chore;               // household chore this does ("firewood"), or ""
    float choreEvery = 0;            // game hours until the chore is due again
    std::string prop;                // hand prop id (see HandProp), or ""
    float openFrom = 6, openUntil = 20; // hours of day the activity makes sense
};

// A model held in the hand while doing something (axe, bucket, rod, mug, basket).
// The grip is built from the hand, index and thumb bones, so it works for any clip:
//   "hang"    hangs upright from the fist (bucket, bag)
//   "upright" stands upright in the palm (mug)
//   "shaft"   runs through the fist; the head end points "down", "up", "forward" or "forward-up"
//   "carry"   held in both arms in front of the chest, between the palms (a crate); `length`
//             is its width. Standing still, it is set down on the ground in front of the villager.
struct HandProp {
    std::string model;               // asset path under assets/
    std::string side = "R";          // "R" or "L" hand
    std::string grip = "hang";
    float length = .6f;              // world units along its longest side
    float gripAt = .25f;             // shaft: where the fist holds it, 0 = handle end, 1 = head end
    std::string head = "down";       // shaft: where the head points
    int headEnd = 1;                 // shaft: +1 if the head is at the + end of the model's longest axis
    float roll = 0;                  // shaft: degrees around the shaft
    bool hasShaft = false;           // shaft: handle end and head end in model coordinates
    glm::vec3 butt{0}, tip{0};       //        (default: the ends of the model's longest side, head at headEnd)
};

struct ActivityLibrary {
    std::map<std::string, ActivityKind> kinds;
    // Clips by job (JobName key, e.g. "Water", "VisitTavern") and by movement ("walk_carry", "run").
    std::map<std::string, std::vector<std::string>> jobClips;
    std::map<std::string, HandProp> props;
    std::map<std::string, std::string> jobProps; // job key -> hand prop id while doing it ("Water" -> "bucket")
    const ActivityKind* Find(const std::string& id) const {
        const auto it = kinds.find(id);
        return it == kinds.end() ? nullptr : &it->second;
    }
    const std::vector<std::string>& Clips(const std::string& key) const {
        static const std::vector<std::string> none;
        const auto it = jobClips.find(key);
        return it == jobClips.end() ? none : it->second;
    }
};

// Built-in defaults (used when the file is missing) and a message in `error` when it is invalid.
ActivityLibrary LoadActivities(const std::filesystem::path& file, std::string& error);
