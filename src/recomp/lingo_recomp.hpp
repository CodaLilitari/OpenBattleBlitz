#pragma once
#include <string>

#include "../extract/director_loader.hpp"

namespace bb {

struct RecompStats {
    int scriptsEmitted = 0;
    int handlersEmitted = 0;
    int instructionsLifted = 0;
};

// Translates all Lscr bytecode handlers in GameData into standalone C++20 source code
// defining bb::registerStaticRecompiledScripts(DirectorEngine&).
bool emitRecompiledCpp(const GameData& game, const std::string& outPath,
                       RecompStats& stats, std::string& error);

} // namespace bb
