#include "replay_trace.hpp"
#include "frame_comparison.hpp"
#include "scenario.hpp"
#include "../extract/zip_reader.hpp"
#include "../runtime/director_engine.hpp"

#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <ostream>

namespace bb {
namespace {

// Reading a trace must never run game handlers or change the simulated clock.
LVal prop(const LVal& object, const std::string& name) {
    if (object.inst) {
        if (const auto* v = object.inst->findPropPtr(name)) return *v;
    }
    return LVal::makeVoid();
}

LVal item(const LVal& list, int index) {
    if (list.list && index >= 1 && size_t(index) <= list.list->items.size())
        return list.list->items[index - 1];
    return LVal::makeVoid();
}

std::string bits(const LVal& list) {
    if (!list.list || list.list->items.size() != 10) return "null";
    std::string result = "\"";
    for (const auto& v : list.list->items) {
        if (!v.isNumber() || (v.toFloat() != 0 && v.toFloat() != 1)) return "null";
        result += v.toInt() ? '1' : '0';
    }
    return result + '"';
}

void quotedString(std::ostream& out, const std::string& s) {
    const char* hex = "0123456789abcdef";
    out << '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') out << '\\' << c;
        else if (c < 32) out << "\\u00" << hex[c / 16] << hex[c % 16];
        else out << c;
    }
    out << '"';
}

void number(std::ostream& out, const LVal& value) {
    if (value.isNumber() && std::isfinite(value.toFloat())) out << value.toFloat();
    else out << "null";
}

void fighter(std::ostream& out, const LVal& f) {
    if (!f.inst) {
        out << "null";
        return;
    }
    auto pos = prop(f, "pos");
    if (pos.pt) out << "{\"x\":" << pos.pt->locH << ",\"y\":" << pos.pt->locV;
    else out << "{\"x\":null,\"y\":null";
    for (auto name : {"currMove", "health", "state", "dir", "nextMove", "nextMoveArg"}) {
        out << ",\"" << name << "\":";
        number(out, prop(f, asciiLower(name)));
    }
    out << ",\"moveState\":";
    number(out, prop(prop(f, "moveref"), "movestate"));
    out << '}';
}

void legacyFighter(std::ostream& out, const LVal& f) {
    auto pos = prop(f, "pos");
    out << '(' << (pos.pt ? pos.pt->locH : 0) << ',' << (pos.pt ? pos.pt->locV : 0)
        << " m=" << prop(f, "currmove").toInt() << " hp=" << prop(f, "health").toInt()
        << " d=" << prop(f, "dir").toInt() << ')';
}
} // namespace

uint64_t frameHash(const DirectorEngine& engine) {
    // Historical bb_headless convention: one FNV step per full ARGB word.
    uint64_t h = 14695981039346656037ULL;
    for (uint32_t pixel : engine.stage().framebuffer()) h = (h ^ pixel) * 1099511628211ULL;
    return h;
}

const char* executionMode(const DirectorEngine& engine) {
    if (!engine.isUsingStaticRecomp()) return "BYTECODE-VM";
    return engine.handlerCoverage().complete() ? "STATIC-RECOMP" : "MIXED";
}

void startTrace(std::ostream& out, const DirectorEngine& engine, const Scenario& input) {
    const auto canonical = input.canonicalJson();
    auto digest = computeSha1Hex(reinterpret_cast<const uint8_t*>(canonical.data()), canonical.size());
    const auto& game = engine.game();
    const auto coverage = engine.handlerCoverage();
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10)
        << "{\"schema\":1,\"side\":\"openbattleblitz\",\"scenario\":";
    quotedString(out, input.name);
    out << ",\"scenarioSha1\":\"" << input.sourceSha1 << "\",\"inputSha1\":\"" << digest
        << "\",\"archiveSha1\":\"" << game.sha1Hex << "\",\"contentSha1\":\"" << game.contentSha1
        << "\",\"referenceData\":" << (game.referenceData ? "true" : "false")
        << ",\"mode\":\"" << executionMode(engine) << "\",\"seed\":" << input.seed
        << ",\"tickCount\":" << input.ticks << ",\"eventCount\":" << input.events.size()
        << ",\"coverage\":{\"expected\":" << coverage.expected << ",\"registered\":" << coverage.registered
        << ",\"matched\":" << coverage.matched << "},\"ticks\":[\n";
}

void traceTick(std::ostream* json, std::ostream* text, const DirectorEngine& engine) {
    const auto g = engine.getGlobal("g");
    const auto main = prop(g, "main");
    const auto screen = prop(main, "screen");
    const auto player = prop(screen, "player"), enemy = prop(screen, "enemy");
    const int tick = engine.frameTickCount();
    if (text) {
        *text << tick << " f=" << engine.currentFrame() << " rng=" << engine.getRandomSeed();
        if (player.inst && enemy.inst) {
            *text << " P=";
            legacyFighter(*text, player);
            *text << " E=";
            legacyFighter(*text, enemy);
        }
        *text << '\n';
    }
    if (!json) return;
    auto& out = *json;
    if (tick > 1) out << ",\n";
    out << "{\"tick\":" << tick << ",\"frame\":" << engine.currentFrame()
        << ",\"ms\":" << static_cast<int64_t>(std::floor(engine.clockMs()))
        << ",\"rngState\":" << static_cast<uint32_t>(engine.getRandomSeed()) << ",\"screen\":";
    number(out, prop(main, "currscreenid"));
    const auto id = prop(g, "playerid");
    out << ",\"playerID\":";
    number(out, id);
    out << ",\"enemyID\":";
    number(out, prop(g, "enemyid"));
    out << ",\"paused\":";
    number(out, prop(screen, "paused"));
    out << ",\"victories\":";
    number(out, item(prop(g, "victories"), id.toInt()));
    out << ",\"unlockedPlayers\":" << bits(prop(g, "unlockedplayers"))
        << ",\"unlockedEnemies\":" << bits(item(prop(g, "unlockedenemies"), id.toInt()))
        << ",\"defeatedEnemies\":" << bits(item(prop(g, "defeatedenemies"), id.toInt()));
    if (player.inst || enemy.inst) {
        out << ",\"fight\":{\"player\":";
        fighter(out, player);
        out << ",\"enemy\":";
        fighter(out, enemy);
        out << ",\"clock\":";
        number(out, prop(prop(screen, "clock"), "currtime"));
        for (auto k : {"roundNum", "roundState", "playerWins", "enemyWins"}) {
            out << ",\"" << k << "\":";
            number(out, prop(screen, asciiLower(k)));
        }
        out << '}';
    }
    out << ",\"fbHash\":\"" << std::hex << std::setfill('0') << std::setw(16)
        << frameHash(engine) << std::dec << "\"}";
}

void endTrace(std::ostream& out, const DirectorEngine& engine, const FrameComparison* pixels) {
    out << "\n],\"dispatch\":{\"static\":" << engine.staticCalls()
        << ",\"bytecode\":" << engine.bytecodeCalls() << "}";
    if (pixels) {
        out << ",\"frameComparison\":";
        pixels->write(out);
    }
    out << "}\n";
}

} // namespace bb
