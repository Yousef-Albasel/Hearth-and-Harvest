#pragma once
#include "environment/FarmState.h"
#include "environment/MapLabel.h"
#include "environment/Prop.h"
#include "environment/ActivitySpot.h"
#include "NPC/Persona.h"
#include <optional>
#include <string>
#include <vector>

namespace world {
constexpr int CurrentVersion = 2;
struct NPCData {
    std::optional<NPCTraits> traits; // Absent in saves authored before NPC personas.
    std::string id = "npc_01", model = "peasant_1";
    glm::vec3 position{0, 1.25f, 0};
    float yaw = 0, scale = 1, moveSpeed = 3;
    glm::vec3 target{0, 1.25f, 0}; // Unused since job queues; kept so older saves still load.
    int storedCrops = 0;           // crops this NPC keeps in the barn
};
struct PlayerData {
    std::string id = "player_01";
    glm::vec3 position{0, 0, 6};
    glm::vec2 lookDegrees{-90, 0}; // yaw, pitch
    int money = 10, seeds = 8, crops = 0; // the player's purse
};
struct EnvironmentData {
    float time = 0;
    double clockHours = 6.0;     // GameClock::totalHours
    float minutesPerDay = 20.0f; // GameClock::minutesPerDay
    glm::vec3 sunDirection{.5f, .8f, -.5f};
    glm::vec3 sunColor{1.1f, .95f, .8f}, ambientColor{.35f, .4f, .55f};
};
struct WorldSnapshot {
    int version = CurrentVersion;
    std::string id = "default-world";
    FarmState farm;
    std::vector<MapLabel> labels;
    std::vector<Prop> props; // Absent in saves authored before props.
    std::vector<ActivitySpot> spots; // Spots placed in the editor (absent in older saves); spots from props are rebuilt.
    std::vector<NPCData> npcs{NPCData{}};
    PlayerData player;
    EnvironmentData environment;
};
struct Result {
    bool success = false;
    std::string error;
    explicit operator bool() const { return success; }
};
struct ReadResult {
    std::optional<WorldSnapshot> snapshot;
    std::string error;
    explicit operator bool() const { return snapshot.has_value(); }
};
}
