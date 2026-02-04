#pragma once
#include <functional>



struct ChunkKey {
    int x;
    int z;
    
    ChunkKey() : x(0), z(0) {}
    ChunkKey(int x_, int z_) : x(x_), z(z_) {}
    
    bool operator<(const ChunkKey& other) const {
        if (x != other.x) return x < other.x;
        return z < other.z;
    }
    
    bool operator==(const ChunkKey& other) const {
        return x == other.x && z == other.z;
    }
    
    bool operator!=(const ChunkKey& other) const {
        return !(*this == other);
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