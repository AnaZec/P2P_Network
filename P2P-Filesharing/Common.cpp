#include "Common.h"

bool WinsockInit() {
    WSADATA wsa;
    return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
}
void WinsockCleanup() { WSACleanup(); }

SOCKET CreateTcpListener(uint16_t port) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return INVALID_SOCKET;
    sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_addr.s_addr = INADDR_ANY; addr.sin_port = htons(port);
    int yes = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (char*)&yes, sizeof(yes));
    if (bind(s, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) { closesocket(s); return INVALID_SOCKET; }
    if (listen(s, SOMAXCONN) == SOCKET_ERROR) { closesocket(s); return INVALID_SOCKET; }
    return s;
}

SOCKET ConnectTcp(const std::string& ip, uint16_t port) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return INVALID_SOCKET;
    sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) { closesocket(s); return INVALID_SOCKET; }
    if (connect(s, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) { closesocket(s); return INVALID_SOCKET; }
    return s;
}

bool SendAll(SOCKET s, const char* buf, int len) {
    int sent = 0;
    while (sent < len) {
        int n = send(s, buf + sent, len - sent, 0);
        if (n <= 0) return false;
        sent += n;
    }
    return true;
}
bool RecvAll(SOCKET s, char* buf, int len) {
    int recvd = 0;
    while (recvd < len) {
        int n = recv(s, buf + recvd, len - recvd, 0);
        if (n <= 0) return false;
        recvd += n;
    }
    return true;
}

bool SendLine(SOCKET s, const std::string& line) {
    std::string l = line;
    if (l.empty() || l.back() != '\n') l.push_back('\n');
    return SendAll(s, l.c_str(), (int)l.size());
}

bool RecvLine(SOCKET s, std::string& out, int maxLen) {
    out.clear(); out.reserve(256);
    char c;
    int count = 0;
    while (count < maxLen) {
        int n = recv(s, &c, 1, 0);
        if (n <= 0) return false;
        ++count;
        if (c == '\n') break;
        out.push_back(c);
    }
    TrimCRLF(out);
    return true;
}

static uint32_t crc_table[256];
static bool crc_init = false;

static void crc32_init_table() {
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int j = 0; j < 8; ++j)
            c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        crc_table[i] = c;
    }
    crc_init = true;
}

uint32_t crc32_update(uint32_t crc, const uint8_t* data, size_t len) {
    if (!crc_init) crc32_init_table();
    crc ^= 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i)
        crc = crc_table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

std::string crc32_hex(const std::vector<char>& buf) {
    uint32_t c = crc32_update(0, reinterpret_cast<const uint8_t*>(buf.data()), buf.size());
    std::ostringstream oss; oss << std::hex << std::nouppercase;
    oss.width(8); oss.fill('0'); oss << std::right << std::hex << std::uppercase << c;
    std::string s = oss.str();
    for (auto& ch : s) ch = (char)std::toupper(ch);
    return s;
}

bool ReadFileSegment(const fs::path& p, int index, std::vector<char>& outSegment, uint64_t& fileSize) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) return false;
    fileSize = (uint64_t)f.tellg();
    uint64_t offset = (uint64_t)index * SEGMENT_SIZE;
    if (offset >= fileSize) return false;
    size_t toRead = (size_t)std::min<uint64_t>(SEGMENT_SIZE, fileSize - offset);
    outSegment.resize(toRead);
    f.seekg(offset, std::ios::beg);
    f.read(outSegment.data(), toRead);
    return (size_t)f.gcount() == toRead;
}

bool WriteFileSegment(const fs::path& p, int index, const std::vector<char>& seg, uint64_t totalSize) {
    fs::create_directories(p.parent_path());
    std::fstream f(p, std::ios::in | std::ios::out | std::ios::binary);
    if (!f) {
        f.open(p, std::ios::out | std::ios::binary);
        f.close();
        f.open(p, std::ios::in | std::ios::out | std::ios::binary);
        if (!f) return false;
    }
    uint64_t offset = (uint64_t)index * SEGMENT_SIZE;
    f.seekp(offset, std::ios::beg);
    f.write(seg.data(), (std::streamsize)seg.size());
    // ensure length if last segment
    if (offset + seg.size() > totalSize) totalSize = offset + seg.size();
    f.flush();
    return true;
}

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

std::vector<std::string> Split(const std::string& s, char delim) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, delim)) out.push_back(item);
    return out;
}

void TrimCRLF(std::string& s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) s.pop_back();
}

void Manifest::Save(const fs::path& file) {
    std::ofstream out(file, std::ios::binary);
    if (!out) return;
    // Format:
    // FILE|<name>|<size>|<numSegments>
    // CHK|<name>|<index>|<crc32>
    // OWN|<name>|<index>|<peerName>
    for (const auto& [name, fi] : files) {
        out << "FILE|" << name << "|" << fi.size << "|" << fi.numSegments << "\n";
        for (int i = 0; i < fi.numSegments; ++i) {
            out << "CHK|" << name << "|" << i << "|" << fi.checksums[i] << "\n";
        }
    }
    for (const auto& [k, ownersSet] : owners) {
        auto parts = Split(k, ':');
        if (parts.size() != 2) continue;
        for (const auto& owner : ownersSet) {
            out << "OWN|" << parts[0] << "|" << parts[1] << "|" << owner << "\n";
        }
    }
}

void Manifest::Load(const fs::path& file) {
    files.clear(); owners.clear();
    std::ifstream in(file, std::ios::binary);
    if (!in) return;
    std::string line;
    while (std::getline(in, line)) {
        TrimCRLF(line);
        auto parts = Split(line, '|');
        if (parts.size() < 1) continue;
        if (parts[0] == "FILE" && parts.size() == 4) {
            FileInfo fi;
            fi.name = parts[1];
            fi.size = std::stoull(parts[2]);
            fi.numSegments = std::stoi(parts[3]);
            fi.checksums.assign(fi.numSegments, "");
            files[fi.name] = fi;
        }
        else if (parts[0] == "CHK" && parts.size() == 4) {
            auto& fi = files[parts[1]];
            int idx = std::stoi(parts[2]);
            if (idx >= 0) {
                if (fi.checksums.size() <= (size_t)idx) fi.checksums.resize((size_t)idx + 1);
                fi.checksums[idx] = parts[3];
            }
        }
        else if (parts[0] == "OWN" && parts.size() == 4) {
            std::string key = KeyFI(parts[1], std::stoi(parts[2]));
            owners[key].insert(parts[3]);
        }
    }
}
