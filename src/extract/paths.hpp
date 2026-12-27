#pragma once

#include <filesystem>
#include <string>

namespace bb {

inline std::filesystem::path nativePath(const std::string& utf8) {
    return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

inline std::string utf8Path(const std::filesystem::path& path) {
    auto text = path.u8string();
    return {text.begin(), text.end()};
}

} // namespace bb
