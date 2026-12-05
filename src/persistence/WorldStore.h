#pragma once
#include "WorldSnapshot.h"
#include <filesystem>

namespace world {
class WorldStore {
public:
    static constexpr size_t MaxFileBytes = 16 * 1024 * 1024;
    static ReadResult Read(const std::filesystem::path& path);
    // Synchronous, one writer per file. Keeps the last successful file as .bak.
    static Result Write(const std::filesystem::path& path, const WorldSnapshot& snapshot);
};
}
