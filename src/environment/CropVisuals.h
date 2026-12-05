#pragma once
#include "environment/PropModels.h"

class Farm;

// Crops drawn as low-poly models (CC0, Quaternius) instead of flat quads: four plants per
// planted tile, each with its own rotation, size and slight lean from a per-tile seed so rows
// don't look cloned. Only the look depends on the tile; growth rules stay in Farm.
//   seeded / watered (stage 0)  seedling      leafy plant, ankle high
//   growing stage 1             young plant   leafy plant, knee high
//   growing stage 2             young corn    corn, waist high, greener
//   grown (ready)               ripe corn     corn, head high, with yellow cobs
//   withered                    dead corn     drooping, brown
// Rebuild only when Farm::CropRevision() changes.
std::vector<PropModels::Batch> BuildCropBatches(const Farm& farm, PropModels& models);
