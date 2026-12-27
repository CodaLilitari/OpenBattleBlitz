#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace bb {

struct ByteReader {
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t pos = 0;
    bool littleEndian = false;

    ByteReader(const uint8_t* d, size_t s, bool le, size_t start = 0)
        : data(d), size(s), pos(start), littleEndian(le) {}

    bool eof() const { return pos >= size; }
    size_t remaining() const { return pos < size ? size - pos : 0; }

    uint8_t u8() { return pos < size ? data[pos++] : 0; }
    uint16_t u16();
    int16_t i16() { return static_cast<int16_t>(u16()); }
    uint32_t u32();
    int32_t i32() { return static_cast<int32_t>(u32()); }
    uint32_t varint();
    std::string fourcc();
    std::vector<uint8_t> bytes(size_t n);
};

inline uint16_t beU16(const uint8_t* d, size_t o) {
    return static_cast<uint16_t>((uint16_t(d[o]) << 8) | d[o + 1]);
}
inline int16_t beI16(const uint8_t* d, size_t o) {
    return static_cast<int16_t>(beU16(d, o));
}
inline uint32_t beU32(const uint8_t* d, size_t o) {
    return (uint32_t(d[o]) << 24) | (uint32_t(d[o + 1]) << 16) | (uint32_t(d[o + 2]) << 8) | d[o + 3];
}
inline int32_t beI32(const uint8_t* d, size_t o) {
    return static_cast<int32_t>(beU32(d, o));
}

class DirectorFile {
public:
    bool littleEndian = false;
    std::string codec;
    int directorVersion = 0;

    bool open(const std::vector<uint8_t>& fileBytes, std::string& error);

    std::vector<int> chunkIds() const {
        std::vector<int> ids;
        ids.reserve(resources_.size());
        for (const auto& entry : resources_) ids.push_back(entry.first);
        return ids;
    }
    std::string chunkTag(int id) const;
    const std::vector<uint8_t>* chunk(int id);
    std::vector<int> idsWithTag(const std::string& tag) const;

private:
    struct ResInfo {
        int id = 0;
        int64_t offset = -1;
        uint32_t compSize = 0;
        uint32_t uncompSize = 0;
        uint32_t compIndex = 0;
        std::string tag;
    };

    bool openAfterburner(ByteReader& r, const std::string& codecName, std::string& error);
    bool openRifx(ByteReader& r, const std::string& codecName, std::string& error);

    std::vector<uint8_t> rawData_;
    size_t bodyStart_ = 0;
    bool isAfterburner_ = false;
    std::vector<std::string> compTypes_;
    std::map<int, ResInfo> resources_;
    std::unordered_map<std::string, std::vector<int>> byTag_;
    std::unordered_map<int, std::vector<uint8_t>> cache_;
};

} // namespace bb
