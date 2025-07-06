#ifndef PEER_H
#define PEER_H

#include <string>
#include <set>
#include <map>
#include <mutex>
#include <vector>
#include <atomic>
#include <condition_variable>
#include "segment_manager.h"
#include "socket_layer.h"

class Peer {
public:
    Peer(const std::string& coordinatorIp, int coordinatorPort,
        const std::string& localFolder, int listeningPort);

    bool StartSeederMode(const std::string& filePath);
    bool StartDownload(const std::string& metaFilePath);
    void StartServingSegments();

private:
    std::string coordinatorIp_;
    int coordinatorPort_;
    std::string localFolder_;
    int listeningPort_;

    SegmentManager segmentManager_;
    SocketLayer socketLayer_;
    std::set<uint32_t> ownedSegments_;

    static std::map<int, std::set<std::string>> segmentOwners;
    static std::mutex segmentOwnersMutex;

    std::atomic<bool> segmentServerReady_;
    std::mutex readyMutex_;
    std::condition_variable readyCond_;

    bool DownloadSegmentFromPeer(const std::string& peerAddress, uint32_t segmentId);
    std::string GetPeerAddress() const;

    // Waits internally until the segment server is ready
    void WaitUntilServing();
};

#endif // PEER_H
