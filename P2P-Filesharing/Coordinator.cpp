#include "Coordinator.h"
#include <random>
#include <ctime>
#include <iostream>

Coordinator::Coordinator(int port, const std::string& manifestPath) : port_(port), manifestPath_(manifestPath) {
    WinsockInit();
    listenSock_ = CreateTcpListener((uint16_t)port_);
    if (listenSock_ == INVALID_SOCKET) {
        std::cerr << "[Coordinator] Failed to listen on port " << port_ << "\n";
        std::exit(1);
    }
    {
        std::lock_guard<std::mutex> lk(mtx_);
        manifest_.Load(manifestPath_);
    }
    std::cout << "[Coordinator] Listening on " << port_ << "\n";
}

Coordinator::~Coordinator() {
    running_ = false;
    if (listenSock_ != INVALID_SOCKET) closesocket(listenSock_);
    WinsockCleanup();
}

void Coordinator::Start() {
    while (running_) {
        SOCKET s = accept(listenSock_, nullptr, nullptr);
        if (s == INVALID_SOCKET) continue;
        std::cout << "[Coordinator] New connection accepted: socket=" << s << "\n";
        std::thread(&Coordinator::ClientThread, this, s).detach();
    }
}

void Coordinator::ClientThread(SOCKET s) {
    std::string line;
    while (RecvLine(s, line)) {
        if (line.empty()) continue;
        auto parts = Split(line, ' ');
        if (parts.empty()) continue;
        const std::string& cmd = parts[0];

        std::cout << "[Coordinator] Received command from socket " << s << ": " << line << "\n";

        bool ok = true;
        if (cmd == "HELLO_PEER") ok = HandleHello(parts, s);
        else if (cmd == "FILE_BEGIN") ok = HandleFileBegin(parts, s);
        else if (cmd == "FILE_SEG") ok = HandleFileSeg(parts, s);
        else if (cmd == "FILE_END") ok = HandleFileEnd(parts, s);
        else if (cmd == "REQ_FILE_LIST") ok = HandleReqList(s);
        else if (cmd == "REQ_SEG_LOC") ok = HandleReqSegLoc(parts, s);
        else if (cmd == "NOTIFY_HAVE") ok = HandleNotifyHave(parts, s);
        else if (cmd == "FILE_DOWNLOADED") ok = HandleFileDownloaded(parts, s);
        else {
            SendLine(s, "ERROR UnknownCommand");
            std::cout << "[Coordinator] Unknown command from socket " << s << ": " << cmd << "\n";
        }

        if (!ok) break;
    }

    // remove socket mapping when peer disconnects
    {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it = peerNameBySocket_.find(s);
        if (it != peerNameBySocket_.end()) {
            std::cout << "[Coordinator] Peer disconnected: " << it->second << " (socket=" << s << ")\n";
            peerNameBySocket_.erase(it);
        }
    }

    closesocket(s);
}

bool Coordinator::HandleHello(const std::vector<std::string>& parts, SOCKET s) {
    if (parts.size() < 4) { SendLine(s, "ERROR HELLO_PEER_Args"); return true; }

    PeerInfo pi;
    pi.name = parts[1];
    pi.ip = parts[2];
    pi.port = std::stoi(parts[3]);

    {
        std::lock_guard<std::mutex> lk(mtx_);
        peersByName_[pi.name] = pi;
        peerNameBySocket_[s] = pi.name;   // store socket -> peer name
    }

    SendLine(s, "OK");
    std::cout << "[Coordinator] Registered new peer: " << pi.name << " (" << pi.ip << ":" << pi.port << ")\n";
    return true;
}

bool Coordinator::HandleFileEnd(const std::vector<std::string>& parts, SOCKET s) {
    if (parts.size() < 3) { SendLine(s, "ERROR FILE_END_Args"); return true; }
    std::string peer = parts[1], file = parts[2];
    SendLine(s, "OK");
    std::cout << "[Coordinator] FILE_END received: peer=" << peer << " file=" << file << "\n";
    return true;
}

bool Coordinator::HandleFileBegin(const std::vector<std::string>& parts, SOCKET s) {
    if (parts.size() < 5) { SendLine(s, "ERROR FILE_BEGIN_Args"); return true; }
    std::string peer = parts[1];
    std::string file = parts[2];
    uint64_t size = std::stoull(parts[3]);
    int numSegments = std::stoi(parts[4]);

    std::lock_guard<std::mutex> lk(mtx_);
    auto& fi = manifest_.files[file];
    fi.name = file;
    fi.size = size;
    fi.numSegments = numSegments;
    fi.checksums.assign(numSegments, "");

    SendLine(s, "OK");
    std::cout << "[Coordinator] FILE_BEGIN: peer=" << peer << " file=" << file << " size=" << size << " segments=" << numSegments << "\n";
    return true;
}

bool Coordinator::HandleFileSeg(const std::vector<std::string>& parts, SOCKET s) {
    if (parts.size() < 5) { SendLine(s, "ERROR FILE_SEG_Args"); return true; }
    std::string peer = parts[1], file = parts[2];
    int index = std::stoi(parts[3]);
    std::string crc = parts[4];

    std::lock_guard<std::mutex> lk(mtx_);
    auto it = manifest_.files.find(file);
    if (it == manifest_.files.end()) { SendLine(s, "ERROR UnknownFile"); return true; }
    if (index < 0 || index >= it->second.numSegments) { SendLine(s, "ERROR BadIndex"); return true; }

    it->second.checksums[index] = crc;
    manifest_.owners[KeyFI(file, index)].insert(peer);
    SaveManifestLocked();

    SendLine(s, "OK");
    std::cout << "[Coordinator] FILE_SEG: peer=" << peer << " file=" << file << " segment=" << index << " crc=" << crc << "\n";
    return true;
}

bool Coordinator::HandleReqList(SOCKET s) {
    std::lock_guard<std::mutex> lk(mtx_);
    SendCurrentFileListLocked(s);
    std::cout << "[Coordinator] REQ_FILE_LIST handled for socket " << s << "\n";
    return true;
}

void Coordinator::SendCurrentFileListLocked(SOCKET s) {
    int n = (int)manifest_.files.size();
    SendLine(s, "FILE_LIST_BEGIN " + std::to_string(n));
    int idx = 1;
    for (auto& kv : manifest_.files) {
        SendLine(s, "FILE_LIST_ITEM " + std::to_string(idx) + " " + kv.first + " " + std::to_string(kv.second.size) + " " + std::to_string(kv.second.numSegments));
        ++idx;
    }
    SendLine(s, "FILE_LIST_END");
    std::cout << "[Coordinator] Sent file list to socket " << s << "\n";
}

bool Coordinator::HandleReqSegLoc(const std::vector<std::string>& parts, SOCKET s) {
    if (parts.size() < 3) {
        SendLine(s, "ERROR REQ_SEG_LOC_Args");
        return true;
    }

    std::string file = parts[1];
    int index = std::stoi(parts[2]);

    std::lock_guard<std::mutex> lk(mtx_);
    auto fit = manifest_.files.find(file);
    if (fit == manifest_.files.end()) {
        SendLine(s, "ERROR UnknownFile");
        return true;
    }

    if (index >= fit->second.numSegments) {
        SendLine(s, "FILE_COMPLETE " + file);
        return true;
    }

    auto oit = manifest_.owners.find(KeyFI(file, index));
    if (oit == manifest_.owners.end() || oit->second.empty()) {
        SendLine(s, "SEG_LOC NONE");
        return true;
    }

    std::string requesterName;
    auto sit = peerNameBySocket_.find(s);
    if (sit != peerNameBySocket_.end()) requesterName = sit->second;

    std::vector<std::string> candidates;
    for (auto& p : oit->second) {
        if (p != requesterName) candidates.push_back(p);
    }

    if (candidates.empty()) {
        SendLine(s, "SEG_LOC NONE");
        return true;
    }

    static std::mt19937 rng{ static_cast<unsigned>(std::time(nullptr)) };
    std::uniform_int_distribution<size_t> dist(0, candidates.size() - 1);
    std::string ownerName = candidates[dist(rng)];

    auto pit = peersByName_.find(ownerName);
    if (pit == peersByName_.end()) {
        SendLine(s, "SEG_LOC NONE");
        return true;
    }

    SendLine(s, "SEG_LOC " + pit->second.ip + " " + std::to_string(pit->second.port) + " " + ownerName);
    std::cout << "[Coordinator] REQ_SEG_LOC: requester=" << requesterName << " file=" << file << " segment=" << index
        << " -> owner=" << ownerName << " (" << pit->second.ip << ":" << pit->second.port << ")\n";
    return true;
}

bool Coordinator::HandleNotifyHave(const std::vector<std::string>& parts, SOCKET s) {
    if (parts.size() < 4) { SendLine(s, "ERROR NOTIFY_HAVE_Args"); return true; }
    std::string peer = parts[1], file = parts[2];
    int index = std::stoi(parts[3]);
    std::lock_guard<std::mutex> lk(mtx_);
    manifest_.owners[KeyFI(file, index)].insert(peer);
    SaveManifestLocked();
    SendLine(s, "OK");
    std::cout << "[Coordinator] NOTIFY_HAVE: peer=" << peer << " file=" << file << " segment=" << index << "\n";
    return true;
}

bool Coordinator::HandleFileDownloaded(const std::vector<std::string>& parts, SOCKET s) {
    if (parts.size() < 3) { SendLine(s, "ERROR FILE_DOWNLOADED_Args"); return true; }
    std::string peer = parts[1], file = parts[2];
    SendLine(s, "ACK_FILE_DOWNLOADED " + file);
    std::cout << "[Coordinator] FILE_DOWNLOADED: peer=" << peer << " file=" << file << "\n";
    return true;
}

void Coordinator::SaveManifestLocked() {
    manifest_.Save(manifestPath_);
    std::cout << "[Coordinator] Manifest saved.\n";
}
