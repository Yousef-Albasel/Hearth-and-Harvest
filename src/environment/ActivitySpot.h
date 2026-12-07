#pragma once
#include <glm/glm.hpp>
#include <cmath>
#include <string>

namespace world {
// A place where villagers do something: a chopping block, a bench seat, a fishing spot.
// kind names an entry of assets/world/activities.json. Data only.
// Spots come from two places: the editor (saved with the world) and catalog rules in
// village.json that put spots next to every copy of a model (fromProp, rebuilt on load, not saved).
struct ActivitySpot {
    std::string id, kind;
    glm::vec3 position{0};   // where the villager stands (or sits)
    float yaw = 0;           // radians; the villager faces along +z rotated by yaw
    bool fromProp = false;
    // Runtime only.
    std::string owner;       // npc id using or walking to it ("" free)
    glm::vec3 Facing() const { return position + glm::vec3(std::sin(yaw), 0, std::cos(yaw)); }
};
}
