#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <unordered_map>

struct SegmentInfo {
    uint32_t index;
    uint32_t checksum;
    uint32_t size;
};

struct FileMeta {
    std::string filename;
    uint32_t fileSize;
    uint32_t segmentCount;
    std::vector<SegmentInfo> segments;
};

class SegmentManager {
public:
    SegmentManager() = default;

    // Splits input file into segments of fixed size (Config::SEGMENT_SIZE)
    bool SegmentFile(const std::string& filepath);

    // Reassembles all segments into one output file
    bool ReassembleFile(const std::string& outputFilepath);

    // Save .meta file describing segments (checksum, sizes, count)
    bool SaveMetaFile(const std::string& metaFilepath) const;

    // Load .meta file to restore segment metadata
    bool LoadMetaFile(const std::string& metaFilepath);

    // Retrieve segment data into vector (for sending to peers)
    bool GetSegmentData(uint32_t segmentId, std::vector<uint8_t>& data) const;

    // Save segment data received from peer
    bool SaveSegmentData(uint32_t segmentId, const std::vector<uint8_t>& data);

    // Accessor for metadata
    const FileMeta& GetFileMeta() const { return fileMeta_; }

private:
    FileMeta fileMeta_;
    std::unordered_map<uint32_t, std::vector<uint8_t>> segmentData_; // In-memory cache

    uint32_t CalculateChecksum(const std::vector<uint8_t>& data) const;
};