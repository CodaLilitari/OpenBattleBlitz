#pragma once

#include "setup.hpp"

#include <atomic>
#include <future>
#include <optional>

namespace bb::setup {

// Shared by both native windows. Only the installer runs on the worker.
// Its progress is read on the UI thread, never delivered to a closed window.
struct Launcher {
    fs::path root, initial;
    Options options{true, true};
    Installation result;
    bool installed = false, accepted = false;
    std::string error;
    std::atomic<int> progress{0};
    std::future<Installation> pending;

    bool busy() const { return pending.valid(); }
    void start(std::string path);
    bool poll();
    // Close immediately when idle. Otherwise ask the worker to roll back at
    // the next checkpoint, unless it has already begun the atomic commit.
    bool requestClose();
    bool cancelled() const { return progress.load() < 0; }
};

bool showWindow(Launcher& window);

enum class Action { Play, Cancel, Error };
Action preparePlayer(const std::vector<std::string>& args, std::string& dataPath,
                     EnhancementOptions& opts, std::string& error,
                     const std::function<std::string()>& legacyPath = {});

} // namespace bb::setup
