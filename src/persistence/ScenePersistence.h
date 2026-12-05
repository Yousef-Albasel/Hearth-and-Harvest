#pragma once
#include "WorldSnapshot.h"
class Scene;

namespace world {
class ScenePersistence {
public:
    // Call on the scene/update thread. Returned data owns all its values.
    static WorldSnapshot Capture(const Scene& scene);
    // Validate and prepare replacements before committing. Requires the GL thread.
    static Result Restore(Scene& scene, const WorldSnapshot& snapshot);
};
}
