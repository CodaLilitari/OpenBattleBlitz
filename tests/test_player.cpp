#include "platform/player_ui.hpp"
#include "extract/zip_reader.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <fstream>
#include <chrono>
#include <stdexcept>

namespace {
using namespace bb;
int checks;
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
    ++checks;
}
void buttons() {
    GameData game;
    game.scripts.resize(2);
    game.scripts[0].handlerByLowerName["mouseup"]=0;
    DirectorEngine engine(&game);
    auto add=[&](int id,int x,int y,int script) {
        auto& s=engine.stage().sprite(id);
        s.member=std::make_shared<MemberData>();
        s.member->type=MemberType::Shape;
        s.visible=s.puppet=s.stretched=true;
        s.locH=x; s.locV=y; s.width=70; s.height=32;
        auto behavior=std::make_shared<ScriptInstance>();
        behavior->scriptId=script;
        s.scriptInstanceList->items={LVal::makeInstance(behavior)};
        s.refreshRect();
    };
    add(1,30,25,0);
    add(2,200,25,0);
    add(3,120,25,1);
    add(4,210,125,0);
    PlayerUi ui;
    LiveInput input;
    auto key=[&](int code) {
        input.keyboard(code,true,0); input.keyboard(code,false,0);
        return ui.take(input,engine,5);
    };
    check(key(35).size()==2 && ui.focusedSprite()==0,"P must reach original key combos");
    key(48);
    check(ui.focusedSprite()==1,"tab reaches first button");
    key(124);
    check(ui.focusedSprite()==2,"arrow skips noninteractive sprites");
    key(125);
    check(ui.focusedSprite()==4,"down selects nearest lower row");
    key(126);
    check(ui.focusedSprite()==2,"up selects nearest upper row");
    engine.stage().sprite(2).visible=false;
    key(48);
    check(ui.focusedSprite()!=2,"invisible button retained focus");
    input.mouse(MouseEvent::Type::Move,30,30,0);
    ui.take(input,engine,5);
    check(ui.focusedSprite()==0,"mouse takes focus back");
    const auto before=engine.stage().framebuffer();
    GamepadState{.menu=true}.apply(input,1); GamepadState{}.apply(input,2);
    check(ui.take(input,engine,5).empty() && ui.open(),"right stick opens settings without leaking input");
    check(ui.pixels(engine,false)!=before && engine.stage().framebuffer()==before,"overlay must leave stage unchanged");
    key(125);
    key(36);
    check(ui.pop()==PlayerUi::Action::Picture,"second row toggles picture");
    key(53);
    check(!ui.open(),"escape resumes");
    key(PlayerUi::MenuKey);
    input.mouse(MouseEvent::Type::Down,280,104,3);
    input.mouse(MouseEvent::Type::Up,280,104,4);
    ui.take(input,engine,5);
    check(ui.pop()==PlayerUi::Action::Picture,"mouse and gamepad use same rows");
    check(!ui.prefs.automatic,"automatic updates require opt in");
    auto a=PlayerUi::panel(false), b=PlayerUi::panel(true);
    check(!a.empty() && a.size()==b.size() && a!=b,"two different widescreen margins");
    FrameSchedule schedule(0);
    schedule.hold(20,10200);
    check(schedule.deadline(20,10210)>10210,"no catch-up ticks or spin in overlay");
}
void preferences() {
    namespace fs=std::filesystem;
    auto dir=fs::temp_directory_path()/("obb-pref-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(dir),"test preferences folder");
    check(PlayerPreferences::read(dir)==PlayerPreferences{},"first boot defaults");
    PlayerPreferences chosen{false,false,true,40};
    check(chosen.save(dir) && PlayerPreferences::read(dir)==chosen,"settings survive restarting");
    chosen.automatic=false;
    check(chosen.save(dir) && PlayerPreferences::read(dir)==chosen,"can turn updates back off");
    std::ofstream(dir/"player.cfg")<<"OBB-PLAYER-1 1 1 1 -50\n";
    check(!PlayerPreferences::read(dir).automatic,"damaged preferences default to offline");
    std::ofstream(dir/"player.cfg")<<"OBB-PLAYER-1 1 1 1 50 extra\n";
    check(PlayerPreferences::read(dir)==PlayerPreferences{},"trailing fields fail closed");
    fs::remove(dir/"player.cfg");
    fs::remove(dir);
}
void playback() {
    AudioMixer mixer;
    auto m=std::make_shared<MemberData>();
    m->type=MemberType::Sound;
    m->sound=std::make_shared<SoundData>();
    auto& s=*m->sound;
    s.sampleCount=8; s.sampleRate=44100;
    s.pcm={3000,2700,2400,2100,1800,1500,1200,900};
    mixer.play(1,m);
    std::array<int16_t,64> samples{};
    samples.fill(99);
    mixer.suspend(true);
    mixer.mixStereoS16(samples.data(),32);
    check(mixer.isBusy(1) && std::all_of(samples.begin(),samples.end(),[](auto n){return n==0;}),"suspended voices must hold phase");
    mixer.suspend(false);
    mixer.setMaster(50);
    mixer.mixStereoS16(samples.data(),1);
    check(samples[0]==1500 && samples[1]==1500,"volume acts on both channels after resume");
}
// A letter consumed as a menu shortcut can silently break the original
// combo detector. Send ordinary, timed keyboard input through the live UI.
void secrets(GameData& game) {
    DirectorEngine vm(&game);
    vm.audio().setVirtualClock(true);
    vm.setRandomSeed(12345);
    vm.startMovie();
    LiveInput input;
    PlayerUi ui;
    auto step = [&]() {
        double end = DirectorEngine::frameTimeMs(vm.frameTickCount()+1);
        vm.runTick(end, ui.take(input,vm,end));
    };
    auto click = [&](int tick, int x, int y) {
        while (vm.frameTickCount() < tick-1) step();
        vm.setMousePos(x,y);
        step(); step();
        vm.queueMouseEvent(MouseEvent::Type::Down,x,y);
        step(); step();
        vm.queueMouseEvent(MouseEvent::Type::Up,x,y);
        step();
    };
    auto g=vm.getGlobal("g");
    auto prop=[&](LVal o, const std::string& k) { return vm.getObjProp(o,k); };
    auto type=[&](std::string text) {
        for (char ch : text) {
            int key=prop(g,std::string("KEYCODE_")+ch).toInt();
            input.keyboard(key,true,vm.clockMs()+1); step();
            input.keyboard(key,false,vm.clockMs()+1); step(); step();
        }
    };
    auto flags=[&](std::string key) {
        auto players=prop(g,key).list;
        int id=prop(g,"playerID").toInt();
        check(players && id>0 && int(players->items.size())>=id,"missing progress row");
        auto row=players->items.at(id-1).list;
        check(row && row->items.size()==10,"unexpected roster length");
        std::string result;
        for (const auto& item : row->items) result+=item.toInt()?'1':'0';
        return result;
    };
    click(30,300,381); click(130,300,383); click(230,124,355);
    while (vm.frameTickCount()<286) step();
    check(flags("unlockedEnemies")=="1000010000","original initial enemy mask");
    type("EATIT");
    check(flags("unlockedEnemies")=="1000010000","unused combo changed unlocks");
    type("OPENALL");
    check(flags("unlockedEnemies")=="1111111111","OPENALL should unlock all ten rival slots");
    type("SPEEDYWIN");
    check(flags("defeatedEnemies")=="0000011111","SPEEDYWIN should defeat five villains");
    click(410,108,302); click(470,302,129);
    while (vm.frameTickCount()<850 && vm.currentFrame()!=726) step();
    auto screen=prop(prop(g,"main"),"screen");
    check(prop(screen,"gamestage").toInt()==2,"fight must be live before toggling AI");
    auto enabled=[&]() { return vm.callObj("isEnabled",{prop(screen,"enemyadapter")},true).toInt(); };
    int before=enabled();
    type("STANDSTILL");
    check(enabled()!=before,"STANDSTILL toggles the opponent");
    type("SHOWFPS");
    check(vm.callObj("isFPS",{prop(screen,"hud")},true).toInt()==1,"SHOWFPS toggles the counter");
    type("THERECANBEONLYONE");
    check(prop(prop(screen,"player"),"naturaldefense").toInt()==100,"invulnerability");
    type("GOTITANS"); type("GOVILLAINS");
    for (auto key : {"player","enemy"})
        check(prop(prop(screen,key),"health").toInt()==100,"reduced health");
}

void traverse(const char* package) {
    GameData game;
    ZipArchive source;
    std::string err;
    if (!loadGamePackage(package,source,err) || !loadGameData(source,game,err)) throw std::runtime_error(err);
    DirectorEngine vm(&game);
    vm.audio().setVirtualClock(true);
    vm.setRandomSeed(12345);
    vm.startMovie();
    LiveInput input;
    PlayerUi ui;
    auto until=[&](int tick) {
        while (vm.frameTickCount()<tick) {
            double end=DirectorEngine::frameTimeMs(vm.frameTickCount()+1);
            auto keys=ui.take(input,vm,end);
            vm.runTick(end,keys);
        }
    };
    auto pad=[&](GamepadState state) {
        int tick=vm.frameTickCount();
        state.apply(input,vm.clockMs()+1); until(tick+2);
        GamepadState{}.apply(input,vm.clockMs()+1); until(tick+4);
    };
    auto accept=[&](){pad({.punch=true});};
    until(30); accept();
    until(130); accept();
    until(230); accept();
    until(290); accept();
    until(326);
    check(vm.currentFrame()==204,"controller must reach character selection");
    pad({.right=true});
    check(ui.focusedSprite()==24,"controller can move from Robin to Raven");
    pad({.left=true}); accept();
    pad({.up=true}); pad({.up=true});
    check(ui.focusedSprite()==44,"controller must reach Fight");
    accept();
    until(650);
    check(PlayerUi::inFight(vm),"controller-only flow must reach play");
    input.controller(6,true,vm.clockMs());
    auto keys=ui.take(input,vm,vm.clockMs()+1);
    check(keys.size()==1 && keys[0].macCode==6 && keys[0].down,"punch must reach combat");
    secrets(game);
}
}
int main(int argc,char** argv) {
    try {
        buttons(); playback(); preferences();
        if(argc==2) traverse(argv[1]);
        std::cout<<"Player controls: "<<checks<<" passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"Player check "<<checks+1<<" failed: "<<e.what()<<'\n';
        return 1;
    }
}
