#pragma once
#define _WINSOCK_DEPRECATED_NO_WARNINGS

#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "Ws2_32.lib")

#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <thread>
#include <atomic>
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include <cstdint>
#include <chrono>
#include <condition_variable>

namespace fs = std::filesystem;

// -------------------- constants --------------------
constexpr size_t SEGMENT_SIZE = 16 * 1024; // 16KB
constexpr int    RECV_LINE_MAX = 64 * 1024;

// -------------------- data models --------------------
struct PeerInfo {
    std::string name;
    std::string ip;
    int port = 0;
    std::string folderPath;
};

struct SegmentInfo {
    int index = 0;
    std::string checksum; // CRC32 hex
};

struct FileInfo {
    std::string name;
    uint64_t size = 0;
    int numSegments = 0;
    std::vector<std::string> checksums; // size == numSegments
};

// -------------------- utilities --------------------
bool WinsockInit();
void WinsockCleanup();

SOCKET CreateTcpListener(uint16_t port);
SOCKET ConnectTcp(const std::string& ip, uint16_t port);

// line protocol helpers
bool SendAll(SOCKET s, const char* buf, int len);
bool RecvAll(SOCKET s, char* buf, int len);
bool SendLine(SOCKET s, const std::string& line);         // appends '\n'
bool RecvLine(SOCKET s, std::string& out, int maxLen = RECV_LINE_MAX); // strips trailing \r?\n

// CRC32
uint32_t crc32_update(uint32_t crc, const uint8_t* data, size_t len);
std::string crc32_hex(const std::vector<char>& buf);

// file helpers
bool ReadFileSegment(const fs::path& p, int index, std::vector<char>& outSegment, uint64_t& fileSize);
bool WriteFileSegment(const fs::path& p, int index, const std::vector<char>& seg, uint64_t totalSize);
std::string ToLower(std::string s);

// simple split
std::vector<std::string> Split(const std::string& s, char delim);

// path safe join (Windows)
inline fs::path JoinPath(const std::string& a, const std::string& b) { return fs::path(a) / fs::path(b); }

// trim
void TrimCRLF(std::string& s);

// manifest persistence (coordinator side)
struct Manifest {
    // filename -> FileInfo (checksums authoritative here)
    std::unordered_map<std::string, FileInfo> files;

    // "filename:index" -> set of peers that own it (by name)
    std::unordered_map<std::string, std::unordered_set<std::string>> owners;

    void Save(const fs::path& file);
    void Load(const fs::path& file);
};

// key helper
inline std::string KeyFI(const std::string& file, int index) {
    return file + ":" + std::to_string(index);
}
