#include "peer.h"
#include <iostream>
#include <sstream>
#include <filesystem>
#include <thread>

namespace fs = std::filesystem;

std::map<int, std::set<std::string>> Peer::segmentOwners;
std::mutex Peer::segmentOwnersMutex;

Peer::Peer(const std::string& coordinatorIp, int coordinatorPort,
    const std::string& localFolder, int listeningPort)
    : coordinatorIp_(coordinatorIp),
    coordinatorPort_(coordinatorPort),
    localFolder_(localFolder),
    listeningPort_(listeningPort),
    segmentServerReady_(false)
{
    socketLayer_.Initialize();
}

bool Peer::StartSeederMode(const std::string& filePath) {
    if (!segmentManager_.SegmentFile(filePath)) {
        std::cerr << "[Seeder] Failed to segment input file.\n";
        return false;
    }

    std::string metaPath = fs::path(filePath).replace_extension(".meta").string();
    if (!segmentManager_.SaveMetaFile(metaPath)) {
        std::cerr << "[Seeder] Failed to save meta file.\n";
        return false;
    }

    const FileMeta& meta = segmentManager_.GetFileMeta();

    {
        std::lock_guard<std::mutex> lock(segmentOwnersMutex);
        for (uint32_t i = 0; i < meta.segmentCount; ++i) {
            ownedSegments_.insert(i);
            segmentOwners[i].insert(GetPeerAddress());
            std::cout << "[Seeder] Registered segment " << i << " with Coordinator.\n";
        }
    }

    StartServingSegments();

    // Wait until segment server is actually ready (important fix)
    WaitUntilServing();

    return true;
}

bool Peer::StartDownload(const std::string& metaFilePath) {
    if (!segmentManager_.LoadMetaFile(metaFilePath)) {
        std::cerr << "[Downloader] Failed to load meta file.\n";
        return false;
    }

    const FileMeta& meta = segmentManager_.GetFileMeta();
    fs::create_directories(localFolder_);

    for (uint32_t segmentId = 0; segmentId < meta.segmentCount; ++segmentId) {
        std::set<std::string> peersWithSegment;
        {
            std::lock_guard<std::mutex> lock(segmentOwnersMutex);
            if (segmentOwners.find(segmentId) != segmentOwners.end()) {
                peersWithSegment = segmentOwners[segmentId];
            }
        }

        if (peersWithSegment.empty()) {
            std::cerr << "[Downloader] No peers have segment " << segmentId << "\n";
            return false;
        }

        bool downloaded = false;
        for (const auto& peerAddr : peersWithSegment) {
            if (peerAddr == GetPeerAddress()) continue;

            if (DownloadSegmentFromPeer(peerAddr, segmentId)) {
                downloaded = true;
                {
                    std::lock_guard<std::mutex> lock(segmentOwnersMutex);
                    ownedSegments_.insert(segmentId);
                    segmentOwners[segmentId].insert(GetPeerAddress());
                }
                break;
            }
        }

        if (!downloaded) {
            std::cerr << "[Downloader] Failed to download segment " << segmentId << "\n";
            return false;
        }
    }

    std::string outputFile = (fs::path(localFolder_) / ("output_" + meta.filename)).string();
    if (segmentManager_.ReassembleFile(outputFile)) {
        std::cout << "[Downloader] File successfully reassembled: " << outputFile << "\n";
        return true;
    }

    std::cerr << "[Downloader] Failed to reassemble file.\n";
    return false;
}

bool Peer::DownloadSegmentFromPeer(const std::string& peerAddress, uint32_t segmentId) {
    size_t sep = peerAddress.find(':');
    if (sep == std::string::npos) return false;

    std::string ip = peerAddress.substr(0, sep);
    int port = std::stoi(peerAddress.substr(sep + 1));

    int sock = socketLayer_.ConnectToServer(ip, port);
    if (sock == -1) return false;

    std::ostringstream req;
    req << "SEND " << segmentId;
    socketLayer_.SendMessage(sock, req.str());

    std::vector<uint8_t> data;
    if (!socketLayer_.ReceiveBinary(sock, data)) {
        socketLayer_.CloseSocket(sock);
        return false;
    }
    socketLayer_.CloseSocket(sock);

    const FileMeta& meta = segmentManager_.GetFileMeta();
    uint32_t expectedChecksum = meta.segments[segmentId].checksum;
    uint32_t actualChecksum = 0;
    for (auto b : data) actualChecksum += b;

    if (expectedChecksum != actualChecksum) {
        std::cerr << "[Checksum] Segment " << segmentId << " checksum mismatch.\n";
        return false;
    }

    if (!segmentManager_.SaveSegmentData(segmentId, data)) return false;

    std::cout << "[Download] Segment " << segmentId << " downloaded and verified from " << peerAddress << "\n";
    return true;
}

void Peer::StartServingSegments() {
    segmentServerReady_ = false;

    std::thread([this]() {
        int serverSocket = socketLayer_.CreateServerSocket(listeningPort_);
        if (serverSocket == -1) {
            std::cerr << "[SegmentServer] Failed to start on port " << listeningPort_ << "\n";
            return;
        }

        {
            std::lock_guard<std::mutex> lock(readyMutex_);
            segmentServerReady_ = true;
        }
        readyCond_.notify_all();

        std::cout << "[SegmentServer] Listening on port " << listeningPort_ << "\n";

        while (true) {
            int clientSocket = socketLayer_.AcceptClient(serverSocket);
            if (clientSocket == -1) continue;

            std::thread([this, clientSocket]() {
                std::string request = socketLayer_.ReceiveMessage(clientSocket);
                std::istringstream iss(request);
                std::string command;
                uint32_t segmentId;
                iss >> command >> segmentId;

                if (command == "SEND") {
                    std::vector<uint8_t> data;
                    if (segmentManager_.GetSegmentData(segmentId, data)) {
                        socketLayer_.SendBinary(clientSocket, data);
                        std::cout << "[SegmentServer] Sent segment " << segmentId << "\n";
                    }
                    else {
                        std::cerr << "[SegmentServer] Segment " << segmentId << " not found.\n";
                    }
                }

                socketLayer_.CloseSocket(clientSocket);
                }).detach();
        }
        }).detach();
}

void Peer::WaitUntilServing() {
    std::unique_lock<std::mutex> lock(readyMutex_);
    readyCond_.wait(lock, [this]() { return segmentServerReady_.load(); });
}

std::string Peer::GetPeerAddress() const {
    return "127.0.0.1:" + std::to_string(listeningPort_);
}
