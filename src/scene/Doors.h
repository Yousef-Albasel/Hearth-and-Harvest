#pragma once
#include "environment/Colliders.h"
#include "environment/Prop.h"
#include "environment/PropModels.h"
#include <glm/glm.hpp>
#include <string>
#include <vector>

class PropModels;
struct PropCatalogEntry;

// Moving parts of buildings, derived from the props each time they change:
// - Walk-in buildings (models with "walkIn" in village.json): the house is a hollow shell whose walls
//   collide one by one, so the player can walk in through the doorway, and its hinged door swings open
//   and shut with E. Grass doesn't grow on their floors.
// - Turning parts (models with "rotor", like the windmill's sails), which spin about an axis.
// None of these are props of their own: they follow their building, so placing, moving or deleting it
// in the editor carries them along, and nothing about them is saved.
class Doors {
public:
    struct Door {
        std::string houseId;          // the house prop's id (or its index when it has none)
        std::string model;            // the door's asset path
        glm::vec3 hinge{0};           // world position of the hinge at the door's foot
        float closedYaw = 0, swing = 0, scale = 1; // swing: radians added when fully open
        glm::vec3 center{0};          // the leaf's bounds centre from the hinge, in the door model (x, minY, z)
        glm::vec2 half{0};            // the leaf's half width and half thickness, world units
        float open = 0, target = 0;   // 0 closed .. 1 open
        float Yaw() const { return closedYaw + swing * open; }
        glm::vec2 LeafCenter() const; // where the leaf's middle is now (x, z)
    };

    // Rebuilds the walls and doors when the props changed (doors that stay keep their swing).
    void Sync(const std::vector<world::Prop>& props, const std::vector<PropCatalogEntry>& catalog,
              PropModels& models, unsigned propsRevision);
    // Swings doors toward open or shut. True when one moved (colliders need rebuilding).
    bool Update(float dt);
    // Wall boxes of every walk-in house plus each door leaf where it stands now.
    void AddColliders(ColliderWorld& colliders) const;
    // The door the player at `feet` looking along yawDeg can reach (nullptr when none).
    Door* InReach(glm::vec3 feet, float yawDeg);
    std::string Hint(glm::vec3 feet, float yawDeg);   // "[E] Open door" / "[E] Close door" / ""
    bool Toggle(glm::vec3 feet, float yawDeg);        // E: true when a door was in reach
    // One prop per door at its current swing, for drawing.
    std::vector<world::Prop> DrawProps(PropModels& models) const;
    const std::vector<Door>& All() const { return doors; }
    // Turning parts (windmill sails): one batch per model, posed for `seconds` of real time.
    std::vector<PropModels::Batch> RotorBatches(PropModels& models, float seconds) const;
    // Floors of walk-in houses where no grass grows: centre (x, z), half extents and yaw, world units.
    struct Area { glm::vec2 center{0}, half{0}; float yaw = 0; };
    const std::vector<Area>& Interiors() const { return interiors; }
    // True once after the set of interiors changed (the grass needs telling).
    bool TakeInteriorsChanged() { const bool changed = interiorsChanged; interiorsChanged = false; return changed; }
    // Beds inside walk-in houses (from the sidecar's "beds"): mattress top centre and the pillow direction.
    struct Bed { glm::vec3 spot{0}; glm::vec2 head{0, -1}; std::string model; }; // model: the house's asset path
    const std::vector<Bed>& Beds() const { return beds; }
    // The bed nearest `feet` within `range` (flat distance to its middle), or nullptr.
    const Bed* BedNear(glm::vec3 feet, float range) const;
    unsigned revision = 0;            // bumped whenever a door moves or the set changes
    unsigned layoutRevision = 0;      // bumped only when the houses themselves change (Sync rebuilt them)
    static constexpr float reach = 2.4f, swingSeconds = .35f;

private:
    std::vector<Collider> walls;
    std::vector<Door> doors;
    struct Rotor { std::string model; glm::vec3 pivot{0}; float yaw = 0, scale = 1; glm::vec3 axis{0, 0, 1}; float rpm = 0; };
    std::vector<Rotor> rotors;
    std::vector<Area> interiors;
    std::vector<Bed> beds;
    bool interiorsChanged = false;
    unsigned syncedRevision = 0;
    bool synced = false;
};
