#include "Coordinator.h"
#include "Peer.h"

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cout << "Usage:\n";
        std::cout << "  Coordinator: P2P-Filesharing.exe coordinator <port>\n";
        std::cout << "  Peer:        P2P-Filesharing.exe peer <coord_ip> <coord_port> <peer_name> <folder> <listen_port>\n";
        return 0;
    }
    std::string mode = argv[1];

    if (mode == "coordinator") {
        if (argc < 3) { std::cerr << "Missing port\n"; return 1; }
        int port = std::stoi(argv[2]);
        Coordinator c(port);
        c.Start(); // blocking
    }
    else if (mode == "peer") {
        if (argc < 7) {
            std::cerr << "Peer args: peer <coord_ip> <coord_port> <peer_name> <folder> <listen_port>\n";
            return 1;
        }
        std::string cip = argv[2];
        int cport = std::stoi(argv[3]);
        std::string name = argv[4];
        std::string folder = argv[5];
        int listenPort = std::stoi(argv[6]);

        Peer p(cip, cport, name, folder, listenPort);
        p.Run();
    }
    else {
        std::cerr << "Unknown mode: " << mode << "\n";
        return 1;
    }
    return 0;
}
