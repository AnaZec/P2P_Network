#pragma once

#include <unordered_map>
#include <unordered_set>
#include <string>
#include <vector>
#include <mutex>
#include "common_types.h"
#include "socket_layer.h"

// Stores the list of peers that have a specific segment
using SegmentPeerMap = std::unordered_map<SegmentIndex, std::unordered_set<std::string>>;

class CoordinatorServer {
public:
    CoordinatorServer(int port);

    // Starts listening and processing peer requests
    void Start();

private:
    int listenPort_;
    SocketLayer socketLayer_;
    SegmentPeerMap segmentAvailability_;
    std::mutex mapMutex_;

    void HandleClient(int clientSocket);
    void ProcessMessage(int clientSocket, const std::string& message);
    void SendPeersForSegment(int clientSocket, SegmentIndex segmentId);
    void RegisterSegment(int clientSocket, SegmentIndex segmentId);

    std::string GetPeerAddress(int socket);
};