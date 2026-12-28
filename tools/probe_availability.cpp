// Reproduce two solo availability experiments with the original English data.
// Each replay uses a fresh engine. The only change is to one in-memory flag.
#include "extract/zip_reader.hpp"
#include "platform/replay_trace.hpp"
#include "platform/scenario.hpp"
#include "runtime/director_engine.hpp"
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string_view>

namespace {
using namespace bb;
struct Trial { int target, afterTick; };
struct Sample {
    int screen, player, opponent, frame, rng, victories, tags, filled;
    std::string available, unlocked, defeated;
    uint64_t picture;
};

void require(bool ok, const std::string& why) {
    if (!ok) throw std::runtime_error(why);
}

Trial identify(const Scenario& input) {
    // Pin the original recordings, including the seed and sub-frame timing.
    if (input.sourceSha1 == "de1129005c73d4a9c599d4bcb6025c66ec140379") return {7, 2088};
    if (input.sourceSha1 == "e1d68150b3355dd8cd852df74f387ae968e904bc") return {10, 5084};
    throw std::runtime_error("Expected the original win_robin_vs_jinx or unlock_chain_2 input");
}

std::string bits(const LVal& value) {
    require(value.list && value.list->items.size() == 10, "Missing ten-slot row");
    std::string result;
    for (const auto& slot : value.list->items) {
        require(slot.isNumber() && (slot.toFloat() == 0 || slot.toFloat() == 1), "Invalid slot");
        result += slot.toInt() ? '1' : '0';
    }
    return result;
}

std::vector<Sample> play(GameData& game, const Scenario& input, Trial trial,
                         bool change, bool useStatic) {
    DirectorEngine engine(&game);
    registerStaticRecompiledScripts(engine);
    require(engine.isUsingStaticRecomp() == useStatic && engine.handlerCoverage().complete() == useStatic,
            "Use the bytecode probe, or the static probe with --require-static");
    engine.audio().setVirtualClock(true, 0.0);
    engine.setRandomSeed(input.seed);
    engine.startMovie();
    const auto globals = engine.getGlobal("g");
    auto get = [&](const char* name) { return engine.getObjProp(globals, name); };
    require(bits(get("availablePlayers")) == "1111111111", "Unexpected player availability");
    std::map<int, std::vector<ScenarioEvent>> events;
    for (const auto& e : input.events) events[e.tick].push_back(e);
    std::vector<Sample> samples;
    for (int tick = 1; tick <= input.ticks; ++tick) {
        const double start = DirectorEngine::frameTimeMs(tick - 1);
        const double end = DirectorEngine::frameTimeMs(tick);
        std::vector<KeyTransition> keys;
        if (auto it = events.find(tick); it != events.end()) {
            for (const auto& e : it->second) {
                if (e.type == "move") engine.setMousePos(e.x, e.y);
                else if (e.type == "key") keys.push_back({std::min(start + e.subMs, end), e.key, e.down});
                else engine.queueMouseEvent(e.type == "down" ? MouseEvent::Type::Down : MouseEvent::Type::Up,
                                             e.x, e.y);
            }
        }
        std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) {
            return a.timeMs < b.timeMs;
        });
        engine.runTick(end, keys);
        if (tick < trial.afterTick) continue;
        if (tick == trial.afterTick && change) {
            auto flags = get("availableEnemies");
            require(bits(flags) == "1111111111", "Unexpected opponent availability");
            flags.list->items.at(trial.target - 1) = LVal::makeInt(0);
            engine.setObjProp(globals, "availableEnemies", flags);
        }
        auto main = get("main");
        auto screen = engine.getObjProp(main, "screen");
        auto tags = engine.getObjProp(screen, "tag_member_future_dates");
        int filled = 0;
        if (tags.list) for (const auto& entry : tags.list->items) if (entry.mem) ++filled;
        const int player = get("playerID").toInt();
        auto row = [&](const char* name) {
            auto table = get(name);
            require(table.list && player > 0 && size_t(player) <= table.list->items.size(), "Missing row");
            return table.list->items[player - 1];
        };
        samples.push_back({engine.getObjProp(main, "currscreenid").toInt(), player, get("enemyID").toInt(),
                           engine.currentFrame(), engine.getRandomSeed(), row("victories").toInt(),
                           tags.list ? int(tags.list->items.size()) : -1, filled,
                           bits(get("availableEnemies")), bits(row("unlockedEnemies")),
                           bits(row("defeatedEnemies")), frameHash(engine)});
    }
    require(!samples.empty(), "Replay ended early");
    require(useStatic ? (engine.staticCalls() && !engine.bytecodeCalls())
                      : (engine.bytecodeCalls() && !engine.staticCalls()), "Unexpected dispatch mode");
    return samples;
}

void writeSample(const Sample& s) {
    std::cout << "{\"enemyID\":" << s.opponent << ",\"availableEnemies\":\"" << s.available
              << "\",\"unlockedEnemies\":\"" << s.unlocked << "\",\"defeatedEnemies\":\"" << s.defeated
              << "\",\"futureTags\":" << s.tags << ",\"nonemptyTags\":" << s.filled
              << ",\"fbHash\":\"" << std::hex << std::setfill('0') << std::setw(16) << s.picture
              << std::dec << "\"}";
}

void report(const Scenario& input, Trial trial, bool useStatic,
            const std::vector<Sample>& normal, const std::vector<Sample>& changed) {
    require(normal.size() == changed.size(), "Incomplete pair");
    int menu = 0, selection = 0, picture = 0, unlock = 0;
    std::string mask(10, '1');
    mask.at(trial.target - 1) = '0';
    for (size_t i = 0; i < normal.size(); ++i) {
        const int tick = trial.afterTick + int(i);
        const auto& a = normal[i];
        const auto& b = changed[i];
        require(a.available == "1111111111" && b.available == mask &&
                a.player == b.player && a.screen == b.screen && a.frame == b.frame && a.rng == b.rng &&
                a.victories == b.victories && a.defeated == b.defeated && a.tags == b.tags &&
                a.filled == b.filled, "Unexpected side effect at tick " + std::to_string(tick));
        if (!menu && a.screen == 3) menu = tick;
        if (!selection && a.opponent != b.opponent) selection = tick;
        if (!unlock && a.unlocked != b.unlocked) unlock = tick;
        if (!picture && a.picture != b.picture) picture = tick;
    }
    auto first = [](int tick) { return tick ? std::to_string(tick) : "null"; };
    std::cout << "{\"case\":\"" << input.name << "\",\"mode\":\"" << (useStatic ? "static" : "bytecode")
              << "\",\"target\":" << trial.target << ",\"interventionAt\":" << trial.afterTick
              << ",\"compared\":" << normal.size() << ",\"firstMenu\":" << first(menu)
              << ",\"firstSelection\":" << first(selection) << ",\"firstScreenPixels\":" << first(picture)
              << ",\"firstUnlock\":" << first(unlock) << ",\"standard\":";
    writeSample(normal.back());
    std::cout << ",\"changed\":";
    writeSample(changed.back());
    std::cout << "}\n";
}
} // namespace

int main(int argc, char** argv) try {
    if ((argc != 3 && argc != 4) || (argc == 4 && std::string_view(argv[3]) != "--require-static")) {
        std::cerr << "Usage: bb_availability GAME INPUT.json [--require-static]\n";
        return 2;
    }
    bb::Scenario input;
    std::string error;
    if (!bb::loadScenario(argv[2], input, error)) throw std::runtime_error(error);
    const auto trial = identify(input);
    bb::ZipArchive zip;
    bb::GameData game;
    if (!bb::loadGamePackage(argv[1], zip, error) || !bb::loadGameData(zip, game, error))
        throw std::runtime_error(error);
    require(game.referenceData, "Original English game data required");
    const bool useStatic = argc == 4;
    const auto baseline = play(game, input, trial, false, useStatic);
    report(input, trial, useStatic, baseline, play(game, input, trial, true, useStatic));
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
