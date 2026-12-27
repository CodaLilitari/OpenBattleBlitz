#pragma once
#include "versus_ink.hpp"
#include "../runtime/stage.hpp"
#include <map>
#include <tuple>

namespace bb::versus {

class Wardrobe {
public:
    // Lookup is by cast pose. Neither the source pixels nor the channel's
    // registration point is overwritten when combatants share a base class.
    std::shared_ptr<MemberData> costume(const SpriteChannel& channel, int id, bool alternate);
    std::shared_ptr<MemberData> winner(int id, int seat, bool cpu);
    std::shared_ptr<MemberData> effect(const SpriteChannel& channel, int guest);
private:
    std::map<std::tuple<int, bool, int, int>, std::shared_ptr<MemberData>> cache_;
};

// Same ink, facial details and costume colors on both sides of the picker.
void portrait(Ink canvas, int id, bool alternate, Point center, double zoom);

} // namespace bb::versus
