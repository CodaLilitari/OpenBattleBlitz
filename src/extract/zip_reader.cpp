#include "zip_reader.hpp"
#include "paths.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "../third_party/stb_image.h"

namespace bb {
namespace {

// Keep a mistaken file selection bounded. The supported set is under 8 MiB.
constexpr size_t maxArchive = 512 * 1024 * 1024;
constexpr size_t maxData = 128 * 1024 * 1024;

inline uint16_t rdU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (uint16_t(p[1]) << 8));
}

inline uint32_t rdU32LE(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

// The archived English web movie and the repackaged game.dcr have the
// same bytes. Canonicalize before duplicate checks and content identity.
std::string packageName(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (s == "battleblitz.dcr") return "game.dcr";
    return s;
}

std::string baseNameLower(const std::string& name) {
    size_t pos = name.find_last_of("/\\");
    std::string base = (pos == std::string::npos) ? name : name.substr(pos + 1);
    return packageName(base);
}

bool wantFile(const std::string& lowerBase) {
    if (lowerBase == "game.dcr" || lowerBase == "dirapi.dll") return true;
    if (lowerBase.size() > 9 && lowerBase.rfind("char_", 0) == 0 &&
        lowerBase.compare(lowerBase.size() - 4, 4, ".cct") == 0) {
        return true;
    }
    return false;
}

inline uint32_t rotl32(uint32_t v, int bits) {
    return (v << bits) | (v >> (32 - bits));
}

} // namespace

std::string computeSha1Hex(const uint8_t* data, size_t size) {
    uint32_t h0 = 0x67452301u;
    uint32_t h1 = 0xEFCDAB89u;
    uint32_t h2 = 0x98BADCFEu;
    uint32_t h3 = 0x10325476u;
    uint32_t h4 = 0xC3D2E1F0u;

    uint64_t bitLen = uint64_t(size) * 8ull;
    size_t totalBlocks = (size + 9 + 63) / 64;
    uint8_t block[64];

    for (size_t blk = 0; blk < totalBlocks; ++blk) {
        size_t off = blk * 64;
        std::memset(block, 0, 64);
        if (off < size) {
            size_t avail = std::min<size_t>(64, size - off);
            std::memcpy(block, data + off, avail);
            if (avail < 64) {
                block[avail] = 0x80;
            }
        } else if (off == size) {
            block[0] = 0x80;
        }
        if (blk + 1 == totalBlocks) {
            for (int i = 0; i < 8; ++i) {
                block[56 + i] = static_cast<uint8_t>((bitLen >> (56 - i * 8)) & 0xFFu);
            }
        }

        uint32_t w[80];
        for (int i = 0; i < 16; ++i) {
            w[i] = (uint32_t(block[i * 4]) << 24) | (uint32_t(block[i * 4 + 1]) << 16) |
                   (uint32_t(block[i * 4 + 2]) << 8) | uint32_t(block[i * 4 + 3]);
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999u;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1u;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCu;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6u;
            }
            uint32_t temp = rotl32(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rotl32(b, 30);
            b = a;
            a = temp;
        }
        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
    }

    char hex[41];
    std::snprintf(hex, sizeof(hex), "%08x%08x%08x%08x%08x", h0, h1, h2, h3, h4);
    return std::string(hex);
}

bool inflateRaw(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& out) {
    int outLen = 0;
    char* dec = stbi_zlib_decode_noheader_malloc(reinterpret_cast<const char*>(src),
                                                 static_cast<int>(srcLen), &outLen);
    if (!dec || outLen < 0) return false;
    out.assign(reinterpret_cast<uint8_t*>(dec), reinterpret_cast<uint8_t*>(dec) + outLen);
    std::free(dec);
    return true;
}

bool inflateZlib(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& out) {
    int outLen = 0;
    char* dec = stbi_zlib_decode_malloc(reinterpret_cast<const char*>(src),
                                        static_cast<int>(srcLen), &outLen);
    if (dec && outLen >= 0) {
        out.assign(reinterpret_cast<uint8_t*>(dec), reinterpret_cast<uint8_t*>(dec) + outLen);
        std::free(dec);
        return true;
    }
    if (srcLen > 2) {
        return inflateRaw(src + 2, srcLen - 2, out);
    }
    return false;
}

bool loadGameZipMemory(const uint8_t* data, size_t size, ZipArchive& out, std::string& error) {
    out = {};
    error.clear();
    out.sha1Hex = computeSha1Hex(data, size);

    // Find End of Central Directory (0x06054b50) scanning backwards up to 65557 bytes.
    if (size < 22) {
        error = "ZIP file too small";
        return false;
    }
    size_t maxBack = std::min<size_t>(size, 65557);
    size_t eocd = size;
    for (size_t i = size - 22;; --i) {
        if (rdU32LE(data + i) == 0x06054b50u) {
            uint16_t commentLen = rdU16LE(data + i + 20);
            if (i + 22 + commentLen == size) {
                eocd = i;
                break;
            }
        }
        if (i == size - maxBack || i == 0) break;
    }
    if (eocd == size) {
        error = "Invalid ZIP: End of Central Directory not found";
        return false;
    }

    uint16_t totalEntries = rdU16LE(data + eocd + 10);
    uint32_t cdSize = rdU32LE(data + eocd + 12);
    uint32_t cdOff = rdU32LE(data + eocd + 16);
    if (uint64_t(cdOff) + cdSize > size) {
        error = "Invalid ZIP: Central Directory out of bounds";
        return false;
    }

    size_t remaining = maxData;
    size_t pos = cdOff;
    const size_t cdEnd = size_t(cdOff) + cdSize;
    for (uint16_t idx = 0; idx < totalEntries; ++idx) {
        if (pos + 46 > cdEnd || rdU32LE(data + pos) != 0x02014b50u) {
            error = "Invalid ZIP: bad Central Directory header";
            return false;
        }
        uint16_t method = rdU16LE(data + pos + 10);
        uint32_t compSize = rdU32LE(data + pos + 20);
        uint32_t uncompSize = rdU32LE(data + pos + 24);
        uint16_t nameLen = rdU16LE(data + pos + 28);
        uint16_t extraLen = rdU16LE(data + pos + 30);
        uint16_t commentLen = rdU16LE(data + pos + 32);
        uint32_t localOff = rdU32LE(data + pos + 42);
        if (pos + 46 + nameLen + extraLen + commentLen > cdEnd) {
            error = "Invalid ZIP: truncated Central Directory entry";
            return false;
        }

        std::string entryName(reinterpret_cast<const char*>(data + pos + 46), nameLen);
        pos += 46 + nameLen + extraLen + commentLen;

        std::string base = baseNameLower(entryName);
        if (!wantFile(base)) continue;
        if (out.files.contains(base)) {
            error = "Ambiguous ZIP: duplicate game file " + base;
            return false;
        }

        if (uint64_t(localOff) + 30 > size || rdU32LE(data + localOff) != 0x04034b50u) {
            error = "Invalid ZIP: bad Local File Header for " + entryName;
            return false;
        }
        uint16_t lNameLen = rdU16LE(data + localOff + 26);
        uint16_t lExtraLen = rdU16LE(data + localOff + 28);
        size_t dataOff = size_t(localOff) + 30 + lNameLen + lExtraLen;
        if (dataOff + compSize > size) {
            error = "Invalid ZIP: truncated entry " + entryName;
            return false;
        }

        if (uncompSize > remaining || compSize > maxArchive) {
            error = "Game data exceeds extraction limit";
            return false;
        }
        remaining -= uncompSize;
        std::vector<uint8_t> buf;
        if (method == 0) {
            if (compSize != uncompSize) {
                error = "Invalid ZIP: size mismatch for " + entryName;
                return false;
            }
            buf.assign(data + dataOff, data + dataOff + compSize);
        } else if (method == 8) {
            // Bound the decoder by the declared size, even for an empty member.
            buf.resize(std::max<uint32_t>(1,uncompSize));
            int length = stbi_zlib_decode_noheader_buffer(reinterpret_cast<char*>(buf.data()),int(buf.size()),
                reinterpret_cast<const char*>(data + dataOff),int(compSize));
            if (length < 0) {
                error = "ZIP deflate decompression failed for " + entryName;
                return false;
            }
            buf.resize(size_t(length));
        } else {
            error = "Unsupported ZIP compression method for " + entryName;
            return false;
        }
        if (buf.size() != uncompSize) {
            error = "Invalid ZIP: size mismatch for " + entryName;
            return false;
        }
        out.files.emplace(base, std::move(buf));
    }

    if (out.files.find("game.dcr") == out.files.end()) {
        error = "ZIP does not contain game.dcr or battleblitz.dcr";
        return false;
    }
    return true;
}

bool ZipArchive::usesFile(const std::string& path) const {
    if (path.empty()) return false;
    for (const auto& input : inputFiles) {
        std::error_code ec;
        if (std::filesystem::equivalent(nativePath(path), nativePath(input), ec)) return true;
    }
    return false;
}

bool loadGamePackage(const std::string& path, ZipArchive& out, std::string& error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    out = {};
    error.clear();
    out.sourcePath = path;

    const auto source = nativePath(path);
    if (fs::is_directory(source, ec)) {
        size_t remaining = maxData;
        fs::recursive_directory_iterator it(source, ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            const auto& entry = *it;
            std::string base = packageName(utf8Path(entry.path().filename()));
            if (!wantFile(base)) continue;
            if (!entry.is_regular_file(ec)) {
                if (ec) break;
                continue;
            }
            if (out.files.contains(base)) {
                error = "Ambiguous directory: duplicate game file " + base;
                return false;
            }
            std::ifstream f(entry.path(), std::ios::binary | std::ios::ate);
            if (!f) {
                error = "Could not open game file: " + base;
                return false;
            }
            const auto size = std::streamoff(f.tellg());
            if (size < 0 || uint64_t(size) > remaining) {
                error = "Invalid or oversized game file: " + base;
                return false;
            }
            remaining -= size_t(size);
            std::vector<uint8_t> buf(static_cast<size_t>(size));
            f.seekg(0);
            if (!f.read(reinterpret_cast<char*>(buf.data()), size) || f.peek() != EOF) {
                error = "Failed reading game file: " + base;
                return false;
            }
            out.inputFiles.push_back(utf8Path(entry.path()));
            out.files.emplace(base, std::move(buf));
        }
        if (ec) {
            error = "Could not enumerate game directory: " + ec.message();
            return false;
        }
        if (out.files.find("game.dcr") == out.files.end()) {
            error = "Directory does not contain game.dcr or battleblitz.dcr: " + path;
            return false;
        }
        return true;
    }

    std::ifstream f(source, std::ios::binary | std::ios::ate);
    if (!f) {
        error = "Could not open file: " + path;
        return false;
    }
    std::streamsize sz = f.tellg();
    if (sz <= 0) {
        error = "Empty file: " + path;
        return false;
    }
    if (uint64_t(sz) > maxArchive) {
        error = "Select a Battle Blitz ZIP or DCR movie under 512 MiB.";
        return false;
    }
    f.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(sz));
    if (!f.read(reinterpret_cast<char*>(bytes.data()), sz)) {
        error = "Failed reading file: " + path;
        return false;
    }

    // A selected Director movie needs its sibling casts and palette data.
    if (bytes.size() >= 4 &&
        ((bytes[0] == 'X' && bytes[1] == 'F' && bytes[2] == 'I' && bytes[3] == 'R') ||
         (bytes[0] == 'R' && bytes[1] == 'I' && bytes[2] == 'F' && bytes[3] == 'X'))) {
        auto parent = source.parent_path();
        return loadGamePackage(parent.empty() ? "." : utf8Path(parent), out, error);
    }

    if (!loadGameZipMemory(bytes.data(), bytes.size(), out, error)) return false;
    out.sourcePath = path;
    out.inputFiles.push_back(path);
    return true;
}

} // namespace bb
