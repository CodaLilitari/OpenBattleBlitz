// Drive the same timed keyboard, pointer and pad path as the windows.
#include "platform/player_ui.hpp"
#include "platform/movie_type.hpp"
#include "platform/versus_lettering.hpp"
#include "extract/zip_reader.hpp"
#include <iostream>
#include <stdexcept>
#include <array>
#include <chrono>
#include <thread>

using namespace bb;
using namespace bb::versus;
static int checks=0;
static void check(bool ok,const char* label) {
    if (!ok) throw std::runtime_error(label);
    ++checks;
}

static void checkLettering(const GameData& game,bool installed) {
    using namespace bb::ui::narrow;
    auto type=ui::movieType(game);
    for (int scale:{1,2}) for (int z:{1,2,3}) {
        const auto& original=bank(z,scale);
        const auto& ink=type->pages[Book::page(z,scale)];
        check(ink.size()==original.cover.size(),"letter sheet dimensions");
        const int area=original.pitch*original.height;
        for (size_t i=0;i<alphabet.size();++i) {
            auto p=ink.begin()+i*area;
            check(*std::max_element(p,p+area)<=16,"invalid coverage");
            bool hasSource=std::string_view("ABCDEFGHIJKLMNOPRSTUVWXYZ0123456789")
                               .find(alphabet[i])!=std::string_view::npos;
            bool changed=!std::equal(p,p+area,original.cover.begin()+i*area);
            if (changed!=(installed && hasSource))
                throw std::runtime_error(std::string("unexpected letter source: ")+alphabet[i]);
        }
    }
    for (int id=1;id<=FighterCount;++id) {
        std::vector<Color> title;
        lettering::paint(title,game,id);
        auto gold=lettering::victor(game,id);
        if (!installed) {
            check(title.size()==1 && gold.empty(),"missing movie should fall back to text");
            continue;
        }
        const auto width=title.size()/lettering::height;
        check(width>50 && width<=254,"selection name does not fit");
        check(gold.size()>90*lettering::resultHeight &&
              gold.size()<540*lettering::resultHeight,"victory name does not fit");
    }
}

int main(int argc,char** argv) {
    try {
        GameData game;
        ZipArchive zip;
        std::string error;
        if (argc==2 && (!loadGamePackage(argv[1],zip,error) || !loadGameData(zip,game,error)))
            throw std::runtime_error(error);
        if (argc==1) game.contentSha1=std::string(40,'a');
        checkLettering(game,argc==2);
        DirectorEngine vm(&game);
        PlayerUi ui;
        LiveInput input;
        ui.configure({},vm,false);
        double now=1;
        auto pump=[&]() {
            now+=DirectorEngine::kFrameMs;
            auto k=ui.take(input,vm,now);
            check(k.empty(),"versus controls leaked into solo");
        };
        auto key=[&](int code) {
            input.keyboard(code,true,now+1);
            input.keyboard(code,false,now+2);
            pump();
        };
        auto click=[&](int x,int y) {
            input.mouse(MouseEvent::Type::Down,x,y,now+1);
            input.mouse(MouseEvent::Type::Up,x,y,now+2);
            pump();
        };
        auto room=[&]()->const Room& { return ui.versus()->room(); };
        key(PlayerUi::VersusKey);
        check(ui.open() && ui.versus(),"F8 opens versus");
        check(ui.pixels(vm,false).size()==600*400,"logical size");
        check(ui.pixels(vm,true).size()==1200*800,"enhanced size");
        key(36);
        check(room().phase()==Phase::Select && !room().config().cpu,"local selection");
        key(123);
        key(126);
        key(2);
        check(room().config().p1==Slade && room().config().p2==7,"keyboard seats move independently");
        key(7);
        check(room().config().arena==7,"arena cycle");
        key(6); key(126);
        check(room().locked(0) && room().config().p1==Slade && !room().locked(1),"lock each seat separately");
        GamepadState{.left=true}.apply(input,now+1,1);
        GamepadState{}.apply(input,now+2,1);
        pump();
        check(room().config().p2==6,"P2 pad moves its own cursor");
        key(53);
        check(ui.versus() && room().phase()==Phase::Closed,"return from select to modes");
        key(53);
        check(!ui.open() && !ui.versus(),"back to solo");
        key(PlayerUi::MenuKey);
        key(126); key(126); key(36);
        check(ui.versus() && ui.pop()==PlayerUi::Action::None,"quick settings opens versus");
        click(424,134);
        check(room().config().cpu && room().phase()==Phase::Select,"touch CPU entry");
        click(381,340); click(438,155); click(220,218);
        check(room().locked(0) && room().config().p1==Blackfire && room().config().arena==10,"tap fighter, arena and lock");
        key(124);
        check(room().config().p2==7,"one controller selects CPU rival");
        key(53);key(53);
        check(!ui.open() && !ui.versus(),"touch navigation can exit");
        // Drive the actual Join screen from the keyboard. The other side
        // listens on a disposable loopback port, never on a LAN interface.
        Room host(game);
        host.connect({Route::Host,"127.0.0.1",0,424256,5},uint64_t(now));
        check(host.port()!=0,"loopback listener");
        key(PlayerUi::VersusKey);
        click(446,199);
        auto type=[&](std::string text) {
            const int digits[]={29,18,19,20,21,23,22,26,28,25};
            for (char c:text) key(c=='.'?47:digits[c-'0']);
        };
        type("127.0.0.1"); key(48); type("424256"); key(48);
        type(std::to_string(host.port())); key(48); key(36);
        auto paired=[&] {
            host.tick(0,0,uint64_t(now));
            pump();
            if (room().phase()==Phase::Error || host.phase()==Phase::Error)
                throw std::runtime_error("join: "+room().status()+" / "+host.status());
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        };
        for (int i=0;i<170 && (host.phase()!=Phase::Select || room().phase()!=Phase::Select);++i) paired();
        check(room().phase()==Phase::Select && room().seat()==1 && room().delay()==5,
              "join accepts P2 and host delay");
        check(host.arena(9) && host.choose(0,Terra,true),"host locks arena");
        paired();
        key(123); key(125);
        check(room().config().p2==Blackfire,"online arrows select the remote seat");
        if (argc==2) {
            key(6);
            for (int i=0;i<210 && room().frames()<120;++i) paired();
            check(room().frames()>=120 && room().config()==host.config(),"join starts both sides");
            key(8);
            bool remotePower=false;
            for (int i=0;i<18;++i) {
                paired();
                remotePower|=host.fight()->state().side[1].fx>0;
            }
            check(remotePower,"online C delivered to host P2");
            key(53);
            int before=room().frames();
            for (int i=0;i<8;++i) paired();
            check(!ui.versusPlaying() && room().frames()>before,"leave screen does not pause peer");
            key(125); key(36);
        } else key(53);
        key(53);
        host.leave();
        check(!ui.open(),"left online play");
        if (argc==2) {
            vm.audio().setVirtualClock(true);
            vm.startMovie();
            for (int i=1;i<=30;++i) vm.runTick(DirectorEngine::frameTimeMs(i));
            const auto solo=vm.stage().framebuffer();
            check(ui.pixels(vm,false)!=solo,"title entry visible");
            click(512,384);
            check(ui.versus()!=nullptr,"title opens versus");
            click(110,136);
            click(299,340); click(220,218); // Red X
            click(545,340); click(395,218); // Slade
            check(ui.versusPlaying() && room().config().p1==RedX && room().config().p2==Slade,"start two players");
            while (room().frames()<120) pump();
            key(8);
            check(room().fight()->state().side[0].fx==1,"C fires even on a short tap");
            key(4);
            check(room().fight()->state().side[1].fx==1,"H fires on the other seat");
            // Both of these powers belong under the fighters. No streak or
            // mark may touch a body or a hit.
            for (int i=0;i<4;++i) pump();
            for (bool hd:{false,true}) {
                const auto& stage=room().fight()->stage();
                const auto& side=room().fight()->state().side;
                const IRect floor{0,70,600,400};
                const auto shown=ui.pixels(vm,hd);
                const auto& movie=stage.displayBuffer(hd);
                const int scale=stage.displayScale(hd);
                const auto cover=stage.coverage(std::min(stage.sprite(side[0].channel).locZ,
                                                         stage.sprite(side[1].channel).locZ),floor,hd);
                int bodies=0,painted=0;
                for (size_t i=0;i<cover.size();++i) {
                    const size_t at=i+size_t(70*scale)*600*scale;
                    if (cover[i]==255) {
                        ++bodies;
                        if (shown[at]!=movie[at]) throw std::runtime_error("power effect drawn over a fighter");
                    } else painted+=shown[at]!=movie[at];
                }
                check(side[0].fx && side[1].fx && bodies>9000*scale*scale && painted>2500*scale*scale,
                      "both powers visible behind the fighters");
            }
            // P2 uses distinct keyboard and pad codes and P1 can use
            // either C or a trigger. Release just one contributor.
            auto held=[&](int seat,int bit) {
                return (room().fight()->state().side[seat].held&bit)!=0;
            };
            input.keyboard(0,true,now+1); // A
            input.controller(GamepadState::code(0,1),true,now+2);
            input.keyboard(8,true,now+3);
            input.controller(GamepadState::PowerKey,true,now+4);
            pump();
            check(held(1,Left) && held(0,Power),"combined inputs pressed");
            input.keyboard(0,false,now+1);
            input.controller(GamepadState::PowerKey,false,now+2);
            pump();
            check(held(1,Left) && held(0,Power),"last contributor keeps each action down");
            input.controller(GamepadState::code(0,1),false,now+1);
            input.keyboard(8,false,now+2);
            pump();
            check(!held(1,Left) && !held(0,Power),"both contributors released");
            auto tick=room().frames();
            key(35);
            check(!ui.versusPlaying() && room().frames()==tick,"P pauses local mode");
            key(53);
            check(ui.versusPlaying() && room().frames()>tick,"resume");
            // The gauge is dark at its far end while charging. It flashes on
            // the tick the power returns, then stays lit.
            auto gauge=[&] { return ui.pixels(vm,false)[9*600+230]; };
            check(room().fight()->state().side[0].recharge>20 && gauge()==0xff20260a,"gauge still charging");
            while (room().fight()->state().side[0].recharge) pump();
            const auto lit=gauge();
            bool flashed=false;
            for (int i=0;i<16;++i) { flashed|=gauge()!=lit; pump(); }
            const auto steady=gauge();
            check(flashed && lit!=0xff20260a && steady!=0xff20260a,"gauge flashes when the power returns");
            for (int i=0;i<8;++i) { pump(); if (gauge()!=steady) throw std::runtime_error("gauge kept flashing"); }
            key(53); key(125);key(36);
            check(ui.versus() && room().phase()==Phase::Closed,"leave match confirmation");
            key(53);
            check(!ui.open() && vm.frameTickCount()==30 && vm.stage().framebuffer()==solo,"solo unchanged");
        }
        std::cout<<"Versus player checks passed ("<<checks<<")\n";
    } catch (const std::exception& ex) {
        std::cerr<<"Versus player failed at "<<checks+1<<" "<<ex.what()<<"\n"; return 1;
    }
}
