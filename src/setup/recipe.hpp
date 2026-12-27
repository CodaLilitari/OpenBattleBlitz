#pragma once

#include "setup.hpp"

#include <span>

namespace bb::setup {

using Bytes = std::vector<uint8_t>;
using View = std::span<const uint8_t>;

Bytes readFile(const fs::path& path, size_t limit);
void writeFile(const fs::path& path, View bytes);
void writeText(const fs::path& path, const std::string& text);

void buildSounds(const GameData& game, const fs::path& output, const Progress& progress);
void buildDigits(const GameData& game, const fs::path& output, int scale);

} // namespace bb::setup
