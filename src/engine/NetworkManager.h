#pragma once
#include <enet/enet.h>
#include <string>
#include <vector>
#include <iostream>
#include <map>
#include <functional>
#include "NetworkProtocol.h"

// Callback function type for when we receive data
typedef std::function<void(const PacketHeader* header, const unsigned char* data)> OnPacketReceivedCallback;

class NetworkManager {
public:
    static NetworkManager& Get() { static NetworkManager instance; return instance; }

    // Initialization
    bool Init();
    void Shutdown();

    // Connection Setup
    bool CreateHost(int port);              // Become the Server
    bool Connect(std::string ip, int port); // Become a Client
    void Disconnect();

    // Main Loop
    void Update();

    // Sending Data
    void SendPacket(const void* data, size_t size, bool reliable = false);
    
    // State getters
    bool IsServer() const { return isServer; }
    bool IsConnected() const { return isConnected; }
    unsigned int GetMyPlayerId() const { return myPlayerId; }

    // Callback setup
    void SetPacketCallback(OnPacketReceivedCallback cb) { packetCallback = cb; }

private:
    NetworkManager() {} // Singleton private constructor
    
    ENetHost* host = nullptr;
    ENetPeer* peer = nullptr; // For client: the server. For server: unused (we use host->peers)
    
    bool isServer = false;
    bool isConnected = false;
    unsigned int myPlayerId = 0;
    unsigned int nextClientId = 1; // For server: next ID to assign to connecting clients

    OnPacketReceivedCallback packetCallback = nullptr;
};