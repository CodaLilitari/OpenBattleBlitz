#pragma once
#include "live_input.hpp"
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

// Presentation-only state. No menu result is injected into Lingo. Focus comes
// from live mouse handlers, and activation goes through Director's hit test.
class PlayerUi {
public:
    enum class Action { None, Resume, Picture, Sound, Volume, Mute, Filter, Panels,
                        Fullscreen, Automatic, Update, Quit };
    static constexpr int MenuKey=240, PanelWidth=96, PanelHeight=400;
    PlayerPreferences prefs;
    std::filesystem::path root;
    void configure(const std::filesystem::path& settings, DirectorEngine& engine, bool picture);
    void apply(DirectorEngine& engine, Action action);
    bool allowUpdates=true;
    bool hd=false, fullscreen=false, mobile=false, touch=true;
    std::string updateText="Check now";
    bool open() const { return active_; }
    int focusedSprite() const { return focus_; }
    static bool inFight(const DirectorEngine& engine);
    std::vector<KeyTransition> take(LiveInput& input, DirectorEngine& engine, double through);
    Action pop();
    const std::vector<uint32_t>& pixels(const DirectorEngine& engine, bool enhanced);
    static const std::vector<uint32_t>& panel(bool right);
private:
    int row_=0, focus_=0, pressed_=-1;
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
