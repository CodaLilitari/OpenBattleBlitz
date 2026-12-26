#include "rifx.hpp"
#include "zip_reader.hpp"

#include <cstdio>
#include <cstring>

namespace bb {
namespace {

constexpr const char* kGuidZlib = "ac99e904-0070-0b36-0000-080007377a34";

std::string guidString(const uint8_t* b) {
    uint32_t d1 = uint32_t(b[0]) | (uint32_t(b[1]) << 8) | (uint32_t(b[2]) << 16) | (uint32_t(b[3]) << 24);
    uint16_t d2 = uint16_t(b[4]) | (uint16_t(b[5]) << 8);
    uint16_t d3 = uint16_t(b[6]) | (uint16_t(b[7]) << 8);
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  d1, d2, d3, b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return std::string(buf);
}

} // namespace

uint16_t ByteReader::u16() {
    if (pos + 2 > size) {
        pos = size;
        return 0;
    }
    uint16_t v = littleEndian ? static_cast<uint16_t>(data[pos] | (uint16_t(data[pos + 1]) << 8))
                              : static_cast<uint16_t>((uint16_t(data[pos]) << 8) | data[pos + 1]);
    pos += 2;
    return v;
}

uint32_t ByteReader::u32() {
    if (pos + 4 > size) {
        pos = size;
        return 0;
    }
    uint32_t v = littleEndian
        ? (uint32_t(data[pos]) | (uint32_t(data[pos + 1]) << 8) |
           (uint32_t(data[pos + 2]) << 16) | (uint32_t(data[pos + 3]) << 24))
        : ((uint32_t(data[pos]) << 24) | (uint32_t(data[pos + 1]) << 16) |
           (uint32_t(data[pos + 2]) << 8) | uint32_t(data[pos + 3]));
    pos += 4;
    return v;
}

uint32_t ByteReader::varint() {
    uint32_t v = 0;
    while (pos < size) {
        uint8_t b = data[pos++];
        v = (v << 7) | (b & 0x7Fu);
        if ((b & 0x80u) == 0) break;
    }
    return v;
}

std::string ByteReader::fourcc() {
    if (pos + 4 > size) {
        pos = size;
        return "";
    }
    char c[4];
    if (littleEndian) {
        c[0] = static_cast<char>(data[pos + 3]);
        c[1] = static_cast<char>(data[pos + 2]);
        c[2] = static_cast<char>(data[pos + 1]);
        c[3] = static_cast<char>(data[pos + 0]);
    } else {
        c[0] = static_cast<char>(data[pos + 0]);
        c[1] = static_cast<char>(data[pos + 1]);
        c[2] = static_cast<char>(data[pos + 2]);
        c[3] = static_cast<char>(data[pos + 3]);
    }
    pos += 4;
    return std::string(c, 4);
}

std::vector<uint8_t> ByteReader::bytes(size_t n) {
    size_t avail = remaining();
    if (n > avail) n = avail;
    std::vector<uint8_t> out(data + pos, data + pos + n);
    pos += n;
    return out;
}

bool DirectorFile::open(const std::vector<uint8_t>& fileBytes, std::string& error) {
    rawData_ = fileBytes;
    resources_.clear();
    byTag_.clear();
    cache_.clear();
    compTypes_.clear();

    if (rawData_.size() < 12) {
        error = "Director file too small";
        return false;
    }
    std::string head(reinterpret_cast<const char*>(rawData_.data()), 4);
    if (head != "RIFX" && head != "XFIR") {
        error = "Not a RIFX/XFIR Director file: " + head;
        return false;
    }
    littleEndian = (head == "XFIR");
    ByteReader r(rawData_.data(), rawData_.size(), littleEndian, 4);
    (void)r.u32(); // file length
    codec = r.fourcc();
    if (codec == "FGDM" || codec == "FGDC") {
        isAfterburner_ = true;
        return openAfterburner(r, codec, error);
    }
    isAfterburner_ = false;
    return openRifx(r, codec, error);
}

bool DirectorFile::openAfterburner(ByteReader& r, const std::string& /*codecName*/, std::string& error) {
    // Fver
    if (r.fourcc() != "Fver") {
        error = "Afterburner missing Fver";
        return false;
    }
    uint32_t fverLen = r.varint();
    size_t fverStart = r.pos;
    uint32_t fverVersion = r.varint();
    if (fverVersion >= 0x401u) {
        (void)r.varint();
        directorVersion = static_cast<int>(r.varint());
    }
    r.pos = fverStart + fverLen;

    // Fcdr
    if (r.fourcc() != "Fcdr") {
        error = "Afterburner missing Fcdr";
        return false;
    }
    uint32_t fcdrLen = r.varint();
    if (r.pos + fcdrLen > r.size) {
        error = "Afterburner truncated Fcdr";
        return false;
    }
    std::vector<uint8_t> fcdrRaw;
    if (!inflateZlib(r.data + r.pos, fcdrLen, fcdrRaw)) {
        error = "Afterburner Fcdr inflate failed";
        return false;
    }
    r.pos += fcdrLen;
    {
        ByteReader fr(fcdrRaw.data(), fcdrRaw.size(), littleEndian);
        uint16_t typeCount = fr.u16();
        for (uint16_t i = 0; i < typeCount && fr.remaining() >= 16; ++i) {
            compTypes_.push_back(guidString(fr.data + fr.pos));
            fr.pos += 16;
        }
    }

    // ABMP
    if (r.fourcc() != "ABMP") {
        error = "Afterburner missing ABMP";
        return false;
    }
    uint32_t abmpLen = r.varint();
    size_t abmpEnd = r.pos + abmpLen;
    if (abmpEnd > r.size) {
        error = "Afterburner truncated ABMP";
        return false;
    }
    (void)r.varint(); // compression type
    (void)r.varint(); // uncompressed length
    std::vector<uint8_t> abmpRaw;
    if (!inflateZlib(r.data + r.pos, abmpEnd - r.pos, abmpRaw)) {
        error = "Afterburner ABMP inflate failed";
        return false;
    }
    r.pos = abmpEnd;
    {
        ByteReader ar(abmpRaw.data(), abmpRaw.size(), littleEndian);
        (void)ar.varint();
        (void)ar.varint();
        uint32_t resCount = ar.varint();
        for (uint32_t i = 0; i < resCount && !ar.eof(); ++i) {
            ResInfo info;
            info.id = static_cast<int>(ar.varint());
            uint32_t offRaw = ar.varint();
            info.offset = (offRaw >= 0x80000000u) ? (int64_t(offRaw) - 0x100000000ll) : int64_t(offRaw);
            info.compSize = ar.varint();
            info.uncompSize = ar.varint();
            info.compIndex = ar.varint();
            info.tag = ar.fourcc();
            resources_[info.id] = info;
        }
    }

    // FGEI + Initial Load Segment (resource id 2)
    if (r.fourcc() != "FGEI") {
        error = "Afterburner missing FGEI";
        return false;
    }
    (void)r.varint();
    bodyStart_ = r.pos;

    auto ilsIt = resources_.find(2);
    if (ilsIt != resources_.end() && ilsIt->second.offset >= 0) {
        size_t off = bodyStart_ + static_cast<size_t>(ilsIt->second.offset);
        if (off + ilsIt->second.compSize <= rawData_.size()) {
            std::vector<uint8_t> ilsRaw;
            if (inflateZlib(rawData_.data() + off, ilsIt->second.compSize, ilsRaw)) {
                ByteReader ir(ilsRaw.data(), ilsRaw.size(), littleEndian);
                while (!ir.eof()) {
                    int id = static_cast<int>(ir.varint());
                    auto rit = resources_.find(id);
                    if (rit == resources_.end()) break;
                    cache_[id] = ir.bytes(rit->second.uncompSize);
                }
            }
        }
    }

    for (const auto& [id, info] : resources_) {
        byTag_[info.tag].push_back(id);
    }
    return true;
}

bool DirectorFile::openRifx(ByteReader& r, const std::string& /*codecName*/, std::string& error) {
    if (r.fourcc() != "imap") {
        error = "RIFX missing imap";
        return false;
    }
    (void)r.u32();
    (void)r.u32();
    uint32_t mmapOffset = r.u32();
    if (mmapOffset + 24 > rawData_.size()) {
        error = "RIFX mmap offset out of range";
        return false;
    }
    r.pos = mmapOffset;
    if (r.fourcc() != "mmap") {
        error = "RIFX missing mmap";
        return false;
    }
    (void)r.u32();
    uint16_t headerLen = r.u16();
    uint16_t entryLen = r.u16();
    (void)r.u32(); // max
    uint32_t used = r.u32();
    size_t entriesStart = mmapOffset + 8 + headerLen;

    for (uint32_t i = 0; i < used; ++i) {
        r.pos = entriesStart + size_t(i) * entryLen;
        if (r.pos + 12 > rawData_.size()) break;
        std::string tag = r.fourcc();
        uint32_t len = r.u32();
        uint32_t off = r.u32();
        if (tag == "free" || tag == "junk") continue;
        ResInfo info;
        info.id = static_cast<int>(i);
        info.offset = off;
        info.compSize = len;
        info.uncompSize = len;
        info.tag = tag;
        resources_[info.id] = info;
        byTag_[tag].push_back(info.id);
    }

    auto ids = idsWithTag("VWCF");
    if (ids.empty()) ids = idsWithTag("DRCF");
    if (!ids.empty()) {
        const auto* cfg = chunk(ids[0]);
        if (cfg && cfg->size() >= 38) {
            directorVersion = beU16(cfg->data(), 36);
        }
    }
    return true;
}

std::string DirectorFile::chunkTag(int id) const {
    auto it = resources_.find(id);
    return it != resources_.end() ? it->second.tag : "";
}

std::vector<int> DirectorFile::idsWithTag(const std::string& tag) const {
    auto it = byTag_.find(tag);
    return it != byTag_.end() ? it->second : std::vector<int>{};
}

const std::vector<uint8_t>* DirectorFile::chunk(int id) {
    auto cit = cache_.find(id);
    if (cit != cache_.end()) return &cit->second;

    auto rit = resources_.find(id);
    if (rit == resources_.end() || rit->second.offset < 0) return nullptr;
    const ResInfo& info = rit->second;

    if (!isAfterburner_) {
        size_t off = static_cast<size_t>(info.offset) + 8;
        if (off + info.compSize > rawData_.size()) return nullptr;
        auto& dst = cache_[id];
        dst.assign(rawData_.data() + off, rawData_.data() + off + info.compSize);
        return &dst;
    }

    size_t off = bodyStart_ + static_cast<size_t>(info.offset);
    if (off + info.compSize > rawData_.size()) return nullptr;
    bool isZlib = (info.compIndex < compTypes_.size() && compTypes_[info.compIndex] == kGuidZlib && info.compSize > 0);
    auto& dst = cache_[id];
    if (isZlib) {
        if (!inflateZlib(rawData_.data() + off, info.compSize, dst)) {
            dst.assign(rawData_.data() + off, rawData_.data() + off + info.compSize);
        }
    } else {
        dst.assign(rawData_.data() + off, rawData_.data() + off + info.compSize);
    }
    return &dst;
}

} // namespace bb
