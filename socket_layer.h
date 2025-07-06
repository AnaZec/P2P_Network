#pragma once

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <string>
#include <vector>

#pragma comment(lib, "Ws2_32.lib")

class SocketLayer {
public:
    SocketLayer();
    ~SocketLayer();

    // Pokrece WinSock
    bool Initialize();

    // Cisti WinSock
    void Cleanup();

    // Kreira TCP server socket na zadatom portu
    int CreateServerSocket(int port);

    // Prihvata konekciju klijenta na server socket
    int AcceptClient(int serverSocket);

    // Povezuje se na server na zadatoj IP adresi i portu
    int ConnectToServer(const std::string& ip, int port);

    // Zatvara socket
    void CloseSocket(int sock);

    // Salje tekstualnu poruku (string)
    bool SendMessage(int sock, const std::string& message);

    // Prima tekstualnu poruku (string)
    std::string ReceiveMessage(int sock);

    // Salje binarne podatke
    bool SendBinary(int sock, const std::vector<uint8_t>& data);

    // Prima binarne podatke
    bool ReceiveBinary(int sock, std::vector<uint8_t>& data);

private:
    bool initialized_;
};