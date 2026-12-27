#pragma once

#include "../extract/director_loader.hpp"

#include <iosfwd>
#include <string>
#include <vector>

namespace bb {

struct EnhancementOptions {
    bool hd = false;
    std::string textures;
    std::string sounds;
};

// Player arguments may include one package path. Headless uses the same pack options.
bool playerArguments(const std::vector<std::string>& args, std::string& gamePath,
                     EnhancementOptions& opts, std::string& error);

// Call with freshly decoded game data, before constructing the engine or starting audio.
// An invalid requested entry rejects the whole load without partially applying a pack.
bool loadEnhancements(GameData& game, const EnhancementOptions& opts, std::string& error);
void listAssets(const GameData& game, std::ostream& stream);

} // namespace bb
