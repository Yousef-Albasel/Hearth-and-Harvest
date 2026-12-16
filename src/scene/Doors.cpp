#include "Doors.h"
#include "environment/PropModels.h"
#include "scene/Village.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace {
// Same rotation as glm::rotate about +y (and as Collider::yaw).
glm::vec2 Turn(glm::vec2 v, float yaw) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {v.x * c + v.y * s, -v.x * s + v.y * c};
}
}

glm::vec2 Doors::Door::LeafCenter() const {
    return glm::vec2(hinge.x, hinge.z) + Turn(glm::vec2(center.x, center.z) * scale, Yaw());
}

void Doors::Sync(const std::vector<world::Prop>& props, const std::vector<PropCatalogEntry>& catalog,
                 PropModels& models, unsigned propsRevision) {
    if (synced && propsRevision == syncedRevision) return;
    synced = true; syncedRevision = propsRevision;
    std::vector<Door> previous;
    previous.swap(doors);
    walls.clear(); rotors.clear(); interiors.clear(); beds.clear();
    ++layoutRevision;
    interiorsChanged = true;
    for (size_t i = 0; i < props.size(); ++i) {
        const auto& prop = props[i];
        const auto entry = std::find_if(catalog.begin(), catalog.end(), [&](const auto& e) { return e.model == prop.model; });
        if (entry == catalog.end()) continue;
        const bool walkIn = !entry->walkIn.door.empty(), turns = !entry->rotor.model.empty();
        if (!walkIn && !turns) continue;
        const auto* shell = models.Get(prop.model);
        if (!shell) continue;
        // PropModels::Transform puts the model's bounds centre (x, z) and its lowest point on prop.position.
        const glm::vec3 lo = shell->GetModelMin(), hi = shell->GetModelMax();
        const glm::vec3 pivot{(lo.x + hi.x) * .5f, lo.y, (lo.z + hi.z) * .5f};
        const auto toWorld = [&](glm::vec3 p) {
            const glm::vec3 d = (p - pivot) * prop.scale;
            const glm::vec2 xz = Turn({d.x, d.z}, prop.yaw);
            return prop.position + glm::vec3(xz.x, d.y, xz.y);
        };
        if (turns) {
            Rotor rotor;
            rotor.model = entry->rotor.model; rotor.pivot = toWorld(entry->rotor.pivot);
            rotor.yaw = prop.yaw; rotor.scale = prop.scale; rotor.axis = entry->rotor.axis; rotor.rpm = entry->rotor.rpm;
            rotors.push_back(rotor);
        }
        if (!walkIn) continue;
        glm::vec2 wallsLo(1e9f), wallsHi(-1e9f);
        for (const auto& w : entry->walkIn.walls) { // x0, z0, x1, z1 in the model's ground plane
            const glm::vec3 mid = toWorld({(w.x + w.z) * .5f, lo.y, (w.y + w.w) * .5f});
            walls.push_back({{mid.x, mid.z}, glm::abs(glm::vec2(w.z - w.x, w.w - w.y)) * .5f * prop.scale, prop.yaw, 0});
            wallsLo = glm::min(wallsLo, glm::vec2(std::min(w.x, w.z), std::min(w.y, w.w)));
            wallsHi = glm::max(wallsHi, glm::vec2(std::max(w.x, w.z), std::max(w.y, w.w)));
        }
        if (wallsLo.x < wallsHi.x) { // the house's outline (outer faces of the walls)
            const glm::vec3 mid = toWorld({(wallsLo.x + wallsHi.x) * .5f, lo.y, (wallsLo.y + wallsHi.y) * .5f});
            interiors.push_back({{mid.x, mid.z}, (wallsHi - wallsLo) * .5f * prop.scale, prop.yaw});
        }
        for (const auto& b : entry->walkIn.beds) {
            const glm::vec2 head = Turn(b.head, prop.yaw);
            beds.push_back({toWorld(b.at), glm::length(head) > 1e-4f ? glm::normalize(head) : glm::vec2(0, -1), prop.model});
        }
        const auto* leaf = models.Get(entry->walkIn.door);
        if (!leaf) continue;
        Door door;
        door.houseId = prop.id.empty() ? "#" + std::to_string(i) : prop.id;
        door.model = entry->walkIn.door;
        door.hinge = toWorld(entry->walkIn.hinge);
        door.closedYaw = prop.yaw;
        door.swing = entry->walkIn.openDeg * 3.14159265f / 180.0f;
        door.scale = prop.scale;
        const glm::vec3 dl = leaf->GetModelMin(), dh = leaf->GetModelMax();
        door.center = {(dl.x + dh.x) * .5f, dl.y, (dl.z + dh.z) * .5f};
        door.half = glm::vec2(dh.x - dl.x, dh.z - dl.z) * .5f * prop.scale;
        for (const auto& old : previous)
            if (old.houseId == door.houseId) { door.open = old.open; door.target = old.target; break; }
        doors.push_back(door);
    }
    ++revision;
}

const Doors::Bed* Doors::BedNear(glm::vec3 feet, float range) const {
    const Bed* best = nullptr;
    float bestDistance = range;
    for (const auto& bed : beds) {
        const float d = glm::length(glm::vec2(bed.spot.x - feet.x, bed.spot.z - feet.z));
        if (d < bestDistance) { bestDistance = d; best = &bed; }
    }
    return best;
}

bool Doors::Update(float dt) {
    bool moved = false;
    const float step = std::max(0.0f, dt) / swingSeconds;
    for (auto& door : doors) {
        if (door.open == door.target) continue;
        door.open = door.target > door.open ? std::min(door.target, door.open + step) : std::max(door.target, door.open - step);
        moved = true;
    }
    if (moved) ++revision;
    return moved;
}

void Doors::AddColliders(ColliderWorld& colliders) const {
    for (const auto& wall : walls) colliders.Add(wall);
    for (const auto& door : doors) colliders.Add({door.LeafCenter(), door.half, door.Yaw(), 0});
}

Doors::Door* Doors::InReach(glm::vec3 feet, float yawDeg) {
    const float yaw = yawDeg * 3.14159265f / 180.0f;
    const glm::vec2 forward(std::cos(yaw), std::sin(yaw)), p(feet.x, feet.z);
    Door* best = nullptr;
    float bestScore = 1e9f;
    for (auto& door : doors) {
        // Measure to the doorway (the closed leaf's middle), so an open door is as easy to find.
        const glm::vec2 doorway = glm::vec2(door.hinge.x, door.hinge.z) + Turn(glm::vec2(door.center.x, door.center.z) * door.scale, door.closedYaw);
        const glm::vec2 d = doorway - p;
        const float distance = glm::length(d);
        if (distance > reach) continue;
        const float facing = distance > .01f ? glm::dot(d / distance, forward) : 1.0f;
        if (facing < .2f && distance > 1.0f) continue; // behind the player
        const float score = distance - facing;
        if (score < bestScore) { bestScore = score; best = &door; }
    }
    return best;
}

std::string Doors::Hint(glm::vec3 feet, float yawDeg) {
    const Door* door = InReach(feet, yawDeg);
    if (!door) return "";
    return door->target > .5f ? "[E] Close door" : "[E] Open door";
}

bool Doors::Toggle(glm::vec3 feet, float yawDeg) {
    Door* door = InReach(feet, yawDeg);
    if (!door) return false;
    door->target = door->target > .5f ? 0.0f : 1.0f;
    return true;
}

std::vector<world::Prop> Doors::DrawProps(PropModels& models) const {
    std::vector<world::Prop> result;
    result.reserve(doors.size());
    for (const auto& door : doors) {
        if (!models.Get(door.model)) continue;
        // PropModels::Transform centres the model's bounds on position: put that centre where the leaf is.
        const glm::vec2 at = door.LeafCenter();
        result.push_back({door.houseId + "_door", door.model, {at.x, door.hinge.y + door.center.y * door.scale, at.y}, door.Yaw(), door.scale, {}});
    }
    return result;
}

std::vector<PropModels::Batch> Doors::RotorBatches(PropModels& models, float seconds) const {
    std::vector<PropModels::Batch> batches;
    for (const auto& rotor : rotors) {
        const auto* model = models.Get(rotor.model);
        if (!model) continue;
        auto it = std::find_if(batches.begin(), batches.end(), [&](const auto& b) { return b.model == model; });
        if (it == batches.end()) { batches.emplace_back(); it = batches.end() - 1; it->model = model; }
        // The sails model's origin is its hub: no recentering, unlike PropModels::Transform.
        const float angle = std::fmod(seconds * rotor.rpm / 60.0f, 1.0f) * 6.2831853f;
        const glm::vec3 axis = glm::length(rotor.axis) > 1e-4f ? glm::normalize(rotor.axis) : glm::vec3(0, 0, 1);
        it->transforms.push_back(glm::translate(glm::mat4(1), rotor.pivot) * glm::rotate(glm::mat4(1), rotor.yaw, glm::vec3(0, 1, 0)) *
                                 glm::scale(glm::mat4(1), glm::vec3(rotor.scale)) * glm::rotate(glm::mat4(1), angle, axis));
    }
    return batches;
}
