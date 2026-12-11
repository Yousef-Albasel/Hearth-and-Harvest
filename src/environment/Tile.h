#pragma once
#include <glm/glm.hpp>

enum class TileType{
    Grass,
    Plot,       // Bare tilled soil
    Seeded,     // Seeds planted, needs water
    Watered,    // Watered, growing
    Growing,    // Actively growing (mid-stage)
    Grown,      // Ready to harvest
    Withered,   // Died from lack of water
    Blocked     // Never traversable by agents
};

struct CropState {
    // All times are in game hours (see GameClock).
    float growthTimer = 0.0f;       // Game hours since last stage change
    float waterLevel = 0.0f;        // 0.0 = dry, 1.0 = fully watered
    float waterDecayRate = 0.125f;  // Water drained per game hour (a watering lasts ~8 hours)
    float growthTime = 6.0f;        // Game hours to advance one growth stage
    float witherTime = 12.0f;       // Game hours without water before withering
    float timeSinceWatered = 0.0f;  // Game hours since last watering
    int growthStage = 0;            // 0=seed, 1=sprout, 2=mid, 3=full
    int kind = -1;                  // CropType planted here (environment/Goods.h); -1: the field's crop
};

struct Tile
{
    TileType type = TileType::Grass;

    glm::vec3 color = glm::vec3(0.30f, 0.65f, 0.20f);
    bool visible = true;
    float grassDensity = 0.8f;
    float traversalCost = 1.0f; // Cost multiplier for entering this tile (0.1..1000); paths are cheaper.
    bool occupied = false;      // Runtime only (not saved): covered by a building, fence or tree trunk.

    bool IsWalkable() const { return type != TileType::Blocked && !occupied; }
    bool IsFarm() const { return type >= TileType::Plot && type <= TileType::Withered; }
    
    CropState crop;

    Tile() = default;

    explicit Tile(TileType type)
        : type(type)
    {
        ApplyDefaults();
    }

    void ApplyDefaults()
    {
        switch (type)
        {
        case TileType::Blocked:
            color = glm::vec3(0.22f, 0.24f, 0.27f);
            grassDensity = 0.0f;
            crop = CropState();
            break;
        case TileType::Grass:
            color = glm::vec3(0.30f, 0.65f, 0.20f);
            grassDensity = 0.2f;
            break;

        case TileType::Plot:
            color = glm::vec3(0.35f, 0.22f, 0.10f);
            grassDensity = 0.0f;
            crop = CropState();
            break;
            
        case TileType::Seeded:
            color = glm::vec3(0.38f, 0.25f, 0.12f);
            grassDensity = 0.0f;
            break;
            
        case TileType::Watered:
            color = glm::vec3(0.25f, 0.18f, 0.08f);
            grassDensity = 0.0f;
            break;
            
        case TileType::Growing:
            color = glm::vec3(0.28f, 0.20f, 0.09f);
            grassDensity = 0.0f;
            break;
            
        case TileType::Grown:
            // Still soil: the ripe plants show the harvest. (A green value of 0.4 or more makes the
            // terrain shader draw the tile as grass, the yellow-green patch under ripe fields.)
            color = glm::vec3(0.30f, 0.21f, 0.09f);
            grassDensity = 0.0f;
            break;
            
        case TileType::Withered:
            color = glm::vec3(0.40f, 0.30f, 0.18f);
            grassDensity = 0.0f;
            break;
        }
    }

    void SetType(TileType newType)
    {
        type = newType;
        ApplyDefaults();
    }
};


