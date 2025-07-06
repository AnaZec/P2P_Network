#include "segment_manager.h"
#include "config.h"

#include <fstream>
#include <iostream>
#include <filesystem>

namespace fs = std::filesystem;

bool SegmentManager::SegmentFile(const std::string& filepath) {
    std::ifstream file(filepath, std::ios::binary | std::ios::ate);
    if (!file) {
        std::cerr << "[SegmentManager] Failed to open file for segmentation: " << filepath << "\n";
        return false;
    }

    std::streamsize size = file.tellg();
    if (size <= 0) {
        std::cerr << "[SegmentManager] File is empty or invalid size: " << filepath << "\n";
        return false;
    }
    file.seekg(0, std::ios::beg);

    fileMeta_.filename = fs::path(filepath).filename().string();
    fileMeta_.fileSize = static_cast<uint32_t>(size);
    fileMeta_.segmentCount = (fileMeta_.fileSize + Config::SEGMENT_SIZE - 1) / Config::SEGMENT_SIZE;
    fileMeta_.segments.clear();
    segmentData_.clear();

    for (uint32_t i = 0; i < fileMeta_.segmentCount; ++i) {
        size_t segSize = Config::SEGMENT_SIZE;
        if (i == fileMeta_.segmentCount - 1) {
            segSize = fileMeta_.fileSize - i * Config::SEGMENT_SIZE;
        }

        std::vector<uint8_t> buffer(segSize);
        if (!file.read(reinterpret_cast<char*>(buffer.data()), segSize)) {
            std::cerr << "[SegmentManager] Failed to read segment " << i << "\n";
            return false;
        }

        uint32_t checksum = CalculateChecksum(buffer);

        SegmentInfo segInfo{ i, checksum, static_cast<uint32_t>(segSize) };
        fileMeta_.segments.push_back(segInfo);
        segmentData_[i] = std::move(buffer);
    }

    std::cout << "[SegmentManager] Segmentation complete. " << fileMeta_.segmentCount << " segments created.\n";
    return true;
}

bool SegmentManager::ReassembleFile(const std::string& outputFilepath) {
    std::ofstream outFile(outputFilepath, std::ios::binary);
    if (!outFile) {
        std::cerr << "[SegmentManager] Failed to open output file for reassembly: " << outputFilepath << "\n";
        return false;
    }

    for (uint32_t i = 0; i < fileMeta_.segmentCount; ++i) {
        auto it = segmentData_.find(i);
        if (it == segmentData_.end()) {
            std::cerr << "[SegmentManager] Missing segment " << i << " for reassembly.\n";
            return false;
        }

        outFile.write(reinterpret_cast<const char*>(it->second.data()), it->second.size());
        if (!outFile) {
            std::cerr << "[SegmentManager] Failed to write segment " << i << " during reassembly.\n";
            return false;
        }
    }

    std::cout << "[SegmentManager] File reassembled successfully: " << outputFilepath << "\n";
    return true;
}

bool SegmentManager::SaveMetaFile(const std::string& metaFilepath) const {
    std::ofstream metaFile(metaFilepath);
    if (!metaFile) {
        std::cerr << "[SegmentManager] Failed to open meta file for writing: " << metaFilepath << "\n";
        return false;
    }

    metaFile << fileMeta_.filename << "\n";
    metaFile << fileMeta_.fileSize << "\n";
    metaFile << fileMeta_.segmentCount << "\n";

    for (const auto& seg : fileMeta_.segments) {
        metaFile << seg.index << " " << seg.checksum << " " << seg.size << "\n";
    }

    std::cout << "[SegmentManager] Meta file saved: " << metaFilepath << "\n";
    return true;
}

bool SegmentManager::LoadMetaFile(const std::string& metaFilepath) {
    std::ifstream metaFile(metaFilepath);
    if (!metaFile) {
        std::cerr << "[SegmentManager] Failed to open meta file for reading: " << metaFilepath << "\n";
        return false;
    }

    FileMeta meta;
    meta.segments.clear();

    metaFile >> meta.filename;
    metaFile >> meta.fileSize;
    metaFile >> meta.segmentCount;

    for (uint32_t i = 0; i < meta.segmentCount; ++i) {
        SegmentInfo seg;
        metaFile >> seg.index >> seg.checksum >> seg.size;
        meta.segments.push_back(seg);
    }

    if (!metaFile) {
        std::cerr << "[SegmentManager] Error reading meta file: " << metaFilepath << "\n";
        return false;
    }

    fileMeta_ = std::move(meta);
    segmentData_.clear();

    std::cout << "[SegmentManager] Meta file loaded: " << metaFilepath << "\n";
    return true;
}

bool SegmentManager::GetSegmentData(uint32_t segmentId, std::vector<uint8_t>& data) const {
    auto it = segmentData_.find(segmentId);
    if (it == segmentData_.end()) {
        std::cerr << "[SegmentManager] Segment " << segmentId << " not found.\n";
        return false;
    }
    data = it->second;
    return true;
}

bool SegmentManager::SaveSegmentData(uint32_t segmentId, const std::vector<uint8_t>& data) {
    // Optionally: check checksum with fileMeta_ here

    segmentData_[segmentId] = data;
    std::cout << "[SegmentManager] Saved segment " << segmentId << "\n";
    return true;
}

uint32_t SegmentManager::CalculateChecksum(const std::vector<uint8_t>& data) const {
    // Simple checksum: sum of bytes mod 2^32
    uint32_t sum = 0;
    for (uint8_t b : data) {
        sum += b;
    }
    return sum;
}