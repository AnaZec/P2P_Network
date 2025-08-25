#include "Peer.h"

Peer::Peer(const std::string& coordIP, int coordPort,
    const std::string& name, const std::string& folder, int listenPort)
{
    WinsockInit();
    coordIP_ = coordIP;
    coordPort_ = coordPort;
    self_.name = name;
    self_.folderPath = folder;
    self_.ip = "127.0.0.1"; // simple default for local demo
    self_.port = listenPort;
    fs::create_directories(self_.folderPath);
}

Peer::~Peer() {
    serving_ = false;
    if (listenSock_ != INVALID_SOCKET) closesocket(listenSock_);
    if (serveThread_.joinable()) serveThread_.join();
    if (coordSock_ != INVALID_SOCKET) closesocket(coordSock_);
    WinsockCleanup();
}

bool Peer::ConnectCoordinator() {
    coordSock_ = ConnectTcp(coordIP_, (uint16_t)coordPort_);
    if (coordSock_ == INVALID_SOCKET) {
        std::cerr << "[Peer] Could not connect to coordinator.\n";
        return false;
    }
    return true;
}

bool Peer::SendHello() {
    std::ostringstream oss;
    oss << "HELLO_PEER " << self_.name << " " << self_.ip << " " << self_.port;
    if (!SendLine(coordSock_, oss.str())) return false;
    std::string resp;
    if (!RecvLine(coordSock_, resp)) return false;
    if (resp.rfind("OK", 0) != 0) {
        std::cerr << "[Peer] HELLO_PEER failed: " << resp << "\n";
        return false;
    }
    return true;
}

void Peer::ScanLocalFolder() {
    localFiles_.clear();
    for (auto& p : fs::directory_iterator(self_.folderPath)) {
        if (!p.is_regular_file()) continue;
        auto fi = BuildFileInfo(p.path());
        localFiles_[fi.name] = std::move(fi);
    }
}

FileInfo Peer::BuildFileInfo(const fs::path& path) {
    FileInfo fi;
    fi.name = path.filename().string();
    fi.size = fs::file_size(path);
    fi.numSegments = (int)((fi.size + SEGMENT_SIZE - 1) / SEGMENT_SIZE);
    fi.checksums.resize(fi.numSegments);

    std::ifstream f(path, std::ios::binary);
    std::vector<char> buffer; buffer.reserve(SEGMENT_SIZE);
    for (int i = 0; i < fi.numSegments; ++i) {
        std::vector<char> seg;
        uint64_t fszz = 0;
        if (!ReadFileSegment(path, i, seg, fszz)) {
            throw std::runtime_error("Failed reading segment");
        }
        fi.checksums[i] = crc32_hex(seg);
    }
    return fi;
}

bool Peer::SendFileRegistration(const FileInfo& fi, const std::string& fullPath) {
    std::ostringstream beg;
    beg << "FILE_BEGIN " << self_.name << " " << fi.name << " " << fi.size << " " << fi.numSegments;
    if (!SendLine(coordSock_, beg.str())) return false;
    std::string resp;
    if (!RecvLine(coordSock_, resp) || resp.rfind("OK", 0) != 0) return false;

    for (int i = 0; i < fi.numSegments; ++i) {
        std::ostringstream s;
        s << "FILE_SEG " << self_.name << " " << fi.name << " " << i << " " << fi.checksums[i];
        if (!SendLine(coordSock_, s.str())) return false;
        if (!RecvLine(coordSock_, resp) || resp.rfind("OK", 0) != 0) return false;
    }
    std::ostringstream end;
    end << "FILE_END " << self_.name << " " << fi.name;
    if (!SendLine(coordSock_, end.str())) return false;
    if (!RecvLine(coordSock_, resp) || resp.rfind("OK", 0) != 0) return false;
    return true;
}

bool Peer::RegisterLocalFiles() {
    ScanLocalFolder();
    for (auto& kv : localFiles_) {
        auto full = JoinPath(self_.folderPath, kv.first).string();
        if (!SendFileRegistration(kv.second, full)) {
            std::cerr << "[Peer] Registration failed for " << kv.first << "\n";
            return false;
        }
    }
    return true;
}

bool Peer::RequestFileList(std::vector<FileInfo>& out) {
    if (!SendLine(coordSock_, "REQ_FILE_LIST")) return false;

    std::string line;
    if (!RecvLine(coordSock_, line)) return false;
    if (line.rfind("FILE_LIST_BEGIN", 0) != 0) return false;
    // optional count we ignore
    while (true) {
        if (!RecvLine(coordSock_, line)) return false;
        if (line == "FILE_LIST_END") break;
        // FILE_LIST_ITEM <idx> <name> <size> <numSegments>
        auto parts = Split(line, ' ');
        if (parts.size() >= 5 && parts[0] == "FILE_LIST_ITEM") {
            FileInfo fi;
            fi.name = parts[2];
            fi.size = std::stoull(parts[3]);
            fi.numSegments = std::stoi(parts[4]);
            out.push_back(std::move(fi));
        }
    }
    return true;
}

bool Peer::RequestSegLocation(const std::string& file, int index, std::string& outIP, int& outPort, std::string& ownerName) {
    std::ostringstream oss; oss << "REQ_SEG_LOC " << file << " " << index;
    if (!SendLine(coordSock_, oss.str())) return false;

    std::string resp;
    if (!RecvLine(coordSock_, resp)) return false;

    if (resp.rfind("FILE_COMPLETE", 0) == 0) {
        return false; // indicates done
    }
    if (resp.rfind("SEG_LOC NONE", 0) == 0) {
        outIP.clear(); outPort = 0; ownerName.clear();
        return true;
    }
    // SEG_LOC <ip> <port> <ownerName>
    auto parts = Split(resp, ' ');
    if (parts.size() == 4 && parts[0] == "SEG_LOC") {
        outIP = parts[1];
        outPort = std::stoi(parts[2]);
        ownerName = parts[3];
        return true;
    }
    std::cerr << "[Peer] Bad response for REQ_SEG_LOC: " << resp << "\n";
    return false;
}

bool Peer::NotifyHave(const std::string& file, int index) {
    std::ostringstream oss; oss << "NOTIFY_HAVE " << self_.name << " " << file << " " << index;
    if (!SendLine(coordSock_, oss.str())) return false;
    std::string resp; if (!RecvLine(coordSock_, resp)) return false;
    return resp.rfind("OK", 0) == 0;
}

bool Peer::NotifyFileDownloaded(const std::string& file) {
    std::ostringstream oss; oss << "FILE_DOWNLOADED " << self_.name << " " << file;
    if (!SendLine(coordSock_, oss.str())) return false;
    std::string resp; if (!RecvLine(coordSock_, resp)) return false;
    std::cout << "[Peer] " << resp << "\n";
    return true;
}

void Peer::ServeLoop() {
    listenSock_ = CreateTcpListener((uint16_t)self_.port);
    if (listenSock_ == INVALID_SOCKET) {
        std::cerr << "[Peer] Failed to create serve listener on " << self_.port << "\n";
        return;
    }
    std::cout << "[Peer] Serving segments on " << self_.port << "\n";
    while (serving_) {
        SOCKET s = accept(listenSock_, nullptr, nullptr);
        if (s == INVALID_SOCKET) continue;
        std::thread(&Peer::HandlePeerClient, this, s).detach();
    }
}

void Peer::HandlePeerClient(SOCKET s) {
    std::string line;
    if (!RecvLine(s, line)) { closesocket(s); return; }
    // GET_SEG <file> <index>
    auto parts = Split(line, ' ');
    if (parts.size() < 3 || parts[0] != "GET_SEG") {
        SendLine(s, "ERROR");
        closesocket(s); return;
    }
    std::string file = parts[1];
    int index = std::stoi(parts[2]);

    fs::path full = JoinPath(self_.folderPath, file);
    std::vector<char> seg;
    uint64_t fsize = 0;
    if (!ReadFileSegment(full, index, seg, fsize)) {
        SendLine(s, "RESP_SEG 0");
        closesocket(s); return;
    }
    // send size then bytes
    SendLine(s, "RESP_SEG " + std::to_string(seg.size()) + " " + std::to_string(fsize));
    SendAll(s, seg.data(), (int)seg.size());
    closesocket(s);
}

bool Peer::DownloadSegmentFromPeer(const std::string& ip, int port, const std::string& file, int index,
    std::vector<char>& outSeg, uint64_t& totalSize)
{
    SOCKET s = ConnectTcp(ip, (uint16_t)port);
    if (s == INVALID_SOCKET) return false;
    std::ostringstream oss; oss << "GET_SEG " << file << " " << index;
    if (!SendLine(s, oss.str())) { closesocket(s); return false; }

    std::string hdr;
    if (!RecvLine(s, hdr)) { closesocket(s); return false; }
    auto parts = Split(hdr, ' ');
    if (parts.size() < 3 || parts[0] != "RESP_SEG") { closesocket(s); return false; }
    int sz = std::stoi(parts[1]);
    totalSize = (parts.size() >= 3) ? std::stoull(parts[2]) : 0;
    if (sz <= 0) { closesocket(s); return false; }
    outSeg.resize(sz);
    bool ok = RecvAll(s, outSeg.data(), sz);
    closesocket(s);
    return ok;
}

bool Peer::DownloadFile(const FileInfo& target) {
    std::cout << "[Peer] Downloading: " << target.name << " (" << target.numSegments << " segments)\n";
    fs::path outPath = JoinPath(self_.folderPath, target.name);

    for (int idx = 0; idx < target.numSegments; ++idx) {
        bool segmentDownloaded = false;
        int attempt = 0;

        while (!segmentDownloaded) {
            std::string ip, owner;
            int port = 0;

            if (!RequestSegLocation(target.name, idx, ip, port, owner)) {
                // Segment might not be available yet
                std::this_thread::sleep_for(std::chrono::milliseconds(300));
                continue;
            }

            if (ip.empty() || port == 0) {
                // No peer has it yet, wait a bit
                std::this_thread::sleep_for(std::chrono::milliseconds(300));
                continue;
            }

            std::vector<char> seg;
            uint64_t totalSize = 0;

            if (DownloadSegmentFromPeer(ip, port, target.name, idx, seg, totalSize)) {
                // Write to file
                if (!WriteFileSegment(outPath, idx, seg, target.size)) {
                    std::cerr << "[Peer] Failed writing segment " << idx << "\n";
                    return false;
                }

                // Notify coordinator
                if (!NotifyHave(target.name, idx)) {
                    std::cerr << "[Peer] Failed NOTIFY_HAVE for segment " << idx << "\n";
                }

                std::string crc = crc32_hex(seg);
                std::cout << "  - segment " << idx << " from " << ip << ":" << port
                    << " (" << seg.size() << " bytes) CRC32=" << crc << " OK\n";

                segmentDownloaded = true;
            }
            else {
                // Failed download, maybe peer left
                std::cerr << "[Peer] Failed to download segment " << idx << " from " << ip << ":" << port
                    << " (retrying with another peer)\n";

                // Optional: small backoff before retry
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                attempt++;
                if (attempt > 50) {
                    std::cerr << "[Peer] Too many attempts for segment " << idx << ", aborting.\n";
                    return false;
                }
            }
        }
    }

    NotifyFileDownloaded(target.name);
    std::cout << "[Peer] FILE " << target.name << " downloaded.\n";
    return true;
}


void Peer::PrintFileList(const std::vector<FileInfo>& list) {
    std::cout << "Available files:\n";
    int i = 1;
    for (auto& f : list) {
        std::cout << i++ << ". " << f.name << "  (" << f.size << " bytes, " << f.numSegments << " segments)\n";
    }
}

void Peer::Run() {
    // Serving thread
    serveThread_ = std::thread(&Peer::ServeLoop, this);

    // Connect & register
    if (!ConnectCoordinator()) return;
    if (!SendHello()) return;
    if (!RegisterLocalFiles()) return;

    // Main loop: show file list and accept number from stdin
    while (true) {
        std::vector<FileInfo> list;
        if (!RequestFileList(list)) {
            std::cerr << "[Peer] RequestFileList failed.\n";
            return;
        }
        PrintFileList(list);
        std::cout << "Enter number to download (0 to refresh): ";
        int choice = -1;
        if (!(std::cin >> choice)) return;
        if (choice == 0) continue;
        if (choice < 1 || choice >(int)list.size()) {
            std::cout << "Invalid number.\n";
            continue;
        }
        auto target = list[(size_t)choice - 1];
        // Skip if we already have the file locally (basic check)
        if (fs::exists(JoinPath(self_.folderPath, target.name))) {
            std::cout << "[Peer] Already have " << target.name << "\n";
            continue;
        }
        DownloadFile(target);
    }
}
