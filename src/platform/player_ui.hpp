#pragma once
#include "versus_hub.hpp"
#include <mutex>
#include <deque>
#include <filesystem>
#include <string>

namespace bb {

struct PlayerPreferences {
    bool sharp=true, panels=true, automatic=false;
    int volume=100;
    static PlayerPreferences read(const std::filesystem::path& root);
    bool save(const std::filesystem::path& root) const;
    bool operator==(const PlayerPreferences&) const = default;
};

// Switch audio only between callbacks. The main thread keeps the previous
// movie alive until its last callback finishes, also during rematches.
class PlayerAudio {
public:
    void route(AudioMixer& solo,std::shared_ptr<versus::Fight> fight={}) {
        std::lock_guard lock(*guard_);
        solo_=&solo;
        fight_=std::move(fight);
    }
    void mixStereoS16(int16_t* out,int frames) {
        std::lock_guard lock(*guard_);
        if (fight_) fight_->audio().mixStereoS16(out,frames);
        else if (solo_) solo_->mixStereoS16(out,frames);
        else std::fill_n(out,2*frames,int16_t{});
    }
private:
    std::unique_ptr<std::mutex> guard_=std::make_unique<std::mutex>();
    AudioMixer* solo_=nullptr;
    std::shared_ptr<versus::Fight> fight_;
};

// Presentation-only state. No menu result is injected into Lingo. Focus comes
// from live mouse handlers, and activation goes through Director's hit test.
class PlayerUi {
public:
    enum class Action { None, Resume, Picture, Sound, Volume, Mute, Filter, Panels,
                        Fullscreen, Automatic, Update, Versus, Quit };
    static constexpr int MenuKey=240, VersusKey=241, PanelWidth=96, PanelHeight=400;
    PlayerPreferences prefs;
    PlayerAudio audio;
    std::filesystem::path root;
    void configure(const std::filesystem::path& settings, DirectorEngine& engine, bool picture);
    void apply(DirectorEngine& engine, Action action);
    bool allowUpdates=true;
    bool hd=false, fullscreen=false, mobile=false, touch=true;
    std::string updateText="Check now";
    bool open() const { return active_ || bool(hub_); }
    const versus::Hub* versus() const { return hub_.get(); }
    bool versusPlaying() const { return hub_ && hub_->playing(); }
    void soundFocus(DirectorEngine& engine,bool active);
    int focusedSprite() const { return focus_; }
    static bool inFight(const DirectorEngine& engine);
    std::vector<KeyTransition> take(LiveInput& input, DirectorEngine& engine, double through);
    Action pop();
    const std::vector<uint32_t>& pixels(const DirectorEngine& engine, bool enhanced);
    static const std::vector<uint32_t>& panel(bool right);
    // One alpha atlas for the Android touch buttons, built once per surface.
    std::vector<uint8_t> touchInk() const;
private:
    std::shared_ptr<const ui::narrow::Book> type_;
    std::unique_ptr<versus::Hub> hub_;
    int row_=0, focus_=0, pressed_=-1;
    bool titlePressed_=false;
    void enterVersus(DirectorEngine& engine);
    bool active_=false, confirm_=false;
    bool swallowed_[256]{};
    std::deque<Action> actions_;
    std::vector<uint32_t> surface_;
    void toggle(DirectorEngine& engine);
    void activate(DirectorEngine& engine, int direction);
    bool navigate(DirectorEngine& engine, int key);
    bool handle(DirectorEngine& engine, int code, bool down, MouseEvent mouse);
};

} // namespace bb
