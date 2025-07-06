#include <iostream>
#include <string>
#include <vector>
#include <map>
#include <filesystem>
#include <thread>
#include <chrono>

#include "peer.h"

// Simulated Coordinator storage of files shared on the network
// filename -> metadata path
std::map<std::string, std::string> sharedFiles;

int main() {

    WSADATA wsaData;
    int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (result != 0) {
        std::cerr << "WSAStartup failed with error: " << result << "\n";
        return 1; // exit program
    }

    const std::string coordinatorIp = "127.0.0.1";
    const int coordinatorPort = 9000; // Not actually used for connections here

    bool firstSeederStarted = false;

    while (true) {
        std::cout << "\n--- P2P File Sharing Network ---\n";

        if (!firstSeederStarted) {
            std::cout << "No peers on the network yet.\n";
            std::cout << "You must share a file to start the network.\n";
            std::cout << "Enter full path to the file to share: ";
            std::string filePath;
            std::getline(std::cin, filePath);

            // Create Peer as Seeder (listening on port 10000)
            Peer seeder(coordinatorIp, coordinatorPort, "./downloads", 10000);

            if (!seeder.StartSeederMode(filePath)) {
                std::cerr << "Failed to start seeder mode.\n";
                return 1;
            }

            // Save metadata path associated with filename
            std::string metaPath = std::filesystem::path(filePath).replace_extension(".meta").string();
            std::string filename = std::filesystem::path(filePath).filename().string();
            sharedFiles[filename] = metaPath;

            std::cout << "File shared successfully and network started.\n";

            firstSeederStarted = true;
        }
        else {
            std::cout << "1. Share a file (Seeder)\n";
            std::cout << "2. Download a file (Leecher)\n";
            std::cout << "3. Exit\n";
            std::cout << "Enter your choice: ";
            std::string choiceStr;
            std::getline(std::cin, choiceStr);

            if (choiceStr == "1") {
                std::cout << "Enter full path to the file to share: ";
                std::string filePath;
                std::getline(std::cin, filePath);

                // Choose a random port for this seeder (simple example)
                static int nextSeederPort = 10001;

                Peer seeder(coordinatorIp, coordinatorPort, "./downloads", nextSeederPort++);
                if (!seeder.StartSeederMode(filePath)) {
                    std::cerr << "Failed to start seeder mode.\n";
                }
                else {
                    std::string filename = std::filesystem::path(filePath).filename().string();
                    std::string metaPath = std::filesystem::path(filePath).replace_extension(".meta").string();
                    sharedFiles[filename] = metaPath;
                    std::cout << "File shared successfully.\n";
                }
            }
            else if (choiceStr == "2") {
                if (sharedFiles.empty()) {
                    std::cout << "No files are currently shared on the network.\n";
                    continue;
                }

                std::cout << "Files available to download:\n";
                int idx = 1;
                std::vector<std::string> fileList;
                for (const auto& [name, _] : sharedFiles) {
                    std::cout << idx << ". " << name << "\n";
                    fileList.push_back(name);
                    ++idx;
                }

                std::cout << "Enter the number of the file you want to download: ";
                std::string input;
                std::getline(std::cin, input);
                int fileIndex = std::stoi(input);

                if (fileIndex < 1 || fileIndex >(int)fileList.size()) {
                    std::cout << "Invalid selection.\n";
                    continue;
                }

                std::string selectedFile = fileList[fileIndex - 1];
                std::string metaFile = sharedFiles[selectedFile];

                // Choose a random port for leecher
                static int nextLeecherPort = 20000;

                Peer leecher(coordinatorIp, coordinatorPort, "./downloads", nextLeecherPort++);
                if (!leecher.StartDownload(metaFile)) {
                    std::cerr << "Failed to download file.\n";
                }
            }
            else if (choiceStr == "3") {
                std::cout << "Exiting...\n";
                break;
            }
            else {
                std::cout << "Invalid option. Try again.\n";
            }
        }
    }

    // Sleep to let background threads finish before program exit
    std::this_thread::sleep_for(std::chrono::seconds(1));
    WSACleanup();
    return 0;
}