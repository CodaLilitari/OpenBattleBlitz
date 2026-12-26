#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace bb {

struct ZipArchive {
    // Lowercased basename -> raw uncompressed bytes (for game.dcr, char_*.cct, dirapi.dll)
    std::map<std::string, std::vector<uint8_t>> files;
    std::string sha1Hex;
    std::string sourcePath;
    // Preserve exact names when a directory contains nested or mixed-case files.
    std::vector<std::string> inputFiles;
    bool usesFile(const std::string& path) const;
};

// Computes lowercase hex SHA-1 of raw bytes.
std::string computeSha1Hex(const uint8_t* data, size_t size);

// Decompresses raw DEFLATE (no zlib header) or zlib-wrapped stream.
bool inflateRaw(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& out);
bool inflateZlib(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& out);

// Reads game.dcr, char_*.cct, and Dirapi.dll from a ZIP file (e.g. ttbattleblitz.zip)
// OR from a directory containing those files directly.
bool loadGamePackage(const std::string& path, ZipArchive& out, std::string& error);

// Same as above, from an in-memory ZIP buffer.
bool loadGameZipMemory(const uint8_t* data, size_t size, ZipArchive& out, std::string& error);

} // namespace bb
