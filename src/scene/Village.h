#pragma once
#include "environment/FarmState.h"
#include "environment/MapLabel.h"
#include "environment/Prop.h"
#include "NPC/Persona.h"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

class PropModels;

// A prop model the editor can place: asset path plus the size it should have in the world.
struct PropCatalogEntry {
    std::string name, model;
    float width = 0, height = 0; // world units; width (x extent) wins when both are set
    std::string blocks;          // "footprint" (buildings, fences), "trunk" (trees), "circle" (barrels, rocks:
                                 // collide but block no tile) or "" (walk-through decor)
    float sway = 0;              // wind bend, 0 rigid .. 1 a tree in the wind
    // Night light ("light" in village.json): lanterns light their surroundings after dusk.
    struct Light {
        glm::vec3 color{1, .7f, .4f};
        float radius = 0;            // world units; 0 = gives no light
        float intensity = 1;
        glm::vec3 offset{0};         // from the model's base, in world units (the flame's height)
        float glow = 1;              // how brightly the model's own light-colored parts shine
    } light;
    // Activity spots beside every copy of this model ("spots" in village.json): a kind from
    // activities.json, where to stand (world units in the model's frame: x right, z front) and which
    // way to face (degrees from the model's front; default: toward the model).
    struct SpotRule { std::string kind; glm::vec2 at{0}; float yawDeg = 0; bool faceModel = true; };
    std::vector<SpotRule> spots;
    // Walk-in buildings ("walkIn" in village.json names the sidecar written with the model): the model is a
    // hollow shell whose walls collide one by one, with a hinged door the player opens (scene/Doors.h).
    struct WalkIn {
        std::string door;              // the door's model ("" = not walk-in: the footprint blocks as usual)
        glm::vec3 hinge{0};            // hinge at the door's foot, in the shell model's space
        float openDeg = 100;           // swing when fully open (about +y; positive opens inward)
        std::vector<glm::vec4> walls;  // x0, z0, x1, z1 boxes in the shell model's ground plane
        // Beds: mattress top centre (shell model space) and the direction the pillow end points (x, z).
        struct Bed { glm::vec3 at{0}; glm::vec2 head{0, -1}; };
        std::vector<Bed> beds;
    } walkIn;
    // A part that turns ("rotor" in village.json names the sidecar), like a windmill's sails: its model's
    // origin is the hub, placed at pivot (the building model's space) and spun about axis.
    struct Rotor {
        std::string model;             // "" = nothing turns
        glm::vec3 pivot{0}, axis{0, 0, 1};
        float rpm = 0;
    } rotor;
};

struct Farmstead {
    FarmPlot plot;           // tiles the NPC farms
    glm::vec3 home{0};       // the gate between house and plot (y = 0)
    glm::vec3 door{0};       // in front of the house, where the NPC rests and goes in to sleep
    glm::vec3 house{0};      // house center
    std::string labelName;
    std::string crop;        // what grows on the plot ("wheat", "pumpkin"...; "" = corn)
};

// The starter village, laid out by rule from assets/world/village.json (see docs/village-layout.md).
struct VillageLayout {
    FarmState farm;                      // grid with path tiles painted; plots are tilled by the caller
    std::vector<world::Prop> props;      // y = 0; the caller drops them onto the ground
    std::vector<world::MapLabel> labels; // ids empty; the caller assigns them
    std::vector<Farmstead> farmsteads;   // one per NPC, in NPC order
    // Places for the daily routine (y = 0; zero vectors when village.json has none).
    glm::vec3 storeSpot{0}, store{0};    // in front of the storage building (a landmark with "storage": true)
    glm::vec3 plaza{0};                  // what chatting villagers face
    std::vector<glm::vec3> chatSpots;    // one per villager, cycled
    // Market: where traders stand (in front of the stalls) and what they face.
    std::vector<glm::vec3> marketSpots, marketLooks;     // where customers stand at each stall
    std::vector<glm::vec3> merchantSpots, merchantLooks; // the merchant's post at each stall
    // Tavern (the "tavern" block): the inn, the spot outside its door, and the outdoor seats.
    struct Seat { glm::vec3 spot{0}, table{0}; };
    glm::vec3 tavern{0}, tavernDoor{0};
    glm::vec3 merchantDoor{0}, merchantHouse{0}; // the merchant's own house, when village.json has one
    bool hasMerchantHome = false;
    std::vector<glm::vec3> tavernTables;
    std::vector<Seat> tavernSeats;
    std::vector<PlotBounds> playerPlots; // the player's own fields ("plots" in village.json), pre-tilled
    glm::vec3 playerStart{0};
    float playerYaw = -90;
};

// Catalog only (for the editor). Empty when the file is missing or invalid.
std::vector<PropCatalogEntry> LoadPropCatalog(const std::filesystem::path& file);

// Throws std::exception with a message when the file is missing or invalid.
// names: one entry per NPC (used for labels like "Mara's farm").
VillageLayout BuildVillage(const std::filesystem::path& file, const std::vector<std::string>& names, PropModels& models);
