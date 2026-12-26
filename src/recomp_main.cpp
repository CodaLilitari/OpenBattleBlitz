#include <cstdio>
#include <string>

#include "extract/director_loader.hpp"
#include "extract/zip_reader.hpp"
#include "recomp/lingo_recomp.hpp"

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "Usage: bb_recomp <ttbattleblitz.zip | game_dir> <out_recomp_scripts.cpp>\n");
        return 1;
    }
    bb::ZipArchive pkg;
    std::string err;
    if (!bb::loadGamePackage(argv[1], pkg, err)) {
        std::fprintf(stderr, "Failed to load package: %s\n", err.c_str());
        return 1;
    }
    if (pkg.usesFile(argv[2])) {
        std::fprintf(stderr, "Output would overwrite a game file\n");
        return 1;
    }
    bb::GameData game;
    if (!bb::loadGameData(pkg, game, err)) {
        std::fprintf(stderr, "Failed to parse Director movie: %s\n", err.c_str());
        return 1;
    }
    for (const auto& warning : game.warnings)
        std::fprintf(stderr, "Warning: %s\n", warning.c_str());
    bb::RecompStats stats;
    if (!bb::emitRecompiledCpp(game, argv[2], stats, err)) {
        std::fprintf(stderr, "Static recompilation failed: %s\n", err.c_str());
        return 1;
    }
    std::printf("bb_recomp: lifted %d scripts, %d handlers, %d Lingo instructions -> %s\n",
                stats.scriptsEmitted, stats.handlersEmitted, stats.instructionsLifted, argv[2]);
    return 0;
}
