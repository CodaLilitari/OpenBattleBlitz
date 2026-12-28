#pragma once

#include "player_ui.hpp"
#include "../setup/setup.hpp"

namespace bb {

// The SurfaceView thread owns all input and drawing. Only AudioMixer is shared
// with the AudioTrack thread, which is joined before the player is released.
class MobilePlayer {
public:
    enum Flags { HD=1, Panels=2, Smooth=4, Touch=8, Fighting=16, Menu=32, Quit=64,
                 Automatic=128, Check=256, Ready=512, Versus=1024, Pair=2048, Picking=4096, LiveRound=8192 };
    explicit MobilePlayer(const std::filesystem::path& root);
    explicit MobilePlayer(GameData&& fixture);
    void soundAvailable(bool available);
    void focus(bool on,double now);
    void key(int code,bool down,double now) { input_.keyboard(code,down,now); }
    void gamepad(int mask,double now);
    void mouse(int type,int x,int y,double now);
    int advance(double now);
    const std::vector<uint32_t>& pixels();
    std::vector<uint8_t> touchInk() const { return ui_.touchInk(); }
    void mix(int16_t* out,int frames) { ui_.audio.mixStereoS16(out,frames); }
    int ticks() const { return engine_.frameTickCount(); }
    std::string& updateText() { return ui_.updateText; }
    bool wantsUpdates() const { return ui_.prefs.automatic; }
private:
    GameData game_;
    DirectorEngine engine_;
    PlayerUi ui_;
    LiveInput input_;
    FrameSchedule schedule_{0};
    bool focused_=false, reset_=true, quit_=false;
    void start(const std::filesystem::path& root,bool hd);
};

} // namespace bb
