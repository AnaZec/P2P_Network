#include "socket_layer.h"
#include <iostream>

SocketLayer::SocketLayer() : initialized_(false) {}

SocketLayer::~SocketLayer() {
    if (initialized_) Cleanup();
}

bool SocketLayer::Initialize() {
    WSADATA wsaData;
    int res = WSAStartup(MAKEWORD(2, 2), &wsaData);
    initialized_ = (res == 0);
    if (!initialized_) {
        std::cerr << "[SocketLayer] WSAStartup failed with error: " << res << "\n";
    }
    return initialized_;
}

void SocketLayer::Cleanup() {
    WSACleanup();
    initialized_ = false;
}

int SocketLayer::CreateServerSocket(int port) {
    SOCKET listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenSock == INVALID_SOCKET) {
        std::cerr << "[SocketLayer] socket() failed with error: " << WSAGetLastError() << "\n";
        return -1;
    }

    sockaddr_in service;
    service.sin_family = AF_INET;
    service.sin_addr.s_addr = INADDR_ANY;
    service.sin_port = htons(port);

    // Allow reuse of address (optional, useful to avoid "address in use" errors)
    int opt = 1;
    setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));

    if (bind(listenSock, (sockaddr*)&service, sizeof(service)) == SOCKET_ERROR) {
        std::cerr << "[SocketLayer] bind() failed with error: " << WSAGetLastError() << "\n";
        closesocket(listenSock);
        return -1;
    }

    if (listen(listenSock, SOMAXCONN) == SOCKET_ERROR) {
        std::cerr << "[SocketLayer] listen() failed with error: " << WSAGetLastError() << "\n";
        closesocket(listenSock);
        return -1;
    }

    return (int)listenSock;
}

int SocketLayer::AcceptClient(int serverSocket) {
    SOCKET clientSock = accept((SOCKET)serverSocket, nullptr, nullptr);
    if (clientSock == INVALID_SOCKET) {
        std::cerr << "[SocketLayer] accept() failed with error: " << WSAGetLastError() << "\n";
        return -1;
    }
    return (int)clientSock;
}

int SocketLayer::ConnectToServer(const std::string& ip, int port) {
    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) {
        std::cerr << "[SocketLayer] socket() failed with error: " << WSAGetLastError() << "\n";
        return -1;
    }

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    int res = inet_pton(AF_INET, ip.c_str(), &serverAddr.sin_addr);
    if (res <= 0) {
        std::cerr << "[SocketLayer] inet_pton() failed with error.\n";
        closesocket(sock);
        return -1;
    }
    serverAddr.sin_port = htons(port);

    if (connect(sock, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        std::cerr << "[SocketLayer] connect() failed with error: " << WSAGetLastError() << "\n";
        closesocket(sock);
        return -1;
    }

    return (int)sock;
}

void SocketLayer::CloseSocket(int sock) {
    closesocket((SOCKET)sock);
}

bool SocketLayer::SendMessage(int sock, const std::string& message) {
    int totalSent = 0;
    int len = static_cast<int>(message.size());
    const char* data = message.c_str();

    while (totalSent < len) {
        int sent = send((SOCKET)sock, data + totalSent, len - totalSent, 0);
        if (sent == SOCKET_ERROR || sent == 0) {
            std::cerr << "[SocketLayer] send() failed or connection closed.\n";
            return false;
        }
        totalSent += sent;
    }
    return true;
}

std::string SocketLayer::ReceiveMessage(int sock) {
    constexpr int bufferSize = 1024;
    char buffer[bufferSize];
    int received = recv((SOCKET)sock, buffer, bufferSize - 1, 0);
    if (received <= 0) {
        // connection closed or error
        return "";
    }
    buffer[received] = '\0';
    return std::string(buffer);
}

bool SocketLayer::SendBinary(int sock, const std::vector<uint8_t>& data) {
    int totalSent = 0;
    int len = static_cast<int>(data.size());
    const char* ptr = reinterpret_cast<const char*>(data.data());

    while (totalSent < len) {
        int sent = send((SOCKET)sock, ptr + totalSent, len - totalSent, 0);
        if (sent == SOCKET_ERROR || sent == 0) {
            std::cerr << "[SocketLayer] send() failed during binary send.\n";
            return false;
        }
        totalSent += sent;
    }
    return true;
}

bool SocketLayer::ReceiveBinary(int sock, std::vector<uint8_t>& data) {
    constexpr int bufferSize = 4096;
    char buffer[bufferSize];
    int received = recv((SOCKET)sock, buffer, bufferSize, 0);
    if (received <= 0) {
        // error or connection closed
        return false;
    }
    data.assign(buffer, buffer + received);
    return true;
}