#pragma once
#include "Common.h"

class Coordinator {
public:
    explicit Coordinator(int port, const std::string& manifestPath = "manifest.db");
    ~Coordinator();

    void Start(); // blocking

private:
    int port_;
    SOCKET listenSock_ = INVALID_SOCKET;
    std::atomic<bool> running_{ true };
    std::mutex mtx_; // protects peers_, manifest_
    std::unordered_map<std::string, PeerInfo> peersByName_; // name -> PeerInfo
    std::unordered_map<SOCKET, std::string> peerNameBySocket_;
    Manifest manifest_;
    fs::path manifestPath_;

    void ClientThread(SOCKET s);

    // handlers
    bool HandleHello(const std::vector<std::string>& parts, SOCKET s);
    bool HandleFileBegin(const std::vector<std::string>& parts, SOCKET s);
    bool HandleFileSeg(const std::vector<std::string>& parts, SOCKET s);
    bool HandleFileEnd(const std::vector<std::string>& parts, SOCKET s);
    bool HandleReqList(SOCKET s);
    bool HandleReqSegLoc(const std::vector<std::string>& parts, SOCKET s);
    bool HandleNotifyHave(const std::vector<std::string>& parts, SOCKET s);
    bool HandleFileDownloaded(const std::vector<std::string>& parts, SOCKET s);

    void SaveManifestLocked();
    void SendCurrentFileListLocked(SOCKET s);
};
