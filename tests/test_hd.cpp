// Exercise opt-in packs without any copyrighted game files or an audio device.
#include "runtime/enhancements.hpp"
#include "runtime/audio_mixer.hpp"
#include "runtime/stage.hpp"
#include "third_party/stb_image_write.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace bb;

namespace {
int checks = 0;
void expect(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
    ++checks;
}

void makeWave(const fs::path& file, int frames, int rate = 44100) {
    std::ofstream out(file, std::ios::binary);
    auto write = [&](uint32_t n, int count) {
        for (int i = 0; i < count; ++i) out.put(char(n >> (8 * i)));
    };
    out << "RIFF"; write(36 + 2 * frames, 4); out << "WAVEfmt "; write(16, 4);
    write(1, 2); write(1, 2); write(rate, 4); write(rate * 2, 4); write(2, 2); write(16, 2);
    out << "data"; write(2 * frames, 4);
    for (int i = 0; i < frames; ++i) write(500 + i, 2);
}

void test(const fs::path& dir) {
    GameData g;
    g.contentSha1 = std::string(40, 'b');
    g.score.stageWidth = 5;
    g.score.stageHeight = 4;
    g.castLibs.resize(1);
    g.castLibs[0].number = 1;
    auto add = [&](int n, MemberType type) {
        auto m = std::make_shared<MemberData>();
        m->castLib = 1;
        m->number = n;
        m->type = type;
        g.castLibs[0].members[n] = m;
        return m;
    };
    auto art = add(1, MemberType::Bitmap);
    art->bitmap = std::make_shared<BitmapData>();
    art->width = art->bitmap->width = 2;
    art->height = art->bitmap->height = 1;
    art->bitmap->pixels = {0xff111111, 0xffffffff};
    auto fx = add(2, MemberType::Sound);
    fx->sound = std::make_shared<SoundData>();
    auto& sound = *fx->sound;
    sound.sampleRate = 22050;
    sound.sampleCount = 4;
    sound.decoded = true;
    sound.pcm = {10,20,30,40};
    auto top = add(3, MemberType::Shape);
    top->width = top->height = 1;

    std::string path, why;
    EnhancementOptions opts;
    expect(playerArguments({"--sounds","my sounds","data.zip","--textures","textures"},path,opts,why)
           && opts.hd && opts.textures=="textures" && opts.sounds=="my sounds" && path=="data.zip",
           "independent player arguments in any order");
    expect(!playerArguments({"--textures","again"},path,opts,why), "duplicate argument");
    path.clear();
    opts={};
    expect(!playerArguments({"--sounds","--hd"},path,opts,why),"missing argument value");
    expect(!playerArguments({"--typo"},path,opts,why),"unknown argument");

    EnhancementOptions both;
    both.textures = both.sounds = dir.string();
    std::string error;
    auto load = [&] { return loadEnhancements(g, both, error); };
    expect(!load(), "missing requested manifest");
    const std::string key = " " + g.contentSha1;
    auto textureList = [&](std::string rows) {
        std::ofstream(dir/"textures.txt") << "OBB-TEXTURES-1" << key << " 2\n" << rows;
    };
    auto soundList = [&](std::string rows) {
        std::ofstream(dir/"sounds.txt") << "OBB-SOUNDS-1" << key << "\n" << rows;
    };
    const unsigned char pixels[] = {
        255,0,0,255, 0,255,0,255, 0,0,255,0, 0,0,255,128,
        0,0,255,255, 255,255,0,255, 0,0,255,0, 0,0,255,0
    };
    auto png = [&](int w) {
        expect(stbi_write_png((dir/"1-1.png").string().c_str(), w, 2, 4, pixels, 16), "fixture PNG");
    };
    textureList("1 1\n");
    makeWave(dir/"1-2.wav",8);
    soundList("1 2\n");
    expect(!load(),"missing declared texture");
    png(2);
    expect(!load(),"mismatched PNG width");
    png(4);
    textureList("1 1\n1 1\n");
    expect(!load(),"duplicate asset");
    textureList("1 2\n");
    expect(!load(),"wrong type");
    textureList("1 1\n");
    std::ofstream(dir/"sounds.txt") << "OBB-SOUNDS-1 " << std::string(40,'c') << "\n1 2\n";
    expect(!load(),"wrong content identity");
    soundList("1 2\n");
    makeWave(dir/"1-2.wav",7);
    expect(!load(),"short audio");
    makeWave(dir/"1-2.wav",8,48000);
    expect(!load(),"wrong rate");
    makeWave(dir/"1-2.wav",8);
    fs::resize_file(dir/"1-2.wav",49);
    expect(!load(),"truncated audio");
    expect(!art->bitmap->texture && sound.hdPcm.empty(),"bad pack committed an earlier replacement");
    makeWave(dir/"1-2.wav",8);
    if (!load()) throw std::runtime_error(error);
    expect(g.textureCount==1 && g.soundCount==1,"loaded counts");
    expect(sound.pcm[0]==10 && sound.hdPcm.size()==8 && sound.hdPcm[7]==507,"PCM preserved");
    AudioMixer mixer;
    mixer.play(1,fx);
    int16_t buf[16] = {};
    mixer.mixStereoS16(buf,3);
    expect(buf[0]==500 && buf[1]==500 && buf[4]==502,"enhanced samples");
    mixer.setEnhanced(false);
    mixer.mixStereoS16(buf,1);
    expect(buf[0]>490 && buf[0]<503,"switch begins without a discontinuity");
    mixer.setEnhanced(true);
    mixer.setMuted(true);
    mixer.mixStereoS16(buf,3);
    expect(mixer.isBusy(1) && buf[0]==0,"muted progress");
    mixer.setMuted(false);
    mixer.mixStereoS16(buf,1);
    expect(buf[0]==507 && !mixer.isBusy(1),"same final frame");

    mixer.setEnhanced(false);
    mixer.play(1,fx);
    mixer.mixStereoS16(buf,4);
    expect(buf[0]==10 && buf[6]==25,"original samples remain available");
    mixer.stop(1);
    sound.loop=true;
    mixer.setEnhanced(true);
    mixer.play(1,fx);
    mixer.setEnhanced(false);
    std::vector<int16_t> fade(512);
    mixer.mixStereoS16(fade.data(),256);
    expect(fade[0]>490 && fade[510]==25 && mixer.isBusy(1),"exact phase after fading to original");
    mixer.setEnhanced(true);
    mixer.mixStereoS16(fade.data(),256);
    expect(fade[0]<20 && fade[510]==507,"exact phase after fading to pack");

    Stage stage(&g);
    auto& s=stage.sprite(1);
    s.puppet=true;
    s.member=art;
    s.width=2; s.height=1;
    s.locH=1; s.locV=1;
    s.ink=kInkBgTransparent;
    stage.render();
    const auto& view = stage.displayBuffer(true);
    expect(stage.framebuffer()[6]==0xff111111 && stage.framebuffer()[7]==0xff000000,"logic framebuffer");
    expect(!stage.spriteHit(s,2,1) && stage.spriteHit(s,1,1),"native hit mask");
    expect(view.size()==80 && view[22]==0xffff0000 && view[23]==0xff00ff00 && view[32]==0xff0000ff,
           "retained true subpixel detail");
    expect(view[24]==0xff000000 && (view[25]&255)>=127 && (view[25]&255)<=129,"alpha compositing");
    expect(stage.displayBuffer(false)==stage.framebuffer(),"instant classic view");
    auto& upper=stage.sprite(2);
    upper.puppet=true; upper.member=top; upper.width=upper.height=1;
    upper.locH=1; upper.locV=1; upper.foreColor=0xff778899;
    stage.render();
    expect(view[22]==0xff778899 && view[33]==0xff778899,"unaltered foreground above replacement");
    stage.setVisible(2,false);
    stage.setLocH(1,2);
    stage.render();
    expect(stage.displayBuffer(true)[22]==0xff000000 && view[24]==0xffff0000,"old dirty area cleared on move");
    stage.setWidth(1,3);
    stage.render();
    expect(view[24]==0xffff0000 && view[25]==0xffff0000,"stretched image");
    stage.setWidth(1,2);
    stage.setLocH(1,4);
    stage.setFlipH(1,true);
    stage.render();
    expect(view[27]==0xffff0000 && view[26]==0xff00ff00,"mirrored image");

    stage.setFlipH(1,false);
    stage.setLocH(1,-1);
    stage.render();
    expect(stage.displayBuffer(true)[20]==0xff000000 && (view[21]&255)>=127 && (view[21]&255)<=129,
           "left clip keeps the second texel pair");
    stage.setLocH(1,4);
    stage.render();
    expect(stage.displayBuffer(true)[28]==0xffff0000 && view[29]==0xff00ff00 && view[30]==0xff000000,
           "right clip does not spill into the next row");

    // A plain RGB pack keeps the original key, even when the PNG has no
    // white pixels. A partial pack leaves the sound on its normal route.
    std::ofstream(dir/"textures.txt") << "OBB-TEXTURES-1" << key << " 5\n1 1\n";
    EnhancementOptions textureOnly;
    textureOnly.textures=dir.string();
    expect(!loadEnhancements(g,textureOnly,error),"unsupported scale");
    for (int scale : {2,3,4}) {
        GameData data;
        data.contentSha1=g.contentSha1;
        data.score=g.score;
        data.castLibs.resize(1);
        auto m=std::make_shared<MemberData>();
        m->castLib=m->number=1;
        m->type=MemberType::Bitmap;
        m->bitmap=std::make_shared<BitmapData>();
        m->width=m->bitmap->width=2; m->height=m->bitmap->height=1;
        m->bitmap->pixels={0xff550022,0xffffffff};
        data.castLibs[0].members[1]=m;
        std::vector<uint8_t> rgb(scale*scale*2*3);
        for (size_t i=0; i<rgb.size(); i+=3) rgb[i+1]=217;
        expect(stbi_write_png((dir/"1-1.png").string().c_str(),2*scale,scale,3,rgb.data(),6*scale),
               "fixture RGB PNG");
        std::ofstream(dir/"textures.txt") << "OBB-TEXTURES-1" << key << " " << scale << "\n# one sprite\n1 1\n";
        expect(loadEnhancements(data,textureOnly,error) && !data.soundCount && data.textureScale==scale,
               "standalone texture pack");
        Stage keyed(&data);
        auto& layer=keyed.sprite(1);
        layer.puppet=true; layer.member=m; layer.width=2; layer.height=1;
        layer.locH=1; layer.locV=1; layer.ink=kInkBgTransparent;
        keyed.render();
        const auto& output=keyed.displayBuffer(true);
        const size_t base=size_t(scale*scale*5+scale);
        expect(output.size()==size_t(20*scale*scale) && output[base]==0xff00d900 &&
               output[base+scale-1]==0xff00d900 && output[base+scale]==0xff000000,
               "RGB texture honors original white key");
        keyed.setInk(1,kInkCopy);
        keyed.render();
        expect(keyed.displayBuffer(true)[base+scale]==0xff00d900,"RGB key applies only to keyed ink");
    }

    g.textureScale=1;
    art->bitmap->texture.reset();
    Stage plain(&g);
    plain.render();
    const auto& scaled=plain.displayBuffer(true);
    expect(scaled.size()==80 && std::all_of(scaled.begin(),scaled.end(),[](auto p){return p==0xff000000;}),
           "built-in filter preserves flat color");
}
} // namespace

int main(int argc,char** argv) {
    try {
        if (argc!=2 || !fs::create_directory(argv[1])) throw std::runtime_error("expected a fresh test directory");
        test(argv[1]);
        std::cout << "Optional enhancements: " << checks << " passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Enhancement test failed: " << e.what() << '\n';
        return 1;
    }
}
