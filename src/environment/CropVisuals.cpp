#include "CropVisuals.h"
#include "environment/Farm.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cstdint>
#include <string>
#include <map>

namespace {
// Every crop has four growth models from Quaternius' Nature Crops Pack (CC0):
// assets/nature/quaternius_crops/<Name>_1..4.obj. Turnips use the beet and cabbages the
// lettuce, the closest plants in the pack.
//   seeded / watered       <Name>_1
//   growing, stage <= 1    <Name>_2
//   growing, stage 2       <Name>_3
//   grown (ripe)           <Name>_4
//   withered               <Name>_4, brown, drooping
struct CropKind { const char* name; const char* pack; float height; };
const CropKind Kinds[] = {
    {"wheat", "Wheat", 1.0f},
    {"corn", "Corn", 1.7f},
    {"carrot", "Carrot", .6f},
    {"pumpkin", "Pumpkin", .55f},
    {"turnip", "Beet", .5f},
    {"melon", "Watermelon", .5f},
    {"cabbage", "Lettuce", .4f},
};
constexpr float MaxRipeWidth = .95f; // world units; four plants share a 2 x 2 tile

// One look per crop state: which model, its color tint, and how far it leans.
struct CropLook {
    std::string model;
    std::string ripe;  // the kind's ripe model: one scale for all stages, so plants grow into it
    float height;      // ripe height (world units)
    glm::vec3 tint;
    float lean;  // radians of random lean; withered plants droop much further
    float sway;  // wind bend (same scale as trees in village.json)
};

std::string StageModel(const CropKind& kind, int stage) {
    return std::string("nature/quaternius_crops/") + kind.pack + "_" + std::to_string(stage) + ".obj";
}

bool LookFor(const Tile& tile, const std::string& crop, CropLook& look) {
    const CropKind* kind = &Kinds[1]; // corn when the type is unknown
    for (const auto& k : Kinds) if (crop == k.name) kind = &k;
    const float sway = kind->height > .9f ? .45f : .3f;
    int stage;
    glm::vec3 tint{1, 1, 1};
    float lean = .06f;
    switch (tile.type) {
    case TileType::Seeded:
    case TileType::Watered: stage = 1; lean = .10f; break;
    case TileType::Growing: stage = tile.crop.growthStage <= 1 ? 2 : 3; lean = .08f; break;
    case TileType::Grown: stage = 4; lean = .04f; break;
    case TileType::Withered: stage = 4; tint = {.62f, .47f, .28f}; lean = .5f; break;
    default: return false;
    }
    look = {StageModel(*kind, stage), StageModel(*kind, 4), kind->height, tint, lean,
            tile.type == TileType::Withered ? .1f : sway};
    return true;
}

// The pack's models stand on y = 0 with roots below it (a carrot's root reaches -0.6), so plants
// are placed with y = 0 on the soil and the roots stay buried; only the part above ground counts
// for height. One scale for every stage of a crop: the ripe model's top fits the kind's height,
// and it is no wider than MaxRipeWidth.
float CropScale(PropModels& models, const CropLook& look) {
    const auto* ripe = models.Get(look.ripe);
    if (!ripe) return models.ScaleToFit(look.model, 0, look.height * .5f);
    const auto size = ripe->GetModelMax() - ripe->GetModelMin();
    float scale = look.height / std::max(ripe->GetModelMax().y, 1e-3f);
    const float width = std::max(size.x, size.z);
    if (width > 1e-6f) scale = std::min(scale, MaxRipeWidth / width);
    return scale;
}

// Deterministic hash in [0, 1) per tile and plant.
float Hash01(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 73856093u ^ b * 19349663u ^ c * 83492791u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
    return float(h & 0xffffff) / float(0x1000000);
}
}

std::vector<PropModels::Batch> BuildCropBatches(const Farm& farm, PropModels& models) {
    const auto& terrain = farm.GetTerrain();
    const int n = terrain.GetNumTiles();
    const float size = terrain.GetTileSize(), half = terrain.GetHalfSize();
    // One batch per (model, tint): a batch shares its color tint and sway.
    std::map<std::pair<std::string, int>, size_t> index;
    std::vector<PropModels::Batch> batches;
    for (int z = 0; z < n; ++z) for (int x = 0; x < n; ++x) {
        const Tile* tile = terrain.GetTile(x, z);
        CropLook look;
        if (!tile || !LookFor(*tile, CropName(farm.CropTypeAt(x, z)), look)) continue;
        const auto* model = models.Get(look.model);
        if (!model) continue;
        const float baseScale = CropScale(models, look);
        const auto key = std::make_pair(look.model, int(look.tint.r * 100) * 1000 + int(look.tint.b * 100));
        auto it = index.find(key);
        if (it == index.end()) {
            PropModels::Batch batch;
            batch.model = model;
            batch.sway = look.sway;
            batch.tint = look.tint;
            // Sway from the soil line up; buried roots hold still.
            batch.minY = 0;
            batch.invHeight = 1.0f / std::max(model->GetModelMax().y, 1e-4f);
            it = index.emplace(key, batches.size()).first;
            batches.push_back(std::move(batch));
        }
        // Four plants on a jittered 2 x 2 grid inside the tile.
        for (int i = 0; i < 4; ++i) {
            const float r0 = Hash01(x, z, i * 4 + 1), r1 = Hash01(x, z, i * 4 + 2);
            const float r2 = Hash01(x, z, i * 4 + 3), r3 = Hash01(x, z, i * 4 + 4);
            const float px = -half + (x + .25f + .5f * (i % 2) + (r0 - .5f) * .2f) * size;
            const float pz = -half + (z + .25f + .5f * (i / 2) + (r1 - .5f) * .2f) * size;
            world::Prop plant{{}, look.model, {px, farm.GetHeightAt(px, pz), pz}, r2 * 6.2832f, baseScale * (.8f + .4f * r3)};
            // Lean about the plant's base, toward a random side.
            const float side = r0 * 6.2832f;
            const glm::vec3 axis{std::cos(side), 0, std::sin(side)};
            const glm::mat4 lean = glm::translate(glm::mat4(1), plant.position) *
                glm::rotate(glm::mat4(1), look.lean * (.4f + .6f * r1), axis) * glm::translate(glm::mat4(1), -plant.position);
            // Like PropModels::Transform, centered in x and z, but with the model's y = 0 (the pack's
            // ground) on the soil instead of its lowest point.
            const auto lo = model->GetModelMin(), hi = model->GetModelMax();
            const glm::mat4 placed = glm::translate(glm::mat4(1), plant.position) *
                glm::rotate(glm::mat4(1), plant.yaw, glm::vec3(0, 1, 0)) * glm::scale(glm::mat4(1), glm::vec3(plant.scale)) *
                glm::translate(glm::mat4(1), glm::vec3(-(lo.x + hi.x) * .5f, 0, -(lo.z + hi.z) * .5f));
            batches[it->second].transforms.push_back(lean * placed);
        }
    }
    return batches;
}
