#pragma once
#include "../runtime/director_engine.hpp"
#include "versus_art.hpp"
#include <array>
#include <cstdint>
#include <memory>

namespace bb::versus {

// Wire order, independent of the user's device, layout and display choices.
enum Button : uint8_t {
    Punch = 1, Kick = 2, Left = 4, Right = 8, Down = 16, Up = 32, Power = 64
};
constexpr uint8_t AllButtons = Punch | Kick | Left | Right | Down | Up | Power;
constexpr int OriginalCount = 10, FighterCount = 14;
enum Guest { RedX = 11, Blackfire, Terra, Slade };
struct Fighter {
    const char* name;
    const char* script;
    int base;
    const char* technique;
    const char* move;
    uint32_t accent;
};
extern const std::array<Fighter, FighterCount + 1> roster;
extern const std::array<const char*, 5> arenas;

struct MatchConfig {
    int p1 = 1, p2 = 6, arena = 6;
    bool cpu = false;
    int seed = 12345;

    bool valid() const {
        return p1 >= 1 && p1 <= FighterCount && p2 >= 1 && p2 <= FighterCount
            && arena >= 6 && arena <= 10 && seed > 0;
    }
    bool operator==(const MatchConfig&) const = default;
};

struct Combatant {
    int id = 0, hp = 0, wins = 0, move = 0, age = 0, dir = 0, bits = 0;
    int channel = 0, next = 0;
    double x = 0, y = 0;
    int recharge = 0, duration = 0, fx = 0, impact = 0, facing = 1;
    double origin = 0, target = 0;
    uint8_t held = 0;
};

struct FightState {
    int tick = 0, round = 0, phase = 0, seconds = 0;
    // 0 ongoing, 1 or 2 winner, 3 draw.
    int winner = 0;
    std::array<Combatant, 2> side{};
};

// Independent movie, cast links, RNG, keys and match results. A match never
// changes the suspended player's campaign, unlocks or save/preferences.
class Fight {
public:
    Fight(const GameData& installed, MatchConfig config);
    Fight(const Fight&) = delete;
    Fight& operator=(const Fight&) = delete;
    bool ready() const { return error_.empty(); }
    const std::string& error() const { return error_; }
    const MatchConfig& config() const { return config_; }
    const FightState& state() const { return state_; }
    const Stage& stage() const { return vm_.stage(); }
    AudioMixer& audio() { return vm_.audio(); }
    bool isStatic() const { return vm_.handlerCoverage().complete(); }
    bool finished() const { return state_.winner != 0; }
    void advance(uint8_t p1, uint8_t p2);
    uint32_t checksum() const;
private:
    MatchConfig config_;
    GameData game_;
    Wardrobe wardrobe_;
    DirectorEngine vm_;
    std::string error_;
    LVal globals_, screen_, bodies_[2];
    FightState state_;
    int ending_ = 0, defense_[2]{}, roundWinner_ = -1;
    double left_=0, right_=0, panMin_=0, panMax_=0;
    void frameDuel();
    void queue(int seat, const char* move);
    void technique(int seat);
    LVal prop(const LVal& target, const std::string& name) { return vm_.getObjProp(target, name); }
    void set(const LVal& target, const std::string& name, int value) {
        vm_.setObjProp(target, name, LVal::makeInt(value));
    }
    void step() { vm_.runTick(DirectorEngine::frameTimeMs(vm_.frameTickCount() + 1)); }
    void observe();
    void controls(int seat, uint8_t buttons);
};

} // namespace bb::versus
