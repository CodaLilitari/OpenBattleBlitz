#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "../src/extract/director_loader.hpp"
#include "../src/extract/rifx.hpp"
#include "../src/extract/zip_reader.hpp"
#include "../src/runtime/audio_mixer.hpp"
#include "../src/runtime/director_engine.hpp"
#include "../src/runtime/lingo_value.hpp"
#include "../src/runtime/stage.hpp"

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
    testLingoLiteralParser();
    testSha1AndVarint();
    testAncestorPropertyAndMethodDispatch();
    testAudioMixerVirtualClock();
    testBlendAndQuadMath();

    std::printf("OpenBattleBlitz unit tests: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
