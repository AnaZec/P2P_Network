#include "coordinator_server.h"
#include <iostream>
#include <thread>
#include <sstream>
#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "Ws2_32.lib")

CoordinatorServer::CoordinatorServer(int port)
    : listenPort_(port), socketLayer_() {
}

void CoordinatorServer::Start() {
    if (!socketLayer_.Initialize()) {
        std::cerr << "[Coordinator] Failed to initialize WinSock.\n";
        return;
    }

    int serverSocket = socketLayer_.CreateServerSocket(listenPort_);
    if (serverSocket == -1) {
        std::cerr << "[Coordinator] Failed to create server socket.\n";
        return;
    }

    std::cout << "[Coordinator] Listening on port " << listenPort_ << "...\n";

    while (true) {
        int clientSocket = socketLayer_.AcceptClient(serverSocket);
        if (clientSocket == -1) continue;

        std::thread(&CoordinatorServer::HandleClient, this, clientSocket).detach();
    }
}

void CoordinatorServer::HandleClient(int clientSocket) {
    std::string peerAddr = GetPeerAddress(clientSocket);
    std::cout << "[Coordinator] Connected: " << peerAddr << "\n";

    while (true) {
        std::string msg = socketLayer_.ReceiveMessage(clientSocket);
        if (msg.empty()) {
            std::cout << "[Coordinator] Client disconnected: " << peerAddr << "\n";
            socketLayer_.CloseSocket(clientSocket);
            return;
        }

        ProcessMessage(clientSocket, msg);
    }
}

void CoordinatorServer::ProcessMessage(int clientSocket, const std::string& message) {
    std::istringstream iss(message);
    std::string command;
    iss >> command;

    if (command == "GET") {
        SegmentIndex id;
        iss >> id;
        SendPeersForSegment(clientSocket, id);
    }
    else if (command == "HAVE") {
        SegmentIndex id;
        iss >> id;
        RegisterSegment(clientSocket, id);
    }
    else {
        std::cerr << "[Coordinator] Unknown command: " << message << "\n";
    }
}

void CoordinatorServer::SendPeersForSegment(int clientSocket, SegmentIndex segmentId) {
    std::lock_guard<std::mutex> lock(mapMutex_);
    auto it = segmentAvailability_.find(segmentId);

    std::ostringstream oss;
    oss << "PEERS " << segmentId;

    if (it != segmentAvailability_.end()) {
        for (const auto& peer : it->second) {
            oss << " " << peer;
        }
    }

    socketLayer_.SendMessage(clientSocket, oss.str());
}

void CoordinatorServer::RegisterSegment(int clientSocket, SegmentIndex segmentId) {
    std::string peerAddr = GetPeerAddress(clientSocket);

    std::lock_guard<std::mutex> lock(mapMutex_);
    segmentAvailability_[segmentId].insert(peerAddr);

    std::cout << "[Coordinator] Peer " << peerAddr << " has segment " << segmentId << "\n";
}

std::string CoordinatorServer::GetPeerAddress(int socket) {
    sockaddr_in addr;
    int addrLen = sizeof(addr);
    getpeername(socket, reinterpret_cast<sockaddr*>(&addr), &addrLen);
    char ipStr[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &addr.sin_addr, ipStr, sizeof(ipStr));
    return std::string(ipStr) + ":" + std::to_string(ntohs(addr.sin_port));
}
