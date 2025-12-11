#pragma once
#include <functional>

struct ChunkKey {
    int x, z;
    
    bool operator==(const ChunkKey& other) const {
        return x == other.x && z == other.z;
    }
};

namespace std {
    template<>
    struct hash<ChunkKey> {
        size_t operator()(const ChunkKey& k) const {
            return hash<int>()(k.x) ^ (hash<int>()(k.z) << 1);
        }
    };
}