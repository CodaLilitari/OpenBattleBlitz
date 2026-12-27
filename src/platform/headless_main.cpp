#include "replay_trace.hpp"
#include "frame_comparison.hpp"
#include "scenario.hpp"
#include "../extract/director_loader.hpp"
#include "../extract/zip_reader.hpp"
#include "../runtime/director_engine.hpp"
#include "../runtime/enhancements.hpp"

#include <array>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;

int integer(const std::string& arg) {
    int value = 0;
    const auto* end = arg.data() + arg.size();
    auto [p, ec] = std::from_chars(arg.data(), end, value);
    if (ec != std::errc{} || p != end) throw std::invalid_argument("Invalid integer: " + arg);
    return value;
}

bb::Scenario readScenario(const std::string& path) {
    bb::Scenario input;
    std::string error;
    if (!bb::loadScenario(path, input, error)) throw std::runtime_error(path + ": " + error);
    return input;
}

bool sameFile(const std::string& a, const std::string& b) {
    if (a.empty() || b.empty()) return false;
    std::error_code ec;
    return fs::absolute(a).lexically_normal() == fs::absolute(b).lexically_normal() ||
           fs::equivalent(a, b, ec);
}

int run(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--inspect-scenario") {
        std::cout << readScenario(argv[2]).canonicalJson() << '\n';
        return 0;
    }
    if (argc < 2 || std::string(argv[1]) == "--help") {
        std::puts("bb_headless <zip|directory|game.dcr> [--scenario FILE] [--ticks N] [--seed N]\n"
                  "    [--trace FILE] [--trace-json FILE] [--require-reference] [--require-static]\n"
                  "    [--check-data] [--dump 1,30,60 --out DIR] [--compare-frames DIR]\n"
                  "    [--hd] [--textures DIR] [--sounds DIR] [--mix-audio] [--list-assets]\n"
                  "bb_headless --inspect-scenario FILE");
        return argc < 2 ? 1 : 0;
    }

    const std::string package = argv[1];
    std::string scenarioPath, textPath, jsonPath, outDir, framesDir;
    int ticks = 0, seed = 0;
    bool overrideSeed = false, requireReference = false, requireStatic = false, checkData = false;
    bb::EnhancementOptions options;
    bool list = false, mix = false;
    std::vector<int> dumpTicks;
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        auto value = [&]() -> std::string {
            if (++i >= argc || !*argv[i]) throw std::invalid_argument("Missing value for " + arg);
            return argv[i];
        };
        if (arg == "--scenario") scenarioPath = value();
        else if (arg == "--trace") textPath = value();
        else if (arg == "--trace-json") jsonPath = value();
        else if (arg == "--out") outDir = value();
        else if (arg == "--compare-frames") framesDir = value();
        else if (arg == "--require-reference") requireReference = true;
        else if (arg == "--require-static") requireStatic = true;
        else if (arg == "--check-data") checkData = true;
        else if (arg == "--list-assets") list = true;
        else if (arg == "--hd") options.hd = true;
        else if (arg == "--mix-audio") mix = true;
        else if (arg == "--sounds" || arg == "--textures") {
            std::string unused, why;
            if (!bb::playerArguments({arg,value()}, unused, options, why))
                throw std::invalid_argument(why);
        }
        else if (arg == "--seed") { seed = integer(value()); overrideSeed = true; }
        else if (arg == "--ticks") {
            ticks = integer(value());
            if (ticks < 1) throw std::invalid_argument("--ticks must be positive");
        } else if (arg == "--dump") {
            std::stringstream ss(value());
            std::string token;
            while (std::getline(ss, token, ',')) dumpTicks.push_back(integer(token));
        } else throw std::invalid_argument("Unknown option: " + arg);
    }
    if (!framesDir.empty()) {
        if (jsonPath.empty() || scenarioPath.empty() || !outDir.empty() || !dumpTicks.empty())
            throw std::invalid_argument("--compare-frames needs --scenario and --trace-json, without --dump or --out");
        if (!fs::is_directory(framesDir)) throw std::invalid_argument("Missing frame directory");
        // Never truncate a capture (also covers hard links and alternate names).
        if (fs::exists(jsonPath) || (!textPath.empty() && fs::exists(textPath)))
            throw std::invalid_argument("Use fresh trace files for a frame comparison");
    }
    if (list && checkData) throw std::invalid_argument("Use --list-assets separately");
    if ((list || checkData) && (!scenarioPath.empty() || !textPath.empty() || !jsonPath.empty() || ticks ||
                      overrideSeed || !dumpTicks.empty() || !outDir.empty()))
        throw std::invalid_argument("Asset inspection cannot run a replay");
    if (!options.textures.empty() || !options.sounds.empty()) {
        for (const auto& path : {jsonPath,textPath})
            if (!path.empty() && fs::exists(path))
                throw std::invalid_argument("Use fresh trace files when loading a pack");
    }
    mix = mix || !options.sounds.empty();

    auto input = scenarioPath.empty() ? bb::Scenario{} : readScenario(scenarioPath);
    if (overrideSeed) input.seed = seed;
    if (ticks) {
        input.ticks = ticks;
        std::erase_if(input.events, [ticks](const auto& ev) { return ev.tick > ticks; });
    }
    // Director's millisecond clock is a signed 32-bit integer.
    if (input.ticks >= std::numeric_limits<int32_t>::max() / bb::DirectorEngine::kFrameMs)
        throw std::invalid_argument("Duration exceeds the Director clock range");
    if (sameFile(jsonPath, textPath)) throw std::invalid_argument("Use distinct trace files");
    for (const auto& path : {jsonPath, textPath})
        if (sameFile(path, scenarioPath) || sameFile(path, package))
            throw std::invalid_argument("Trace would overwrite an input file");
    if (outDir.empty() && !dumpTicks.empty()) throw std::invalid_argument("--dump requires --out");
    for (int dt : dumpTicks)
        if (dt < 1 || dt > input.ticks) throw std::invalid_argument("--dump tick outside replay");

    bb::ZipArchive pkg;
    bb::GameData game;
    std::string err;
    if (!bb::loadGamePackage(package, pkg, err) || !bb::loadGameData(pkg, game, err))
        throw std::runtime_error("Cannot load package: " + err);
    if (pkg.usesFile(jsonPath) || pkg.usesFile(textPath))
        throw std::invalid_argument("Trace would overwrite a game file");
    for (const auto& warning : game.warnings) std::cerr << "Warning: " << warning << '\n';
    if (requireReference && !game.referenceData) throw std::runtime_error("Reference data required");

    if (!bb::loadEnhancements(game, options, err)) throw std::runtime_error(err);
    if (list) {
        bb::listAssets(game,std::cout);
        return 0;
    }
    bb::DirectorEngine engine(&game);
    bb::registerStaticRecompiledScripts(engine);
    const auto coverage = engine.handlerCoverage();
    std::cout << "Data: " << game.contentSha1 << (game.referenceData ? " reference" : " modified")
              << " | static handlers=" << coverage.matched << "/" << coverage.expected
              << " | registered=" << coverage.registered << '\n';
    if (requireStatic && !coverage.complete())
        throw std::runtime_error("Missing or mismatched static handlers for these game files");
    if (options.hd || game.soundCount)
        std::cout << "Display scale=" << engine.stage().displayScale(options.hd)
                  << " textures=" << game.textureCount << " sounds=" << game.soundCount
                  << " | trace and comparisons use the original stage\n";
    if (checkData) return 0;

    std::ofstream text, json;
    auto open = [](std::ofstream& stream, const std::string& path) {
        if (path.empty()) return;
        stream.open(path, std::ios::binary);
        if (!stream) throw std::runtime_error("Cannot write trace: " + path);
    };
    open(text, textPath);
    open(json, jsonPath);
    if (!outDir.empty()) fs::create_directories(outDir);
    std::cout << "Mode: " << bb::executionMode(engine) << " | seed=" << input.seed
              << " | ticks=" << input.ticks << " | events=" << input.events.size() << '\n';
    engine.audio().setVirtualClock(!mix, 0.0);
    std::array<int16_t,2*(bb::AudioMixer::kOutputRate/30)> samples{};
    uint64_t mixHash=14695981039346656037ULL, nonzero=0;
    engine.setRandomSeed(input.seed);
    engine.startMovie();
    if (json.is_open()) bb::startTrace(json, engine, input);

    bb::FrameComparison comparison;
    std::map<int, std::vector<bb::ScenarioEvent>> byTick;
    for (const auto& ev : input.events) byTick[ev.tick].push_back(ev);
    for (int tick = 1; tick <= input.ticks; ++tick) {
        const double start = bb::DirectorEngine::frameTimeMs(tick - 1);
        const double clock = bb::DirectorEngine::frameTimeMs(tick);
        std::vector<bb::KeyTransition> keys;
        if (auto it = byTick.find(tick); it != byTick.end()) {
            for (const auto& ev : it->second) {
                if (ev.type == "move") engine.setMousePos(ev.x, ev.y);
                else if (ev.type == "key") keys.push_back({std::min(start + ev.subMs, clock), ev.key, ev.down});
                else engine.queueMouseEvent(ev.type == "down" ? bb::MouseEvent::Type::Down :
                                            bb::MouseEvent::Type::Up, ev.x, ev.y);
            }
        }
        std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) {
            return a.timeMs < b.timeMs;
        });
        engine.runTick(clock, keys);
        if (mix) {
            engine.audio().mixStereoS16(samples.data(),int(samples.size()/2));
            for (int16_t s : samples) {
                mixHash = (mixHash ^ uint16_t(s))*1099511628211ULL;
                nonzero += s!=0;
            }
        }
        if (!framesDir.empty()) comparison.check(framesDir, engine.stage(), tick);
        if (json.is_open() || text.is_open()) {
            bb::traceTick(json.is_open() ? &json : nullptr, text.is_open() ? &text : nullptr, engine);
            if (!json || !text) throw std::runtime_error("Trace write failed at tick " + std::to_string(tick));
        }
        if (std::find(dumpTicks.begin(), dumpTicks.end(), tick) != dumpTicks.end()) {
            char name[64];
            std::snprintf(name, sizeof(name), "t%04d_f%04d.png", tick, engine.currentFrame());
            auto path = (fs::path(outDir) / name).string();
            if ((options.hd || !options.sounds.empty()) && fs::exists(path))
                throw std::invalid_argument("Use fresh frame paths for enhanced runs");
            if (!engine.stage().savePng(path,options.hd)) throw std::runtime_error("Cannot write " + path);
            std::cout << "Saved " << path << '\n';
        }
    }
    if (json.is_open()) {
        bb::endTrace(json, engine, framesDir.empty() ? nullptr : &comparison);
        json.close();
    }
    if (text.is_open()) text.close();
    if (!json || !text) throw std::runtime_error("Trace finalization failed");
    if (requireStatic && (!engine.staticCalls() || engine.bytecodeCalls()))
        throw std::runtime_error("Static execution requirement failed");
    if (!framesDir.empty()) {
        std::cout << "RGB comparison: ";
        comparison.write(std::cout);
        std::cout << '\n';
        if (!comparison.matches()) return 1;
    }
    if (mix) std::printf("Mixer: nonzero=%llu sampleHash=%016llx\n",
                         static_cast<unsigned long long>(nonzero), static_cast<unsigned long long>(mixHash));
    std::printf("Done: tick=%d frame=%d rng=%d fbHash=%016llx\n",
                input.ticks, engine.currentFrame(), engine.getRandomSeed(),
                static_cast<unsigned long long>(bb::frameHash(engine)));
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "bb_headless: " << e.what() << '\n';
        return 1;
    }
}
