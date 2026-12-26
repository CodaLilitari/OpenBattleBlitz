#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "../extract/director_loader.hpp"
#include "../extract/zip_reader.hpp"
#include "../runtime/director_engine.hpp"

namespace {

struct ScenarioEvent {
    int tick = 0;
    std::string type; // down, up, move, key
    int x = 0, y = 0;
    int key = 0;
    bool down = false;
    double subMs = 5.0;
};

int nameToMacKey(const std::string& k) {
    static const std::map<std::string, int> m = {
        {"keya", 0}, {"a", 0}, {"keys", 1}, {"s", 1}, {"keyd", 2}, {"d", 2},
        {"keyf", 3}, {"f", 3}, {"keyh", 4}, {"h", 4}, {"keyg", 5}, {"g", 5},
        {"keyz", 6}, {"z", 6}, {"keyx", 7}, {"x", 7}, {"keyc", 8}, {"c", 8},
        {"keyv", 9}, {"v", 9}, {"keyb", 11}, {"b", 11}, {"keyq", 12}, {"q", 12},
        {"keyw", 13}, {"w", 13}, {"keye", 14}, {"e", 14}, {"keyr", 15}, {"r", 15},
        {"keyy", 16}, {"y", 16}, {"keyt", 17}, {"t", 17},
        {"digit1", 18}, {"1", 18}, {"digit2", 19}, {"2", 19}, {"digit3", 20}, {"3", 20},
        {"digit4", 21}, {"4", 21}, {"digit6", 22}, {"6", 22}, {"digit5", 23}, {"5", 23},
        {"digit9", 25}, {"9", 25}, {"digit7", 26}, {"7", 26}, {"digit8", 28}, {"8", 28},
        {"digit0", 29}, {"0", 29}, {"keyo", 31}, {"o", 31}, {"keyu", 32}, {"u", 32},
        {"keyi", 34}, {"i", 34}, {"keyp", 35}, {"p", 35}, {"enter", 36}, {"return", 36},
        {"keyl", 37}, {"l", 37}, {"keyj", 38}, {"j", 38}, {"keyk", 40}, {"k", 40},
        {"keyn", 45}, {"n", 45}, {"keym", 46}, {"m", 46}, {"tab", 48},
        {"space", 49}, {"esc", 53}, {"escape", 53},
        {"left", 123}, {"arrowleft", 123}, {"right", 124}, {"arrowright", 124},
        {"down", 125}, {"arrowdown", 125}, {"up", 126}, {"arrowup", 126},
    };
    std::string low = bb::asciiLower(k);
    auto it = m.find(low);
    if (it != m.end()) return it->second;
    return std::atoi(k.c_str());
}

// Lightweight JSON reader tailored for verification/scenarios/*.json
bool loadScenarioJson(const std::string& path, int32_t& seed, int& ticks, std::vector<ScenarioEvent>& events) {
    std::ifstream f(path);
    if (!f) return false;
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());

    auto findInt = [&](const std::string& blk, const std::string& key, int def) -> int {
        std::string pat = "\"" + key + "\"";
        size_t p = blk.find(pat);
        if (p == std::string::npos) return def;
        p = blk.find(':', p + pat.size());
        if (p == std::string::npos) return def;
        ++p;
        while (p < blk.size() && (blk[p] == ' ' || blk[p] == '\t' || blk[p] == '\n' || blk[p] == '\r')) ++p;
        return std::atoi(blk.c_str() + p);
    };
    auto findDouble = [&](const std::string& blk, const std::string& key, double def) -> double {
        std::string pat = "\"" + key + "\"";
        size_t p = blk.find(pat);
        if (p == std::string::npos) return def;
        p = blk.find(':', p + pat.size());
        if (p == std::string::npos) return def;
        ++p;
        while (p < blk.size() && (blk[p] == ' ' || blk[p] == '\t' || blk[p] == '\n' || blk[p] == '\r')) ++p;
        return std::strtod(blk.c_str() + p, nullptr);
    };
    auto findBool = [&](const std::string& blk, const std::string& key, bool def) -> bool {
        std::string pat = "\"" + key + "\"";
        size_t p = blk.find(pat);
        if (p == std::string::npos) return def;
        p = blk.find(':', p + pat.size());
        if (p == std::string::npos) return def;
        ++p;
        while (p < blk.size() && (blk[p] == ' ' || blk[p] == '\t' || blk[p] == '\n' || blk[p] == '\r')) ++p;
        if (blk.compare(p, 4, "true") == 0) return true;
        if (blk.compare(p, 5, "false") == 0) return false;
        return def;
    };
    auto findStr = [&](const std::string& blk, const std::string& key) -> std::string {
        std::string pat = "\"" + key + "\"";
        size_t p = blk.find(pat);
        if (p == std::string::npos) return "";
        p = blk.find(':', p + pat.size());
        if (p == std::string::npos) return "";
        p = blk.find('"', p + 1);
        if (p == std::string::npos) return "";
        size_t e = blk.find('"', p + 1);
        if (e == std::string::npos) return "";
        return blk.substr(p + 1, e - p - 1);
    };

    seed = findInt(s, "seed", seed);
    ticks = findInt(s, "ticks", ticks);

    size_t evPos = s.find("\"events\"");
    if (evPos == std::string::npos) return true;
    size_t arrStart = s.find('[', evPos);
    size_t arrEnd = s.find(']', arrStart);
    if (arrStart == std::string::npos || arrEnd == std::string::npos) return true;

    size_t p = arrStart;
    while (p < arrEnd) {
        size_t ob = s.find('{', p);
        if (ob == std::string::npos || ob >= arrEnd) break;
        size_t cb = s.find('}', ob);
        if (cb == std::string::npos || cb > arrEnd) break;
        std::string obj = s.substr(ob, cb - ob + 1);
        ScenarioEvent ev;
        ev.tick = findInt(obj, "tick", 0);
        ev.type = findStr(obj, "type");
        ev.x = findInt(obj, "x", 0);
        ev.y = findInt(obj, "y", 0);
        std::string kstr = findStr(obj, "key");
        ev.key = kstr.empty() ? findInt(obj, "key", 0) : nameToMacKey(kstr);
        ev.down = findBool(obj, "down", false);
        ev.subMs = findDouble(obj, "subMs", 5.0);
        if (ev.tick > 0 && !ev.type.empty()) events.push_back(std::move(ev));
        p = cb + 1;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: bb_headless <ttbattleblitz.zip> [--scenario FILE] [--ticks N] [--seed S] [--out DIR] [--dump T1,T2,...] [--trace FILE]\n");
        return 1;
    }

    std::string zipPath = argv[1];
    std::string scenarioPath;
    int ticks = 60;
    int ticksOverride = -1;
    int32_t seed = 1;
    bool seedOverride = false;
    std::string outDir;
    std::string traceFile;
    std::vector<int> dumpTicks;
    std::vector<ScenarioEvent> events;

    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--scenario" && i + 1 < argc) scenarioPath = argv[++i];
        else if (a == "--ticks" && i + 1 < argc) ticksOverride = std::atoi(argv[++i]);
        else if (a == "--seed" && i + 1 < argc) { seed = std::atoi(argv[++i]); seedOverride = true; }
        else if (a == "--out" && i + 1 < argc) outDir = argv[++i];
        else if (a == "--trace" && i + 1 < argc) traceFile = argv[++i];
        else if (a == "--dump" && i + 1 < argc) {
            std::stringstream ss(argv[++i]);
            std::string item;
            while (std::getline(ss, item, ',')) dumpTicks.push_back(std::atoi(item.c_str()));
        }
    }

    if (!scenarioPath.empty()) {
        int32_t sSeed = seed;
        int sTicks = ticks;
        if (!loadScenarioJson(scenarioPath, sSeed, sTicks, events)) {
            std::fprintf(stderr, "Failed to load scenario: %s\n", scenarioPath.c_str());
            return 1;
        }
        if (!seedOverride) seed = sSeed;
        ticks = sTicks;
    }
    if (ticksOverride > 0) ticks = ticksOverride;

    bb::ZipArchive pkg;
    std::string err;
    if (!bb::loadGamePackage(zipPath, pkg, err)) {
        std::fprintf(stderr, "Package load failed: %s\n", err.c_str());
        return 1;
    }
    bb::GameData game;
    if (!bb::loadGameData(pkg, game, err)) {
        std::fprintf(stderr, "Director load failed: %s\n", err.c_str());
        return 1;
    }

    bb::DirectorEngine engine(&game);
    bb::registerStaticRecompiledScripts(engine);
    engine.audio().setVirtualClock(true, 0.0);
    engine.setRandomSeed(seed);
    engine.startMovie();

    if (!outDir.empty()) std::filesystem::create_directories(outDir);
    std::ofstream trace;
    if (!traceFile.empty()) trace.open(traceFile);

    std::printf("Mode: %s | seed=%d | ticks=%d | events=%zu\n",
                engine.isUsingStaticRecomp() ? "STATIC-RECOMP" : "BYTECODE-VM",
                seed, ticks, events.size());

    // Group events by tick
    std::map<int, std::vector<ScenarioEvent>> byTick;
    for (const auto& ev : events) byTick[ev.tick].push_back(ev);

    double clock = 0.0;
    for (int t = 1; t <= ticks; ++t) {
        double prevClock = clock;
        clock += bb::DirectorEngine::kFrameMs;

        std::vector<bb::KeyTransition> kts;
        auto it = byTick.find(t);
        if (it != byTick.end()) {
            for (const auto& ev : it->second) {
                if (ev.type == "down") engine.queueMouseEvent(bb::MouseEvent::Type::Down, ev.x, ev.y);
                else if (ev.type == "up") engine.queueMouseEvent(bb::MouseEvent::Type::Up, ev.x, ev.y);
                else if (ev.type == "move") engine.setMousePos(ev.x, ev.y);
                else if (ev.type == "key") {
                    kts.push_back({prevClock + ev.subMs, ev.key, ev.down});
                }
            }
        }

        engine.runTick(clock, kts);

        if (trace) {
            trace << t << " f=" << engine.currentFrame() << " rng=" << engine.getRandomSeed();
            bb::LVal gv = engine.getGlobal("g");
            if (gv.kind == bb::LVal::Kind::Instance && gv.inst) {
                bb::LVal scr = engine.getSelfProp(gv.inst, "screen");
                if (scr.kind == bb::LVal::Kind::Instance && scr.inst) {
                    bb::LVal pl = engine.getSelfProp(scr.inst, "player");
                    bb::LVal en = engine.getSelfProp(scr.inst, "enemy");
                    if (pl.kind == bb::LVal::Kind::Instance && pl.inst &&
                        en.kind == bb::LVal::Kind::Instance && en.inst) {
                        auto pPos = engine.getSelfProp(pl.inst, "pos");
                        auto ePos = engine.getSelfProp(en.inst, "pos");
                        trace << " P=(" << (pPos.pt ? pPos.pt->locH : 0) << "," << (pPos.pt ? pPos.pt->locV : 0)
                              << " m=" << engine.getSelfProp(pl.inst, "currmove").toInt()
                              << " hp=" << engine.getSelfProp(pl.inst, "health").toInt()
                              << " d=" << engine.getSelfProp(pl.inst, "dir").toInt() << ")"
                              << " E=(" << (ePos.pt ? ePos.pt->locH : 0) << "," << (ePos.pt ? ePos.pt->locV : 0)
                              << " m=" << engine.getSelfProp(en.inst, "currmove").toInt()
                              << " hp=" << engine.getSelfProp(en.inst, "health").toInt()
                              << " d=" << engine.getSelfProp(en.inst, "dir").toInt() << ")";
                    }
                }
            }
            trace << "\n";
        }
        for (int dt : dumpTicks) {
            if (dt == t && !outDir.empty()) {
                char fn[512];
                std::snprintf(fn, sizeof(fn), "%s/t%04d_f%04d.png",
                              outDir.c_str(), t, engine.currentFrame());
                engine.stage().savePng(fn);
                std::printf("Saved %s (frame=%d, rng=%d)\n", fn, engine.currentFrame(), engine.getRandomSeed());
            }
        }
    }

    // Compute quick framebuffer FNV-1a hash for deterministic bytecode vs static-recomp parity check!
    uint64_t fbHash = 14695981039346656037ULL;
    for (uint32_t px : engine.stage().framebuffer()) {
        fbHash ^= px;
        fbHash *= 1099511628211ULL;
    }
    std::printf("Done: tick=%d frame=%d rng=%d fbHash=%016llx\n",
                ticks, engine.currentFrame(), engine.getRandomSeed(),
                static_cast<unsigned long long>(fbHash));
    return 0;
}
