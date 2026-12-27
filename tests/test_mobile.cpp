#include "platform/mobile_player.hpp"
#include "third_party/dr_mp3.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>

using namespace bb;
int main(int argc,char** argv) {
    int checks=0;
    auto check=[&](bool ok) { if (!ok) throw std::runtime_error("mobile check "+std::to_string(checks+1)); ++checks; };
    try {
#if defined(__aarch64__) || defined(__x86_64__)
        // The installed sound recipe checks decoded PCM before patching.
        // The x86 and ARM SIMD paths must agree exactly at half steps.
        float halves[]={.5f,1.5f,2.5f,3.5f,-.5f,-1.5f,-2.5f,-3.5f};
        for (auto& value:halves) value/=32768.f;
        std::array<int16_t,8> converted{};
        drmp3dec_f32_to_s16(halves,converted.data(),8);
        check(converted==std::array<int16_t,8>{0,2,2,4,0,-2,-2,-4});
#endif
        using M=MobilePlayer;
        M player(GameData{});
        player.soundAvailable(false);
        check(player.advance(0)==0 && player.ticks()==0);
        player.focus(true,0);
        int flags=player.advance(0);
        check((flags&M::Ready) && (flags&M::Touch) && (flags&M::Panels) && !(flags&M::Automatic));
        check(player.pixels().size()==600*400);
        player.gamepad(1<<8,5);
        check(player.advance(34)&M::Menu);
        auto tick=player.ticks();
        player.gamepad(0,36);
        player.mouse(1,240,104,39); player.mouse(2,240,104,45);
        check(player.advance(68)&M::HD);
        check(player.pixels().size()==1200*800);
        player.mouse(1,225,260,70); player.mouse(2,225,260,74);
        check(!(player.advance(106)&M::Touch));
        check(player.ticks()==tick);
        player.key(53,true,112); player.key(53,false,114);
        check(!(player.advance(145)&M::Menu));
        check(player.ticks()==tick+1);
        player.focus(false,150);
        std::array<int16_t,128> samples;
        samples.fill(-3);
        player.mix(samples.data(),64);
        check(std::all_of(samples.begin(),samples.end(),[](int16_t n){return n==0;}));
        player.advance(150000);
        check(player.ticks()==tick+1);
        player.focus(true,150001);
        player.advance(150001);
        player.advance(150003);
        check(player.ticks()==tick+2);
        if (argc==2) {
            M real(argv[1]);
            real.focus(true,0);
            real.soundAvailable(false);
            int step=0, state=0;
            auto until=[&](int frame) {
                for (;step<frame;++step) state=real.advance(DirectorEngine::frameTimeMs(step)+.1);
            };
            auto press=[&](int bits) {
                real.gamepad(bits,DirectorEngine::frameTimeMs(step-1)+1);
                until(step+2);
                real.gamepad(0,DirectorEngine::frameTimeMs(step-1)+1);
                until(step+2);
            };
            until(30);
            check((state&M::HD) && real.pixels().size()==1200*800);
            press(16);
            until(130); press(16);
            until(230); press(16);
            until(290); press(16);
            until(326); press(2); press(1); press(16); press(8); press(8); press(16);
            until(650);
            check(state&M::Fighting);
            press(256);
            check(state&M::Menu);
        }
        std::cout<<"Mobile controls and lifecycle: "<<checks<<" passed\n";
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
