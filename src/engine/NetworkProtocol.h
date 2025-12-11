#pragma once
#include <glm/glm.hpp>

// Packet types to distinguish messages
enum class PacketType : int {
    CONNECT = 0,
    DISCONNECT,
    POSITION_UPDATE
};

// Standard header for every packet
struct PacketHeader {
    PacketType type;
    unsigned int playerId; // Unique ID assigned by server (0 for server)
};


enum class NetworkCharacterState : unsigned char {
    Idle = 0,
    Walking = 1,
    Running = 2,
    UsingTool = 3,
    Jumping = 4
};

// Specific packet for position
struct PositionPacket {
    PacketHeader header;
    glm::vec3 position;
    glm::vec3 velocity;
    float rotationY;
    NetworkCharacterState animState;
    float animationTime;
    bool isGrounded;
};
