#pragma once
#include "versus_room.hpp"
#include "live_input.hpp"
#include "pixel_font.hpp"

namespace bb::versus {

// One owner, driven by the window's usual frame deadlines. Rendering and
// networking are independent of the suspended solo movie's clock.
class Hub {
public:
    explicit Hub(const GameData& game,bool mobile,std::shared_ptr<const ui::narrow::Book> type={});
    void handle(int code,bool down,MouseEvent mouse,bool pad);
    void tick(uint64_t now);
    const Room& room() const { return room_; }
    bool done() const { return done_; }
    bool playing() const { return room_.phase()==Phase::Playing && !confirm_; }
    bool localPair() const { return !room_.online() && !room_.config().cpu && room_.phase()!=Phase::Closed; }
    bool muted() const { return (confirm_ && !room_.online()) || room_.phase()!=Phase::Playing; }
    const std::vector<uint32_t>& pixels(int scale);
private:
    static constexpr const char* characters="1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM.";
    const GameData& game_;
    std::shared_ptr<const ui::narrow::Book> type_;
    Room room_;
    bool mobile_,done_=false,setup_=false,confirm_=false;
    int menu_=0,side_=0,pressed_=-1,choice_[2]{};
    uint64_t now_=0;
    unsigned pulse_=0;
    uint8_t held_[2]{},alternate_[2]{},buffer_[2]{};
    uint8_t ready_[2]{};   // display ticks left in each power gauge's flash
    std::vector<uint32_t> surface_,under_;
    Wardrobe picker_;
    std::array<std::vector<Color>,FighterCount+1> nameplates_;

    // Connection details are session-only. Field 0 address, 1 room, 2 port,
    // 3 host input delay, 4 start. Keyboard indices 38 and 39 delete/accept.
    bool edit_=false,replace_=false;
    int field_=0,cursor_=0,delay_=3;
    std::string fields_[3]{{},"",std::to_string(DefaultPort)},note_;
    bool host() const { return menu_==2 || menu_==4; }
    bool enabled(int field) const { return !(field==0 && menu_==2) && !(field==3 && !host()); }
    int pickSide() const;
    void reset();
    void back();
    void home();
    void begin();
    void navigate(int step);
    void character(char ch);
    void activate(int button);
    void key(int code,bool pad);
    void confirm(int seat,int row);
    int hit(int x,int y) const;
};

} // namespace bb::versus
