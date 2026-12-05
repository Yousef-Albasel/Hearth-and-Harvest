#pragma once
#include "WorldSnapshot.h"
#include <string_view>

namespace world {
class WorldSerializer {
public:
    // Empty string means valid. Never requires graphics or game objects.
    static std::string Validate(const WorldSnapshot& snapshot);
    static std::string Encode(const WorldSnapshot& snapshot);
    static ReadResult Decode(std::string_view json);
};
}
