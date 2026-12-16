#pragma once
#include "Tile.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

// Data only: safe to copy without a renderer, terrain mesh or GL context.
struct FoliageSettings {
    unsigned generatorVersion = 1;
    uint32_t grassSeed = 42, flowerSeed = 817;
    float grassDensity = 1200;
    float flowerPatchArea = 100;
    int maxFlowerPatches = 80;
};
// Gentle hills away from the village: flat inside flatRadius (world units from the map center),
// rising to hillHeight toward the edges. hillHeight 0 keeps the whole map flat (older saves).
// A pond: the ground dips into a shallow basin under a flat water surface.
// The same numbers drive the terrain height and the water shader (shore fade, depth tint).
struct Pond {
    glm::vec2 center{0};   // world x, z
    float radius = 4;      // world units; the water reaches a little past this
    static constexpr float depth = 1.4f, bank = 2.5f, waterLevel = -.55f;
    // Ground offset (<= 0) the basin adds at a world point.
    float Basin(float x, float z) const {
        const float d = glm::length(glm::vec2(x, z) - center);
        float t = (radius + bank - d) / (bank * 1.5f); // 0 at the top of the bank, 1 a bit inside the radius
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        return -depth * t * t * (3 - 2 * t);
    }
};
struct TerrainRelief {
    float flatRadius = 0, hillHeight = 0;
    uint32_t seed = 1;
    std::vector<Pond> ponds;
    // Extra flat ground outside the village disc (the player's homestead): x, z (world) and radius.
    // Hills fade back in over a few tiles past the radius.
    std::vector<glm::vec3> flats;
};
struct PlotBounds { int x = 14, z = 14, width = 4, height = 4; };
struct FarmState {
    int gridSize = 32;
    float tileSize = 2;
    FoliageSettings foliage;
    TerrainRelief relief;
    // Row-major: tiles[z * gridSize + x].
    std::vector<Tile> tiles;
};
