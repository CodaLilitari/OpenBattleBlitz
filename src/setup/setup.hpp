#pragma once

#include "../extract/paths.hpp"
#include "../runtime/enhancements.hpp"

#include <functional>

namespace bb::setup {
namespace fs = std::filesystem;

using Progress = std::function<void(int)>;
struct Options {
    bool picture = false, sound = false;
};
struct Installation {
    fs::path game, scoreboard, sounds;
    Options enabled;
    EnhancementOptions enhancements() const;
};

// OBB_HOME allows a portable install without changing the user's default.
fs::path home();
fs::path executableDirectory();
Options savedOptions(const fs::path& root);
fs::path suggestSource(const fs::path& root);

// readInstallation checks the activated content, including the original files.
// install commits the new selection only after verifying the files on disk.
// These functions throw std::runtime_error with a diagnostic on failure.
Installation readInstallation(const fs::path& root);
Installation install(const fs::path& root, const fs::path& source, Options options,
                     const Progress& progress = [](int) {});
void exportDigits(const fs::path& source, const fs::path& output, int scale);

} // namespace bb::setup
