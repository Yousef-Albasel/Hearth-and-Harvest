#include "CropVisuals.h"
#include "environment/Farm.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cstdint>
#include <string>
#include <map>

namespace {
const char* SproutModel = "nature/quaternius/crop_sprout.glb";
const char* CornModel = "nature/quaternius/crop_corn.glb";

// One look per crop state: which model, how tall (world units), its color tint, and how far it leans.
struct CropLook {
    const char* model;
    float height;
    glm::vec3 tint;
    float lean;  // radians of random lean; withered plants droop much further
    float sway;  // wind bend (same scale as trees in village.json)
};

// Ripe look of each crop besides corn: model and height (Kenney Nature Kit, CC0).
struct CropKind { const char* name; const char* young; const char* ripe; float height; };
const CropKind Kinds[] = {
    {"wheat", "nature/kenney/crops_wheatStageA.glb", "nature/kenney/crops_wheatStageB.glb", 1.0f},
    {"pumpkin", "nature/kenney/crop_pumpkin.glb", "nature/kenney/crop_pumpkin.glb", .55f},
    {"carrot", "nature/kenney/crop_carrot.glb", "nature/kenney/crop_carrot.glb", .45f},
    {"turnip", "nature/kenney/crop_turnip.glb", "nature/kenney/crop_turnip.glb", .45f},
    {"melon", "nature/kenney/crop_melon.glb", "nature/kenney/crop_melon.glb", .5f},
    {"cabbage", "props/kenney_food/cabbage.glb", "props/kenney_food/cabbage.glb", .38f}, // Kenney Food Kit, CC0
};

bool LookFor(const Tile& tile, const std::string& crop, CropLook& look) {
    const CropKind* kind = nullptr;
    for (const auto& k : Kinds) if (crop == k.name) kind = &k;
    switch (tile.type) {
    case TileType::Seeded:
    case TileType::Watered: look = {SproutModel, .28f, {1, 1, 1}, .10f, .2f}; return true;
    case TileType::Growing:
        if (tile.crop.growthStage <= 1) { look = {SproutModel, .6f, {1, 1, 1}, .12f, .3f}; return true; }
        if (kind) { look = {kind->young, kind->height * .65f, {.8f, 1.0f, .7f}, .06f, .3f}; return true; }
        look = {CornModel, 1.1f, {.75f, 1.0f, .65f}, .08f, .45f}; return true;
    case TileType::Grown:
        if (kind) { look = {kind->ripe, kind->height, {1, 1, 1}, .04f, .3f}; return true; }
        look = {CornModel, 1.7f, {1, 1, 1}, .06f, .45f}; return true;
    case TileType::Withered:
        if (kind) { look = {kind->ripe, kind->height * .8f, {.62f, .47f, .28f}, .5f, .1f}; return true; }
        look = {CornModel, 1.2f, {.62f, .47f, .28f}, .55f, .15f}; return true;
    default: return false;
    }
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
        const float baseScale = models.ScaleToFit(look.model, 0, look.height);
        const auto key = std::make_pair(std::string(look.model), int(look.tint.r * 100) * 1000 + int(look.tint.b * 100));
        auto it = index.find(key);
        if (it == index.end()) {
            PropModels::Batch batch;
            batch.model = model;
            batch.sway = look.sway;
            batch.tint = look.tint;
            const auto lo = model->GetModelMin(), hi = model->GetModelMax();
            batch.minY = lo.y;
            batch.invHeight = 1.0f / std::max(hi.y - lo.y, 1e-4f);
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
            batches[it->second].transforms.push_back(lean * models.Transform(plant));
        }
    }
    return batches;
}
