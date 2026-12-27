#include "setup.hpp"

#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
int usage() {
    std::cerr << "Usage:\n"
                 "  bb_setup install SOURCE ROOT [--hd | --original | --picture | --sound]\n"
                 "  bb_setup check ROOT\n"
                 "  bb_setup digits SOURCE NEW_FOLDER [2|3|4]\n";
    return 2;
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    using namespace bb::setup;
    try {
        std::vector<fs::path> args(argv, argv+argc);
        Installation result;
        if (argc == 3 && args[1] == "check") {
            result = readInstallation(args[2]);
        } else if (argc >= 4 && args[1] == "install") {
            Options options;
            if (argc == 4) {
                options = fs::exists(args[3] / "active.txt") ? savedOptions(args[3]) : Options{true, true};
            }
            for (int i = 4; i < argc; ++i) {
                if (args[i] == "--original" && argc == 5) options = {false, false};
                else if (args[i] == "--picture") options.picture = true;
                else if (args[i] == "--sound") options.sound = true;
                else if (args[i] == "--hd") options = {true, true};
                else return usage();
            }
            result = install(fs::absolute(args[3]), args[2], options);
        } else if ((argc == 4 || argc == 5) && args[1] == "digits") {
            int scale = 2;
            if (argc == 5) {
                if (args[4] == "3") scale = 3;
                else if (args[4] == "4") scale = 4;
                else if (args[4] != "2") return usage();
            }
            exportDigits(args[2], args[3], scale);
            std::cout << "Created 20 scoreboard textures at " << scale << "x.\n";
            return 0;
        } else return usage();
        std::cout << "Verified " << bb::originalFiles().size() << " originals. "
                  << (result.enabled.picture ? 20 : 0) << " textures and "
                  << (result.enabled.sound ? 135 : 0) << " sounds enabled.\n"
                  << "Game: " << bb::utf8Path(result.game) << '\n';
        if (result.enabled.picture) std::cout << "Textures: " << bb::utf8Path(result.scoreboard) << '\n';
        if (result.enabled.sound) std::cout << "Sounds: " << bb::utf8Path(result.sounds) << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Setup failed: " << e.what() << '\n';
        return 1;
    }
}
