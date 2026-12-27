#include "mobile_player.hpp"
#include "../extract/zip_reader.hpp"

#include <stdexcept>

namespace bb {
namespace {
GameData readGame(const std::filesystem::path& root) {
    const auto installed=setup::readInstallation(root);
    GameData game;
    ZipArchive zip;
    std::string error;
    if (!loadGamePackage(utf8Path(installed.game),zip,error) ||
        !loadGameData(zip,game,error) || !loadEnhancements(game,installed.enhancements(),error))
        throw std::runtime_error(error);
    return game;
}
} // namespace

MobilePlayer::MobilePlayer(const std::filesystem::path& root):game_(readGame(root)),engine_(&game_) {
    start(root,game_.textureCount!=0);
}
MobilePlayer::MobilePlayer(GameData&& fixture):game_(std::move(fixture)),engine_(&game_) {
    start({},false);
}

void MobilePlayer::start(const std::filesystem::path& root,bool hd) {
    ui_.configure(root,engine_,hd);
    ui_.mobile=true;
    engine_.startMovie();
    engine_.audio().suspend(true);
}

void MobilePlayer::soundAvailable(bool available) {
    engine_.audio().setVirtualClock(!available,engine_.clockMs());
}

void MobilePlayer::focus(bool on,double now) {
    focused_=on;
    reset_=true;
    ui_.soundFocus(engine_,on);
    if (!on) {
        input_.release(now);
        input_.mouse(MouseEvent::Type::Up,-1,-1,now);
    }
}

void MobilePlayer::gamepad(int mask,double now) {
    // Bits follow GamepadState::pressed. Physical and touch controllers are
    // ORed on the UI thread so lifting a thumb cannot release a held button.
    for (int seat=0;seat<2;++seat) for (int i=0;i<10;++i)
        input_.controller(GamepadState::code(i,seat),(mask & (1<<(i+10*seat)))!=0,now);
}

void MobilePlayer::mouse(int type,int x,int y,double now) {
    if (type<0 || type>2) return;
    constexpr auto types=std::array{MouseEvent::Type::Move,MouseEvent::Type::Down,MouseEvent::Type::Up};
    input_.mouse(types[type],x,y,now);
}

int MobilePlayer::advance(double now) {
    if (!focused_) return 0;
    const int tick=engine_.frameTickCount();
    if (reset_) { schedule_=FrameSchedule(now-DirectorEngine::frameTimeMs(tick)); reset_=false; }
    const double due=schedule_.deadline(tick,now);
    if (now+1e-6<due) return 0;
    int flags=Ready;
    auto keys=ui_.take(input_,engine_,due);
    using A=PlayerUi::Action;
    for (auto a=ui_.pop();a!=A::None;a=ui_.pop()) {
        if (a==A::Quit) quit_=true;
        else if (a==A::Update) flags|=Check;
        else ui_.apply(engine_,a);
    }
    if (ui_.open()) schedule_.hold(tick,due);
    else if (!quit_) engine_.runTick(DirectorEngine::frameTimeMs(tick+1),keys);
    if (ui_.hd) flags|=HD;
    if (ui_.prefs.panels) flags|=Panels;
    if (!ui_.prefs.sharp) flags|=Smooth;
    if (ui_.touch) flags|=Touch;
    if (ui_.versus()) {
        flags|=Versus;
        if (ui_.versus()->localPair()) flags|=Pair;
        const auto& room=ui_.versus()->room();
        if (room.phase()==versus::Phase::Select) flags|=Picking;
        if (ui_.versusPlaying()) {
            flags|=Fighting;
            if (room.fight()->state().phase==2) flags|=LiveRound;
        }
        else flags|=Menu;
    } else {
        if (PlayerUi::inFight(engine_)) flags|=Fighting;
        if (ui_.open()) flags|=Menu;
    }
    if (ui_.prefs.automatic) flags|=Automatic;
    if (quit_) flags|=Quit;
    return flags;
}

const std::vector<uint32_t>& MobilePlayer::pixels() {
    return ui_.pixels(engine_,ui_.hd);
}
} // namespace bb
