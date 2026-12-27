// Reproduce the README's Versus frames through live player input. The first
// argument is an installed game with both recipe packs. Output must be new.
#include "platform/player_ui.hpp"
#include "setup/setup.hpp"
#include "extract/zip_reader.hpp"
#include "third_party/stb_image_write.h"
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace bb;
using namespace bb::versus;
namespace fs=std::filesystem;

int main(int argc,char** argv) try {
    if (argc!=3) {
        std::cerr<<"Usage: bb_capture_versus INSTALL_ROOT NEW_DIRECTORY\n";
        return 2;
    }
    auto install=setup::readInstallation(argv[1]);
    ZipArchive zip;
    GameData data;
    std::string error;
    if (!loadGamePackage(utf8Path(install.game),zip,error) || !loadGameData(zip,data,error)
        || !loadEnhancements(data,install.enhancements(),error))
        throw std::runtime_error(error);
    if (data.textureCount!=20 || data.soundCount!=135)
        throw std::runtime_error("Enable both recipe packs first");
    const fs::path dir(argv[2]);
    if (!fs::create_directory(dir)) throw std::runtime_error("Use a new output directory");

    DirectorEngine movie(&data);
    movie.setRandomSeed(12345);
    movie.audio().setVirtualClock(true);
    movie.startMovie();
    PlayerUi ui;
    ui.configure({},movie,true);
    LiveInput input;
    double now=0;
    auto step=[&] {
        now+=DirectorEngine::kFrameMs;
        auto events=ui.take(input,movie,now);
        if (!ui.open()) movie.runTick(DirectorEngine::frameTimeMs(movie.frameTickCount()+1),events);
    };
    auto click=[&](int x,int y) {
        input.mouse(MouseEvent::Type::Down,x,y,now+1);
        input.mouse(MouseEvent::Type::Up,x,y,now+2);
        step();
    };
    auto press=[&](int k) {
        input.keyboard(k,true,now+1);
        input.keyboard(k,false,now+2);
        step();
    };
    auto capture=[&](const char* label,bool hd=true) {
        int scale=hd?2:1,w=600*scale,h=400*scale;
        const auto& frame=ui.pixels(movie,hd);
        if (frame.size()!=size_t(w*h)) throw std::runtime_error("Unexpected picture size");
        std::vector<uint8_t> rgb(frame.size()*3);
        for (size_t i=0;i<frame.size();++i) {
            rgb[i*3]=uint8_t(frame[i]>>16);
            rgb[i*3+1]=uint8_t(frame[i]>>8);
            rgb[i*3+2]=uint8_t(frame[i]);
        }
        auto path=dir/(std::string("versus-")+label+".png");
        if (!stbi_write_png(path.c_str(),w,h,3,rgb.data(),w*3))
            throw std::runtime_error("PNG write failed");
        std::cout<<path.filename().string()<<" "<<w<<"x"<<h<<" tick "<<ui.versus()->room().frames()<<"\n";
    };
    for (int i=0;i<30;++i) step();
    click(500,376);
    if (!ui.versus()) throw std::runtime_error("Title entry missing");
    capture("menu",false);
    click(60,125);
    click(381,215); click(428,287); click(110,350); click(464,216);
    capture("roster");
    click(489,350);
    auto play=[&](int one,int two,int arena,int first,int second,int end,const char* label) {
        auto& room=ui.versus()->room();
        auto& config=room.config();
        if (!ui.versusPlaying() || config.p1!=one || config.p2!=two || config.arena!=arena)
            throw std::runtime_error("Unexpected fighter or arena");
        for (int i=0;i<=end;++i) {
            if (i==first) press(8);       // C
            else if (i==second) press(4); // H
            else step();
        }
        const auto& side=room.fight()->state().side;
        if (!side[0].fx || !side[1].fx) throw std::runtime_error("Missing power effect");
        capture(label);
    };
    play(Blackfire,Terra,9,120,127,137,"powers");
    press(35); press(125); press(36); // pause, leave
    click(60,125);
    click(295,216); click(283,284); click(110,350); click(555,209); click(490,350);
    play(RedX,Slade,8,123,120,130,"crossover");
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<"\n";
    return 1;
}
