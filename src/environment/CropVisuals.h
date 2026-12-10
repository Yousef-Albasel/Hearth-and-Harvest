#pragma once
#include "environment/PropModels.h"

class Farm;

// Crops drawn as low-poly models (CC0, Quaternius Nature Crops Pack) instead of flat quads: four
// plants per planted tile, each with its own rotation, size and slight lean from a per-tile seed so
// rows don't look cloned. Only the look depends on the tile; growth rules stay in Farm.
// Each crop type has its own four growth models (seeded, growing 1, growing 2, ripe); a withered
// crop is the ripe model tinted brown and drooping. The mapping is in CropVisuals.cpp.
// Rebuild only when Farm::CropRevision() changes.
std::vector<PropModels::Batch> BuildCropBatches(const Farm& farm, PropModels& models);
