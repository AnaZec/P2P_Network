#pragma once
#include "Common.h"

class Peer {
public:
    Peer(const std::string& coordIP, int coordPort,
        const std::string& name, const std::string& folder, int listenPort);
    ~Peer();

    void Run(); // connects, registers, serves segments, interactive download loop

private:
    PeerInfo self_;
    std::string coordIP_;
    int coordPort_;
    SOCKET coordSock_ = INVALID_SOCKET;

    std::atomic<bool> serving_{ true };
    SOCKET listenSock_ = INVALID_SOCKET;
    std::thread serveThread_;

    // Local catalog for our folder
    std::unordered_map<std::string, FileInfo> localFiles_;

    // --------- coordinator interaction ----------
    bool ConnectCoordinator();
    bool SendHello();
    bool RegisterLocalFiles();
    bool SendFileRegistration(const FileInfo& fi, const std::string& fullPath);

    bool RequestFileList(std::vector<FileInfo>& out);
    bool RequestSegLocation(const std::string& file, int index, std::string& outIP, int& outPort, std::string& ownerName);
    bool NotifyHave(const std::string& file, int index);
    bool NotifyFileDownloaded(const std::string& file);

    // --------- local helper ----------
    void ScanLocalFolder();
    FileInfo BuildFileInfo(const fs::path& path);

    // downloading
    bool DownloadFile(const FileInfo& target);
    bool DownloadSegmentFromPeer(const std::string& ip, int port, const std::string& file, int index,
        std::vector<char>& outSeg, uint64_t& totalSize);
    // serving thread
    void ServeLoop();
    void HandlePeerClient(SOCKET s);

    // print helpers
    static void PrintFileList(const std::vector<FileInfo>& list);
};
