#include "peer.h"
#include <iostream>

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cout << "Usage: Peer.exe <coordinator_ip> <coordinator_port> <peer_id>\n";
        return 1;
    }

    std::string ip = argv[1];
    int port = std::stoi(argv[2]);
    std::string id = (argc >= 4) ? argv[3] : "peer1";

    Peer peer(ip, port, id);
    if (!peer.init()) return 1;
    peer.start();

    return 0;
}
