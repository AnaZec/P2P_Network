#pragma once

#include <string>

namespace Config {

    // Network settings
    constexpr int SERVER_PORT = 9000;              // Coordinator server listening port
    constexpr int PEER_BASE_PORT = 10000;          // Base port for peers; each peer increments this
    constexpr const char* SERVER_IP = "127.0.0.1"; // Localhost for testing

    // File segment size
    constexpr uint32_t SEGMENT_SIZE = 16 * 1024;   // 16 KB

    // Other config parameters
    constexpr int MAX_BACKLOG = 5;                  // For listen()
    constexpr int MAX_CONNECTIONS = 10;             // Max peers connected at once

    // Timeouts (in milliseconds)
    constexpr int CONNECTION_TIMEOUT_MS = 5000;
    constexpr int RECEIVE_TIMEOUT_MS = 3000;

    // Paths (example, adjust to your needs)
    const std::string META_FILE_EXTENSION = ".meta";
    const std::string SEGMENTS_FOLDER = "Segments/";

}