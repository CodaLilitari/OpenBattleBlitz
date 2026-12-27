#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <sstream>
#include <vector>

#include "../src/extract/director_loader.hpp"
#include "../src/extract/rifx.hpp"
#include "../src/extract/zip_reader.hpp"
#include "../src/runtime/audio_mixer.hpp"
#include "../src/runtime/director_engine.hpp"
#include "../src/runtime/lingo_value.hpp"
#include "../src/runtime/stage.hpp"
#include "../src/platform/scenario.hpp"
#include "../src/platform/frame_comparison.hpp"
#include "../src/platform/input_time.hpp"
#include "../src/platform/live_input.hpp"

namespace {

int g_pass = 0;
int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { ++g_pass; } \
    else { \
        ++g_fail; \
        std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); \
    } \
} while (0)

void testDirectorRng() {
    bb::DirectorRng rng;
    // Published Projector/Dirapi samples, Kody Thach, tests/lingo.test.ts
    // at d59b3822d91453d255cc046413d1a77c1bb3e8f5. See tests/reference/LICENSE.txt.
    auto vector = [&](int seed, int range, std::initializer_list<int> samples) {
        rng.setSeed(seed);
        for (int expected : samples)
            CHECK(rng.random1(range) == expected, "published Director random(n) sample");
    };
    vector(12345, 10, {7,6,1,1,2,8,7,8,6,6,5,3,5,3,7,4,4,1,3,5,10,8,4,9});
    vector(-559038737, 1000, {294,49,933,405,462,596,762,659,444,670,270,391,855,405,231,303});
    vector(1, 7, {6,1,3,2,7,1,1,4,4,6,6,4});
    rng.setSeed(12345);
    CHECK(rng.getSeed() == 12345, "RNG initial seed stored");
    // Bit-exact Director MX 2004 Galois LFSR (poly 0xA3000000) step check
    int32_t r1 = rng.random1(100);
    // 12345 = 0x3039 (odd) -> (0x3039 >> 1) ^ 0xA3000000 = 0xA300181C = -1560274916
    CHECK(rng.getSeed() == -1560274916, "RNG LFSR step 1 bit-exact state");
    CHECK(r1 >= 1 && r1 <= 100, "random1(100) in range [1, 100]");

    rng.setSeed(0);
    CHECK(rng.getSeed() == 1, "RNG seed 0 normalizes to 1");

    // Verify deterministic repeatability across reset
    bb::DirectorRng a, b;
    a.setSeed(42);
    b.setSeed(42);
    for (int i = 0; i < 64; ++i) {
        CHECK(a.random2(-10, 10) == b.random2(-10, 10), "RNG deterministic sequence");
    }
}

void testLingoValuesAndMath() {
    // Round half away from zero
    CHECK(bb::lingoInteger(2.5) == 3, "lingoInteger(2.5) == 3");
    CHECK(bb::lingoInteger(-2.5) == -3, "lingoInteger(-2.5) == -3");
    CHECK(bb::lingoInteger(2.49) == 2, "lingoInteger(2.49) == 2");
    CHECK(bb::lingoInteger(-2.49) == -2, "lingoInteger(-2.49) == -2");

    // Integer vs float division
    auto d1 = bb::lingoDiv(bb::LVal::makeInt(7), bb::LVal::makeInt(2));
    CHECK(d1.isInt() && d1.i == 3, "7 / 2 == 3 (int)");
    auto d2 = bb::lingoDiv(bb::LVal::makeInt(-7), bb::LVal::makeInt(2));
    CHECK(d2.isInt() && d2.i == -3, "-7 / 2 == -3 (trunc toward 0)");
    auto d3 = bb::lingoDiv(bb::LVal::makeInt(7), bb::LVal::makeFloat(2.0));
    CHECK(d3.isFloat() && std::fabs(d3.f - 3.5) < 1e-9, "7 / 2.0 == 3.5");

    // Point arithmetic & mutability
    auto p1 = bb::LVal::makePoint(10.5, -4.0, true, false);
    auto p2 = bb::LVal::makePoint(2.0, 3.0, false, false);
    auto pSum = bb::lingoAdd(p1, p2);
    CHECK(pSum.kind == bb::LVal::Kind::Point && std::fabs(pSum.pt->locH - 12.5) < 1e-9 && std::fabs(pSum.pt->locV - (-1.0)) < 1e-9,
          "point addition");

    // Rect integer coercion & sub
    auto r1 = bb::LVal::makeRect(10.6, 20.4, 100.5, 200.5);
    CHECK(r1.rc->left == 11 && r1.rc->top == 20 && r1.rc->right == 101 && r1.rc->bottom == 201,
          "rect rounds coordinates half away from zero");

    // Case-insensitive string & symbol equality
    CHECK(bb::lingoEquals(bb::LVal::makeString("Robin"), bb::LVal::makeString("rObIn")), "case-insensitive string equality");
    CHECK(bb::lingoEquals(bb::LVal::makeSymbol("SPRITE_LOCZ_HUD_FG"), bb::LVal::makeSymbol("sprite_locz_hud_fg")),
          "case-insensitive symbol equality");
    CHECK(bb::lingoEquals(bb::LVal::makeVoid(), bb::LVal::makeInt(0)), "VOID == 0 in Director Lingo");

    // PropList keyed by ScriptInstance (Class_ObjectTable contract)
    auto pl = bb::LVal::makePropList();
    auto instA = std::make_shared<bb::ScriptInstance>();
    auto instB = std::make_shared<bb::ScriptInstance>();
    pl.plist->addProp(bb::LVal::makeInstance(instA), bb::LVal::makeInt(1));
    pl.plist->addProp(bb::LVal::makeInstance(instB), bb::LVal::makeInt(2));
    CHECK(pl.plist->get(bb::LVal::makeInstance(instA)).toInt() == 1, "PropList lookup instA");
    CHECK(pl.plist->get(bb::LVal::makeInstance(instB)).toInt() == 2, "PropList lookup instB");
    CHECK(pl.plist->get(bb::LVal::makeInstance(std::make_shared<bb::ScriptInstance>())).isVoid(),
          "PropList lookup absent instance returns Void");
}

void testLingoLiteralParser() {
    bb::InitVal iv;
    CHECK(bb::parseLingoLiteral("[#locZLayer: #SPRITE_LOCZ_GAME_TEXT, #vol: 100, #name: \"test\"]", iv),
          "parse behavior proplist literal");
    CHECK(iv.kind == bb::InitVal::Kind::PropList && iv.propList.size() == 3, "proplist has 3 entries");
    auto lv = bb::initValToLVal(iv);
    CHECK(lv.kind == bb::LVal::Kind::PropList, "converted to LVal PropList");
    CHECK(lv.plist->getByName("loczlayer").sLower == "sprite_locz_game_text", "symbol entry parsed");
    CHECK(lv.plist->getByName("vol").toInt() == 100, "int entry parsed");
    CHECK(lv.plist->getByName("name").s == "test", "string entry parsed");
}

void testSha1AndVarint() {
    // Standard SHA-1 test vector ("abc")
    const uint8_t abc[] = {'a', 'b', 'c'};
    CHECK(bb::computeSha1Hex(abc, 3) == "a9993e364706816aba3e25717850c26c9cd0d89d", "SHA-1('abc') matches FIPS 180-4");

    // Director Afterburner varint decoding
    const uint8_t vbytes[] = {0x81, 0x00}; // 128
    bb::ByteReader br(vbytes, sizeof(vbytes), false);
    uint32_t v = br.varint();
    CHECK(v == 128 && br.pos == 2, "Afterburner varint 0x81 0x00 == 128");
}

void testPointRelations() {
    using bb::LVal;
    bb::GameData game;
    game.score.stageWidth = game.score.stageHeight = game.score.frameCount = 1;
    auto& script = game.scripts.emplace_back();
    script.id = 0;
    script.names = {"result"};
    auto& h = script.handlers.emplace_back();
    bb::DirectorEngine engine(&game);
    auto compare = [&](uint8_t op, const LVal& a, const LVal& b) {
        // Two parameters, one relation, store global result and return.
        h.bytecode = {0x4B, 0, 0x4B, 8, op, 0x4F, 0, 0x01};
        engine.setGlobal("result", LVal::makeVoid());
        engine.callHandler(0, 0, nullptr, {a, b});
        return engine.getGlobal("result").toBool();
    };
    auto left = LVal::makePoint(160.75, 0, true, false);
    auto right = LVal::makePoint(253.25, 0, true, false);
    auto lower = LVal::makePoint(100, -1);
    auto crossed = LVal::makePoint(120, 1);
    CHECK(!compare(0x0D, right, left), "point to the right is not <= left");
    CHECK(!compare(0x11, left, right), "point to the left is not >= right");
    CHECK(compare(0x0D, left, right) && compare(0x11, right, left), "inclusive point relations");
    CHECK(!compare(0x0C, left, right) && !compare(0x10, right, left), "equal Y rules out strict order");
    CHECK(compare(0x0C, lower, left) && compare(0x10, left, lower), "both coordinates strictly ordered");
    CHECK(!compare(0x0D, crossed, left) && !compare(0x11, crossed, left), "crossed points unordered");
    CHECK(compare(0x0D, left, left) && compare(0x11, left, left), "same point <= and >=");
    CHECK(compare(0x0C, LVal::makeInt(-1), LVal::makeFloat(0.5)), "scalar order unchanged");
}

void testAncestorPropertyAndMethodDispatch() {
    // Build minimal synthetic GameData with Base (property animation, handler reset)
    // and Child (property ancestor, handler new/reset) to verify Director 8 ancestor semantics.
    bb::GameData game;
    game.score.stageWidth = 600;
    game.score.stageHeight = 400;
    game.score.frameCount = 1;

    bb::LingoScript base;
    base.id = 0;
    base.name = "Base";
    base.lowerName = "base";
    base.scriptType = bb::ScriptType::Parent;
    base.properties = {"animation", "val"};
    base.names = {"me", "animation", "val", "getVal"};
    // handler 0: getVal -> getProp val (0x4A 0x02), return (0x43 0x01? actually return via extCall)
    {
        bb::LingoHandler h;
        h.name = "getVal";
        h.lowerName = "getval";
        h.argNames = {"me"};
        // push getProp("val") [idx 2]; pushArgListNoRet 1; extCall "return"
        // Simpler: test via direct engine API + instantiate
        base.handlers.push_back(h);
        base.handlerByLowerName["getval"] = 0;
    }
    game.scripts.push_back(base);

    bb::LingoScript child;
    child.id = 1;
    child.name = "Child";
    child.lowerName = "child";
    child.scriptType = bb::ScriptType::Parent;
    child.properties = {"ancestor", "extra"};
    game.scripts.push_back(child);
    game.scriptByLowerName["base"] = 0;
    game.scriptByLowerName["child"] = 1;

    bb::DirectorEngine eng(&game);
    auto baseVal = eng.callExt("new", {bb::LVal::makeScriptRef(0)}, true);
    auto childVal = eng.callExt("new", {bb::LVal::makeScriptRef(1)}, true);
    CHECK(baseVal.kind == bb::LVal::Kind::Instance && childVal.kind == bb::LVal::Kind::Instance,
          "instantiated Base and Child");

    // Attach Base as Child's ancestor
    eng.setSelfProp(childVal.inst, "ancestor", baseVal);
    // Write inherited property `animation` (declared on Base, unassigned in Base::new) via Child
    eng.setObjProp(childVal, "animation", bb::LVal::makeInt(777));
    // Verify Base's slot received 777 (not shadowed onto Child!)
    CHECK(eng.getSelfProp(baseVal.inst, "animation").toInt() == 777,
          "writing unassigned inherited property writes ancestor's declared slot");
    CHECK(!childVal.inst->hasPropOwn("animation"),
          "child does not shadow ancestor's declared property slot");
    CHECK(eng.getObjProp(childVal, "animation").toInt() == 777,
          "reading inherited property through child returns 777");
}

void testLiveBehaviorList() {
    using bb::LVal;
    bb::GameData game;
    game.score.frameCount = 1;
    auto& s = game.scripts.emplace_back();
    s.id = 0;
    s.names = {"seen", "spriteNum"};
    auto& h = s.handlers.emplace_back();
    // Global "seen" records the channel at dispatch.
    h.bytecode = {0x4A, 1, 0x4F, 0, 0x01};
    s.handlerByLowerName["enterframe"] = 0;
    bb::DirectorEngine e(&game);
    auto sprite = LVal::makeSpriteRef(4);
    auto obj = std::make_shared<bb::ScriptInstance>();
    obj->scriptId = 0;
    auto list = e.getObjProp(sprite, "scriptInstanceList");
    e.callObj("append", {list, LVal::makeInstance(obj)}, false);
    CHECK(e.getObjProp(sprite, "scriptInstanceList").list->items.size() == 1, "append persists in sprite list");
    e.runTick(34);
    CHECK(e.getGlobal("seen").toInt() == 4, "dynamic behavior called with spriteNum");
    auto replacement = LVal::makeList();
    e.setObjProp(sprite, "scriptInstanceList", replacement);
    e.setGlobal("seen", LVal::makeInt(0));
    e.runTick(67);
    CHECK(!e.getGlobal("seen").toBool(), "detached behavior is no longer called");
    CHECK(e.getObjProp(sprite, "scriptInstanceList").list == replacement.list, "assigned list remains live");
    CHECK(list.list->items.size() == 1, "old list independent after replacement");
}

void testCastLinks() {
    using bb::LVal;
    bb::GameData game;
    auto& cast = game.castLibs.emplace_back();
    cast.number = 1;
    cast.name = "Test";
    cast.external = true;
    cast.initialFileName = "empty.cst";
    cast.fileName = "Test.cct";
    game.castLibByLowerName["test"] = 1;
    auto member = std::make_shared<bb::MemberData>();
    member->number = 1;
    cast.members[1] = cast.byLowerName["box"] = member;
    bb::DirectorEngine e(&game), other(&game);
    const auto lib = LVal::makeCastLibRef(1), key = LVal::makeString("Box");
    CHECK(!e.callExt("member", {key, lib}, true).mem, "placeholder hides decoded members");
    CHECK(!e.callExt("member", {key}, true).mem, "unqualified lookup skips placeholder");
    CHECK(e.getTheEntity(8, 2, lib).toInt() == 0, "placeholder has no members");
    e.setObjProp(lib, "fileName", LVal::makeString("data\\test.CCT"));
    CHECK(e.callExt("member", {key, LVal::makeString("TEST")}, true).mem == member, "link by basename");
    CHECK(e.callExt("member", {LVal::makeInt(1), lib}, true).mem == member, "numeric member of linked cast");
    CHECK(e.getTheEntity(8, 2, lib).toInt() == 1, "count after linking");
    CHECK(!e.callExt("member", {key, LVal::makeString("missing")}, true).mem, "no global fallback for bad cast");
    CHECK(!other.callExt("member", {key}, true).mem, "cast links are per engine");
    e.setObjProp(lib, "fileName", LVal::makeString("empty.cst"));
    CHECK(!e.callExt("member", {key}, true).mem, "unlink reinstates placeholder");
    e.setObjProp(lib, "fileName", LVal::makeString("Test.cct"));
    e.reset(&game);
    CHECK(!e.callExt("member", {key}, true).mem, "reset restores movie link");
}

void testFrameComparison() {
    bb::FrameComparison result;
    const uint32_t frame[] = {0xff010203, 0xffff0080, 0xff004455, 0xffaabbcc};
    unsigned char rgb[] = {1,2,3, 255,0,128, 0,68,85, 170,187,204};
    CHECK(!result.matches(), "empty capture cannot pass");
    result.compare(frame, rgb, 2, 1);
    CHECK(result.matches(), "compare RGB against ARGB, in pixel order");
    rgb[9] = 169;
    result.compare(frame, rgb, 2, 2);
    rgb[9] = 170;
    result.compare(frame, rgb, 2, 3);
    std::ostringstream log;
    result.write(log);
    CHECK(!result.matches(), "one channel off by one survives later agreement");
    CHECK(log.str().find(R"("differentFrames":1,"differentPixels":1,"first":{"tick":2,"x":1,"y":1)") !=
          std::string::npos, "first differing RGB pixel recorded");
    bool skipped = false;
    try { result.compare(frame, rgb, 2, 5); } catch (const std::runtime_error&) { skipped = true; }
    CHECK(skipped, "reject skipped frame");
}

void testFrameClock() {
    using bb::DirectorEngine;
    CHECK(DirectorEngine::frameTimeMs(0) == 0, "clock at movie start");
    CHECK(DirectorEngine::frameTimeMs(12) == 400, "first accumulated-clock error");
    CHECK(DirectorEngine::frameTimeMs(2490) == 83000, "long replay clock");
    CHECK(DirectorEngine::frameTimeMs(5436) == 181200, "second unlock replay clock");
    bool exact = true;
    for (int i = 1; i <= 30 * 60 * 60 * 24; ++i) {
        const auto start = DirectorEngine::frameTimeMs(i - 1);
        const auto end = DirectorEngine::frameTimeMs(i);
        exact &= int64_t(end) == int64_t(i) * 1000 / 30 &&
                 int64_t(start + 5.0) == int64_t(i - 1) * 1000 / 30 + 5 && end > start;
    }
    CHECK(exact, "24 h of frame boundaries and 5 ms key edges match the rational clock");
}

void testLiveInput() {
    bb::GameData game;
    game.score.frameCount = 1;
    bb::DirectorEngine engine(&game);
    bb::FrameSchedule schedule(1000.0);
    bb::LiveInput input;
    auto tick = [&](double wallNow) {
        const int done = engine.frameTickCount();
        double due = schedule.deadline(done, wallNow);
        auto events = input.take(engine, due);
        engine.runTick(bb::DirectorEngine::frameTimeMs(done + 1), events);
        return events;
    };
    CHECK(tick(1000).empty(), "first tick is immediate");
    // Three pending deadlines at 1033.333, 1066.667 and 1100 ms. Draining
    // everything together would apply P one tick early and lose its hold.
    input.keyboard(35, true, 1040);
    input.keyboard(35, false, 1087);
    CHECK(tick(1110).empty() && !engine.isKeyPressed(35), "a delayed frame cannot take a future press");
    auto press = tick(1110);
    CHECK(press.size() == 1 && press.front().down && engine.isKeyPressed(35), "press at its own deadline");
    auto release = tick(1110);
    CHECK(release.size() == 1 && !release.front().down && !engine.isKeyPressed(35), "release after catch-up");
    CHECK(press.size() == 1 && release.size() == 1 &&
          std::abs(release.front().timeMs - press.front().timeMs - 47.0) < 1e-8, "preserve 47 ms hold");

    input.controller(6, true, 1103);
    input.keyboard(6, true, 1110);
    input.controller(6, false, 1111);
    input.keyboard(6, true, 1112);
    input.keyboard(6, false, 1124);
    auto tap = tick(1134);
    CHECK(tap.size() == 2 && tap.front().down && !tap.back().down &&
          std::abs(tap[1].timeMs - tap[0].timeMs - 21.0) < 1e-8, "merged sources preserve a 21 ms tap");

    input.keyboard(0, true, 1140);
    input.controller(0, true, 1142);
    input.release(1148);
    input.release(1149);
    auto focus = tick(1167);
    CHECK(focus.size() == 2 && focus[0].macCode == 0 && !engine.isKeyPressed(0), "focus releases a shared key once");

    input.keyboard(7, true, 1168);
    input.keyboard(7, false, 4000);
    auto resumed = tick(4000);
    CHECK(resumed.size() == 2 && !engine.isKeyPressed(7), "release survives a long suspension");
    CHECK(std::abs(schedule.deadline(engine.frameTickCount(), 4000) - 4033.333333333333) < 1e-8,
          "a long suspension does not trigger a replay burst");
}

void testCoverageAndPolling() {
    CHECK(bb::eventTimeMs(100.5, 100, 85) == 85.5, "queued key uses event timestamp");
    CHECK(bb::eventTimeMs(100, 4, 0xfffffffeU) == 94, "32-bit event clock wrap");
    CHECK(bb::eventTimeMs(100, 2, 3) == 100, "future timestamp clamped");
    bb::GameData game;
    game.score.frameCount = 1;
    auto& script = game.scripts.emplace_back();
    script.id = 0;
    script.handlers.resize(2);
    bb::DirectorEngine e(&game);
    auto compiled = [](bb::DirectorEngine&, std::shared_ptr<bb::ScriptInstance>,
                       const std::vector<bb::LVal>&) { return bb::LVal::makeInt(7); };
    e.registerStaticHandler(0, 0, compiled);
    e.registerStaticHandler(0, 2, compiled);
    CHECK(!e.handlerCoverage().complete(), "right count but wrong handler IDs");
    CHECK(e.callHandler(0, 0, nullptr, {}).toInt() == 7, "static dispatch");
    e.callHandler(0, 1, nullptr, {});
    CHECK(e.staticCalls() == 1 && e.bytecodeCalls() == 1, "VM fallback counted");
    e.registerStaticHandler(0, 2, nullptr);
    e.registerStaticHandler(0, 1, compiled);
    CHECK(e.handlerCoverage().complete(), "exact static registration");
    e.runTick(34, {{4, 6, true}, {8, 6, false}, {12, 7, true}});
    CHECK(!e.isKeyPressed(6) && e.isKeyPressed(7), "key states settle even without a polling handler");
}

void testScenario() {
    bb::Scenario input;
    std::string error;
    auto parse = [&](std::string s) { return bb::parseScenario(s, input, error); };
    CHECK(parse(R"({"events":[{"tick":1,"type":"key","key":"ArrowLeft","down":true}]})"), "parse left");
    auto canonical = input.canonicalJson();
    CHECK(parse(R"({"events":[{"type":"key","tick":1,"down":true,"key":"\u004ceft"}]})") &&
          input.canonicalJson() == canonical && input.events.at(0).key == 123, "reordered escaped key");
    CHECK(parse(R"({"events":[{"tick":1,"type":"key","key":123,"down":true}]})") &&
          input.canonicalJson() == canonical, "numeric key is not a field name");
    CHECK(parse(canonical) && input.canonicalJson() == canonical, "canonical input round trip");
    for (auto invalid : {R"({"events":[)", R"({"events":[]}{})", R"({})",
                         R"({"events":null})", R"({"events":[],"events":[]})",
                         R"({"ticks":0,"events":[]})", R"({"ticks":1.5,"events":[]})",
                         R"({"ticks":2,"events":[{"tick":3,"type":"move","x":0,"y":0}]})",
                         R"({"events":[{"tick":1,"type":"down","x":0}]})",
                         R"({"events":[{"tick":1,"type":"key","key":"typo","down":true}]})",
                         R"({"events":[{"tick":1,"type":"key","key":256,"down":false}]})",
                         R"({"events":[{"tick":1,"type":"key","key":0,"down":"false"}]})",
                         R"({"events":[{"tick":1,"type":"key","key":0,"down":true,"subMs":34}]})",
                         R"({"events":[{"tick":1,"type":"key","key":0,"key":1,"down":true}]})",
                         R"({"events":[{"tick":1,"type":"move","x":0,"y":0,"extra":0}]})"}) {
        CHECK(!parse(invalid) && !error.empty(), invalid);
        CHECK(input.canonicalJson() == canonical, "invalid parse leaves result intact");
    }
    CHECK(parse(R"({"seed":-1,"ticks":1,"events":[{"tick":1,"type":"key","key":0,"down":false,"subMs":0.5}]})")
          && input.seed == -1 && input.events.at(0).key == 0 && input.events.at(0).subMs == 0.5,
          "A is a valid key and fractional key times survive");
    bb::ZipArchive pkg;
    bb::GameData game;
    pkg.files["game.dcr"] = {1};
    CHECK(!bb::loadGameData(pkg, game, error) && error.find("dirapi.dll") != std::string::npos &&
          error.find("char_beastboy.cct") != std::string::npos, "reports multiple missing dependencies");
}

void testAudioMixerVirtualClock() {
    bb::AudioMixer mixer;
    mixer.setVirtualClock(true, 100.0);
    auto mem = std::make_shared<bb::MemberData>();
    mem->type = bb::MemberType::Sound;
    mem->sound = std::make_shared<bb::SoundData>();
    mem->sound->sampleRate = 22050;
    mem->sound->sampleCount = 22050; // 1.0 second
    mem->sound->decoded = true;
    mem->sound->pcm.assign(22050, 1000);

    mixer.play(1, mem);
    CHECK(mixer.isBusy(1), "sound channel busy right after play");
    mixer.updateVirtualClock(600.0);
    CHECK(mixer.isBusy(1), "sound channel still busy at +500ms");
    mixer.updateVirtualClock(1200.0);
    CHECK(!mixer.isBusy(1), "sound channel finished after duration");
}

void testAudioVolumeSteps() {
    bb::AudioMixer mixer;
    auto mem = std::make_shared<bb::MemberData>();
    mem->type = bb::MemberType::Sound;
    mem->sound = std::make_shared<bb::SoundData>();
    auto& sound = *mem->sound;
    sound.decoded = true;
    sound.sampleRate = bb::AudioMixer::kOutputRate;
    sound.sampleCount = 64;
    for (int i = 0; i < 32; ++i) {
        sound.pcm.push_back(10000);
        sound.pcm.push_back(-10000);
    }
    mixer.play(1, mem);
    // DirectSound calls in the Projector title and fight fades. A script
    // reads back its exact setting even when adjacent levels sound identical.
    auto check = [&](int requested, int stored, int amplitude) {
        mixer.setVolume(1, requested);
        int16_t output[4]{};
        mixer.mixStereoS16(output, 2);
        CHECK(mixer.getVolume(1) == stored, "volume readback stays in Director units");
        CHECK(output[0] == amplitude && output[1] == amplitude &&
              output[2] == -amplitude && output[3] == -amplitude,
              "both channels follow Projector volume steps");
    };
    check(300, 255, 10000);
    check(179, 179, 6309); // -4 dB
    check(163, 163, 6309);
    check(156, 156, 5623); // -5 dB
    check(153, 153, 5623);
    check(127, 127, 4466); // -7 dB
    check(56, 56, 1995);   // -14 dB
    check(26, 26, 1000);   // -20 dB
    check(3, 3, 112);      // -39 dB
    check(-1, 0, 0);
    CHECK(mixer.isBusy(1), "zero volume does not stop playback");
    mixer.reset();
    mixer.play(1, mem);
    int16_t output[2]{};
    mixer.mixStereoS16(output, 1);
    CHECK(mixer.getVolume(1) == 255 && output[0] == 10000, "reset restores unity gain");
}

void testAudioLoopBoundary() {
    bb::AudioMixer mixer;
    auto mem = std::make_shared<bb::MemberData>();
    mem->type = bb::MemberType::Sound;
    mem->sound = std::make_shared<bb::SoundData>();
    auto& sound = *mem->sound;
    sound.decoded = true;
    sound.loop = true;
    sound.sampleRate = 22050;
    sound.sampleCount = 126;
    sound.pcm.resize(126);
    sound.pcm.front() = 2000;
    sound.pcm[110] = 6000;
    sound.pcm[111] = 10000;
    std::vector<int16_t> buffer(448 * 2);

    // 126 samples are 5.71 ms. The first sample crossing 5 ms is #111.
    mixer.play(1, mem);
    mixer.mixStereoS16(buffer.data(), 448);
    CHECK(buffer[2*220] == 6000 && buffer[2*221] == 4000, "interpolate across the loop seam");
    CHECK(buffer[2*222] == 2000 && buffer[2*444] == 2000, "repeat at the whole-millisecond boundary");
    mixer.play(1, mem);
    mixer.setMuted(true);
    mixer.mixStereoS16(buffer.data(), 444);
    mixer.setMuted(false);
    mixer.mixStereoS16(buffer.data(), 1);
    CHECK(buffer[0] == 2000 && mixer.isBusy(1), "muted loops retain phase");

    // Trimming a repeat must never alter the shared source or a one-shot.
    mixer.stop(1);
    sound.loop = false;
    mixer.play(1, mem);
    mixer.mixStereoS16(buffer.data(), 223);
    CHECK(buffer[2*222] == 10000 && mixer.isBusy(1), "one-shot retains its full decoded tail");
    mixer.mixStereoS16(buffer.data(), 29);
    CHECK(!mixer.isBusy(1), "one-shot still ends at its source sample count");

    sound.loop = true;
    sound.sampleCount = 10;
    sound.pcm.resize(10);
    mixer.play(1, mem);
    mixer.mixStereoS16(buffer.data(), 21);
    CHECK(buffer[2*20] == 2000 && mixer.isBusy(1), "a sub-millisecond loop stays nonempty");

    // Discriminate rounding on the output clock from always rounding up
    // on the source clock. At 4 ms the output covers 176 frames (88 input).
    mixer.stop(1);
    sound.sampleCount = 101;
    sound.pcm.resize(101);
    mixer.play(1, mem);
    mixer.mixStereoS16(buffer.data(), 177);
    CHECK(buffer[2*176] == 2000, "round output time before aligning the source boundary");
}

void testAudioOutputLoss() {
    bb::AudioMixer mixer;
    auto sound = [](bool loop) {
        auto mem = std::make_shared<bb::MemberData>();
        mem->type = bb::MemberType::Sound;
        mem->sound = std::make_shared<bb::SoundData>();
        mem->sound->sampleRate = 22050;
        mem->sound->sampleCount = 22050;
        mem->sound->loop = loop;
        mem->sound->decoded = true;
        mem->sound->pcm.assign(22050, 1024);
        return mem;
    };
    auto hit = sound(false);
    mixer.play(1, hit);
    mixer.play(2, sound(true));
    mixer.play(3, hit);
    mixer.stop(3);
    std::vector<int16_t> buffer(2 * 11025);
    mixer.mixStereoS16(buffer.data(), 11025);
    CHECK(buffer.front() == 2048 && buffer.back() == 2048, "both channels mix before device loss");
    mixer.setMuted(true);
    mixer.mixStereoS16(buffer.data(), 11025);
    CHECK(std::all_of(buffer.begin(), buffer.end(), [](int16_t v) { return v == 0; }),
          "muting silences the buffer while its clock advances");

    // Two quarter-second buffers have played. Losing the output must preserve
    // the half second remaining, even in a muted game.
    mixer.setVirtualClock(true, 3750.0);
    CHECK(mixer.isBusy(1) && mixer.isBusy(2) && !mixer.isBusy(3), "loss preserves channel activity");
    mixer.updateVirtualClock(4249.0);
    CHECK(mixer.isBusy(1), "last millisecond of interrupted sound remains busy");
    mixer.updateVirtualClock(4250.0);
    CHECK(!mixer.isBusy(1), "interrupted non-looping sound finishes on time");
    mixer.play(3, hit);
    mixer.updateVirtualClock(5249.0);
    CHECK(mixer.isBusy(3), "new sound uses the virtual timeline");
    mixer.updateVirtualClock(500000.0);
    CHECK(mixer.isBusy(2) && !mixer.isBusy(3), "loop survives virtual handoff until explicitly stopped");
    mixer.stop(2);
    CHECK(!mixer.isBusy(2), "stop releases a loop after device loss");
}

void testBlendAndQuadMath() {
    CHECK(bb::blendPctToRaw(100) == 0, "blend 100% -> raw 0");
    CHECK(bb::blendPctToRaw(0) == 255, "blend 0% -> raw 255");
    CHECK(bb::blendPctToRaw(50) == 128, "blend 50% -> raw 128");
    CHECK(bb::blendRawToLevel(0) == 256, "raw 0 -> level 256");
    CHECK(bb::blendRawToLevel(255) == 0, "raw 255 -> level 0");
}

} // namespace

int main() {
    testDirectorRng();
    testLingoValuesAndMath();
    testPointRelations();
    testLingoLiteralParser();
    testSha1AndVarint();
    testAncestorPropertyAndMethodDispatch();
    testLiveBehaviorList();
    testCastLinks();
    testFrameComparison();
    testFrameClock();
    testLiveInput();
    testCoverageAndPolling();
    testScenario();
    testAudioMixerVirtualClock();
    testAudioVolumeSteps();
    testAudioLoopBoundary();
    testAudioOutputLoss();
    testBlendAndQuadMath();

    std::printf("OpenBattleBlitz unit tests: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
