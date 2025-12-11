#include "NetworkManager.h"
#include <iostream>
#include "NetworkProtocol.h"

bool NetworkManager::Init() {
    if (enet_initialize() != 0) {
        std::cerr << "An error occurred while initializing ENet." << std::endl;
        return false;
    }
    return true;
}

void NetworkManager::Shutdown() {
    if (host) {
        enet_host_destroy(host);
    }
    enet_deinitialize();
}

bool NetworkManager::CreateHost(int port) {
    ENetAddress address;
    address.host = ENET_HOST_ANY;
    address.port = port;

    host = enet_host_create(&address, 32, 2, 0, 0);
    
    if (host == NULL) {
        std::cerr << "An error occurred while trying to create an ENet server host." << std::endl;
        return false;
    }
    
    isServer = true;
    isConnected = true;
    myPlayerId = 0;
    nextClientId = 1; // Server is ID 0, clients start from 1
    std::cout << "Server started on port " << port << std::endl;
    return true;
}

bool NetworkManager::Connect(std::string ip, int port) {
    host = enet_host_create(NULL, 1, 2, 0, 0); // Client host
    
    if (host == NULL) {
        std::cerr << "Failed to create client host" << std::endl;
        return false;
    }

    ENetAddress address;
    enet_address_set_host(&address, ip.c_str());
    address.port = port;

    // Initiate connection
    peer = enet_host_connect(host, &address, 2, 0);
    if (peer == NULL) {
        std::cerr << "No available peers for initiating an ENet connection." << std::endl;
        return false;
    }
    
    isServer = false;
    return true;
}

void NetworkManager::Update() {
    if (!host) return;

    ENetEvent event;
    // Wait up to 0 milliseconds for an event (non-blocking)
    while (enet_host_service(host, &event, 0) > 0) {
        switch (event.type) {
            case ENET_EVENT_TYPE_CONNECT:
                std::cout << "A new user connected from " << event.peer->address.host << ":" << event.peer->address.port << std::endl;
                
                if (isServer) {
                    // Assign player ID to new client
                    unsigned int assignedId = nextClientId++;
                    event.peer->data = (void*)(uintptr_t)assignedId;
                    
                    std::cout << "Assigned player ID " << assignedId << " to new client" << std::endl;
                    
                    // Send ID assignment to the client
                    PacketHeader idPacket;
                    idPacket.type = PacketType::CONNECT;
                    idPacket.playerId = assignedId;
                    
                    ENetPacket* packet = enet_packet_create(&idPacket, sizeof(PacketHeader), ENET_PACKET_FLAG_RELIABLE);
                    enet_peer_send(event.peer, 0, packet);
                } else {
                    // Client connected to server
                    isConnected = true;
                    std::cout << "Successfully connected to server!" << std::endl;
                }
                break;

            case ENET_EVENT_TYPE_RECEIVE:
                if (event.packet->dataLength >= sizeof(PacketHeader)) {
                    PacketHeader* header = (PacketHeader*)event.packet->data;
                    
                    // If client receives CONNECT packet, this is ID assignment
                    if (!isServer && header->type == PacketType::CONNECT) {
                        myPlayerId = header->playerId;
                        std::cout << "Received player ID from server: " << myPlayerId << std::endl;
                    }
                    
                    // If server receives a packet, relay it to all other clients
                    if (isServer && header->type == PacketType::POSITION_UPDATE) {
                        // Broadcast to all clients except sender
                        for (size_t i = 0; i < host->peerCount; i++) {
                            ENetPeer* currentPeer = &host->peers[i];
                            if (currentPeer->state == ENET_PEER_STATE_CONNECTED && currentPeer != event.peer) {
                                ENetPacket* relayPacket = enet_packet_create(event.packet->data, event.packet->dataLength, 0);
                                enet_peer_send(currentPeer, 0, relayPacket);
                            }
                        }
                    }
                    
                    // Call user callback
                    if (packetCallback) {
                        packetCallback(header, event.packet->data);
                    }
                }
                enet_packet_destroy(event.packet);
                break;

            case ENET_EVENT_TYPE_DISCONNECT:
                if (isServer) {
                    unsigned int disconnectedId = (unsigned int)(uintptr_t)event.peer->data;
                    std::cout << "Player " << disconnectedId << " disconnected." << std::endl;
                } else {
                    std::cout << "Disconnected from server." << std::endl;
                    isConnected = false;
                }
                break;
        }
    }
}

void NetworkManager::SendPacket(const void* data, size_t size, bool reliable) {
    if (!isConnected) return;
    
    ENetPacket* packet = enet_packet_create(data, size, reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
    
    if (isServer) {
        // Server broadcasts to all clients
        enet_host_broadcast(host, 0, packet);
    } else if (peer) {
        // Client sends to server
        enet_peer_send(peer, 0, packet);
    }
}