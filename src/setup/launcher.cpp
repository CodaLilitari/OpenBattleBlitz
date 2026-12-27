#include "launcher.hpp"

#include <chrono>
#include <stdexcept>

namespace bb::setup {

void Launcher::start(std::string path) {
    if (busy()) return;
    error.clear();
    const size_t begin = path.find_first_not_of(" \n\r\t");
    if (begin != std::string::npos) path = path.substr(begin, path.find_last_not_of(" \n\r\t")-begin+1);
    if (path.size() >= 2 && path.front() == '"' && path.back() == '"') path = path.substr(1, path.size()-2);
    if (path.empty() || begin == std::string::npos) {
        error = "Choose a ZIP, DCR movie or a folder with your original game files.";
        return;
    }
    progress = 1;
    try {
        pending = std::async(std::launch::async, [this, source = nativePath(path), flags = options] {
            return install(root, source, flags, [this](int percent) {
                int current = progress.load();
                if (current < 0 || !progress.compare_exchange_strong(current, percent))
                    throw std::runtime_error("Installation cancelled");
            });
        });
    } catch (const std::exception& e) {
        error = e.what();
    }
}

bool Launcher::requestClose() {
    if (!busy()) return true;
    int current = progress.load();
    while (current >= 0 && current < 99 && !progress.compare_exchange_weak(current, -1)) {}
    return false;
}

bool Launcher::poll() {
    if (!busy() || pending.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
        return false;
    try {
        result = pending.get();
        accepted = true;
    } catch (const std::exception& e) {
        error = e.what();
    }
    return true;
}

Action preparePlayer(const std::vector<std::string>& args, std::string& dataPath,
                     EnhancementOptions& opts, std::string& error,
                     const std::function<std::string()>& legacyPath) {
    try {
        bool force = !args.empty() && args[0] == "--setup";
        if (force && (args.size() > 2 || (args.size() == 2 && args[1].starts_with("--")))) {
            error = "Use --setup by itself or with a single source path.";
            return Action::Error;
        }
        // A direct source and custom packs remain independent of saved choices.
        if (!force) {
            if (!playerArguments(args, dataPath, opts, error)) return Action::Error;
            if (!dataPath.empty()) return Action::Play;
        }
        Launcher window;
        window.root = home();
        try {
            auto existing = readInstallation(window.root);
            if (!force) {
                dataPath = utf8Path(existing.game);
                if (args.empty()) opts = existing.enhancements();
                return Action::Play;
            }
            window.initial = existing.game;
            window.options = existing.enabled;
            window.installed = true;
        } catch (const std::exception& e) {
            window.initial = suggestSource(window.root);
            std::error_code ec;
            if (fs::exists(window.root / "active.txt", ec)) {
                window.error = e.what();
                window.options = savedOptions(window.root);
            }
            if (window.initial.empty() && legacyPath) window.initial = nativePath(legacyPath());
            if (!force && !args.empty() && !window.initial.empty()) {
                dataPath = utf8Path(window.initial);
                return Action::Play;
            }
        }
        if (force && args.size() == 2) window.initial = nativePath(args[1]);
        if (!showWindow(window)) return Action::Cancel;
        dataPath = utf8Path(window.result.game);
        if (force || args.empty()) opts = window.result.enhancements();
        return Action::Play;
    } catch (const std::exception& e) {
        error = e.what();
        return Action::Error;
    }
}

} // namespace bb::setup
