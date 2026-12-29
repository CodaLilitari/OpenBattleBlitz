#include "versus_hub.hpp"
#include "movie_type.hpp"
#include <algorithm>
#include <random>
#include <string_view>

namespace bb::versus {
namespace {
constexpr int Back=99;
constexpr int secondKeys[]={0,2,1,13,3,5,-1,-1,-1,4};
int normalize(int code,int& seat) {
    seat=0;
    if (code>=GamepadState::SecondPad && code<GamepadState::SecondPad+10) {
        seat=1;
        return GamepadState::codes[code-GamepadState::SecondPad];
    }
    for (int i=0;i<10;++i) if (secondKeys[i]==code) {
        seat=1;
        return GamepadState::codes[i];
    }
    return code;
}
uint8_t button(int code) {
    switch (code) {
        case 6: return Punch;
        case 7: return Kick;
        case 8: case GamepadState::PowerKey: return Power;
        case 123: return Left;
        case 124: return Right;
        case 125: return Down;
        case 126: return Up;
        default: return 0;
    }
}
char letter(int code) {
    // Mac codes 31, 32, 34, 35 and 37 are not consecutive.
    constexpr int map[]{0,11,8,2,14,3,5,4,34,38,40,37,46,45,31,35,12,15,1,17,32,9,13,7,16,6,
                        29,18,19,20,21,23,22,26,28,25,47,27};
    constexpr std::string_view printable="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-";
    for (size_t i=0;i<printable.size();++i) if (code==map[i]) return printable[i];
    return 0;
}
unsigned number(const std::string& s) {
    unsigned n=0;
    for (char c:s) {
        if (c<'0' || c>'9' || n>99999) return 0;
        n=n*10+unsigned(c-'0');
    }
    return n;
}
}
Hub::Hub(const GameData& game,bool mobile,std::shared_ptr<const ui::narrow::Book> type):
    game_(game),type_(type?std::move(type):ui::movieType(game)),room_(game),mobile_(mobile) {}

void Hub::reset() {
    held_[0]=held_[1]=alternate_[0]=alternate_[1]=buffer_[0]=buffer_[1]=0;
    ready_[0]=ready_[1]=0;
    pressed_=-1;
    side_=choice_[0]=choice_[1]=0;
    confirm_=false;
}

void Hub::home() {
    room_.leave();
    setup_=edit_=false;
    reset();
}

void Hub::back() {
    if (room_.phase()==Phase::Playing) {
        const bool show=!confirm_;
        reset();
        confirm_=show;
    } else if (room_.phase()==Phase::Connect || room_.phase()==Phase::Error) {
        room_.leave();
        setup_=menu_>=2;
        field_=4;
        reset();
    } else if (edit_) edit_=false;
    else if (setup_ || room_.phase()!=Phase::Closed) home();
    else done_=true;
}

void Hub::begin() {
    reset();
    if (!setup_) {
        if (menu_<2) { room_.local(menu_==1); return; }
        setup_=true;
        note_.clear();
        fields_[1].clear();
        if (host()) {
            // Only a pairing code, never authentication or encryption.
            try {
                std::random_device gen;
                fields_[1]=std::to_string(std::uniform_int_distribution<int>(100000,999999)(gen));
            } catch (...) { note_="CHOOSE A SIX DIGIT CODE"; }
        }
        cursor_=0;
        field_=menu_==2?4:0;
        replace_=true;
        return;
    }
    edit_=false;
    const unsigned pin=number(fields_[1]),port=number(fields_[2]);
    if (menu_!=2 && fields_[0].empty()) { note_="ENTER ADDRESS"; field_=0; return; }
    if (pin<100000) { note_="USE SIX DIGITS STARTING FROM 1 TO 9"; field_=1; replace_=true; return; }
    if (!port || port>65535) { note_="USE PORT 1 TO 65535"; field_=2; replace_=true; return; }
    note_.clear();
    setup_=false;
    auto route=menu_==2?Route::Host:menu_==3?Route::Join:menu_==4?Route::RelayHost:Route::RelayJoin;
    room_.connect({route,menu_==2?"":fields_[0],port,pin,unsigned(delay_)},now_);
}

void Hub::navigate(int step) {
    do { field_=(field_+5+step)%5; } while (!enabled(field_));
    edit_=false;
    replace_=true;
    note_.clear();
}

void Hub::character(char ch) {
    if (field_>2) return;
    note_.clear();
    auto& txt=fields_[field_];
    if (ch=='<') {
        if (!txt.empty()) txt.pop_back();
    } else {
        if (field_ && (ch<'0' || ch>'9')) return;
        if (replace_) txt.clear();
        if (txt.size()<(field_==0?253u:field_==1?6u:5u)) txt.push_back(ch);
    }
    replace_=false;
}
int Hub::pickSide() const {
    if (room_.online()) return room_.seat();
    auto ready=[&](int i) { return room_.phase()==Phase::Result
        ?room_.choice(i)!=Vote::Pending:room_.locked(i); };
    if (ready(0)!=ready(1)) return ready(0)?1:0;
    return room_.config().cpu?0:side_;
}
void Hub::confirm(int seat,int row) {
    if (confirm_) {
        if (row) home();
        else back();
    } else if (room_.phase()==Phase::Result) {
        if (row==2 || room_.peerLeft()) home();
        else room_.vote(seat,row?Vote::Select:Vote::Again);
    }
}

void Hub::activate(int n) {
    if (n==Back) { back(); return; }
    if (confirm_ || room_.phase()==Phase::Result) { confirm(pickSide(),n); return; }
    if (room_.phase()==Phase::Closed && !setup_) { menu_=n; begin(); return; }
    if (setup_) {
        if (n==4) begin();
        else if (n==3 || n==5) {
            field_=3; edit_=false; delay_=std::clamp(delay_+(n==3?-1:1),1,int(MaxDelay));
        } else if (n<3) {
            field_=n; edit_=false; replace_=true;
        } else if (n==49) navigate(1);
        else if (n>=10) character(n==48?'<':characters[n-10]);
        return;
    }
    if (room_.phase()!=Phase::Select) return;
    int seat=pickSide();
    if (n>=1 && n<=14) room_.choose(seat,n,false);
    else if (n>=20 && n<25) room_.arena(n-20+6);
    else if (n==30 || n==31) {
        if (!room_.online() && !room_.config().cpu) side_=n-30;
    } else if (n==40 || n==41) {
        if (!localPair() && n-40!=seat) return;
        seat=n-40;
        room_.choose(seat,seat?room_.config().p2:room_.config().p1,true);
    }
}

void Hub::key(int code,bool pad) {
    if (code==53 || code==240 || code==241) { back(); return; }
    if (setup_) {
        // Keep real typing distinct from gamepad A/B, which normally
        // share the keyboard's Z/X bindings.
        if (!pad && letter(code) && field_<3) { character(letter(code)); return; }
        if (code==51) { character('<'); return; }
        if (pad && code==7) { back(); return; }
        if (code==48) { navigate(1); return; }
        if (edit_) {
            if (code==123 || code==124)
                cursor_=cursor_/10*10+(cursor_+(code==123?9:1))%10;
            if (code==125 || code==126) cursor_=(cursor_+(code==125?10:30))%40;
            if (code==6 || code==36 || code==49) activate(10+cursor_);
            return;
        }
        if (code==125 || code==126) navigate(code==125?1:-1);
        if (field_==3 && (code==123 || code==124)) activate(code==123?3:5);
        if (code==6 || code==36 || code==49 || (pad && code==35)) {
            if (field_==4) begin();
            else if (field_<3 && pad && code==6) edit_=true;
            else navigate(1);
        }
        return;
    }
    int dev;
    code=normalize(code,dev);
    if (code==53 || code==240) { back(); return; }
    auto phase=room_.phase();
    bool ok=code==36 || code==6 || code==49;
    int dir=code==124?1:code==123?-1:0,vert=code==125?1:code==126?-1:0;
    if (phase==Phase::Closed) {
        if (dir) menu_^=1;
        if (vert) menu_=(menu_+6+2*vert)%6;
        if (ok || code==35) begin();
        else if (code==7) back();
        return;
    }
    if (phase==Phase::Error || phase==Phase::Connect) {
        if (code==7 || (ok && phase==Phase::Error)) back();
        return;
    }
    int seat=localPair()?dev:pickSide();
    if (confirm_ || phase==Phase::Result) {
        if (confirm_) seat=0;
        const int count=confirm_?2:3;
        choice_[seat]=(choice_[seat]+count+dir+vert)%count;
        if (code==7 || code==35) back();
        else if (ok) confirm(seat,choice_[seat]);
    } else if (phase==Phase::Select) {
        int id=seat?room_.config().p2:room_.config().p1;
        if (dir) id=(id-1)/7*7+(id-1+7+dir)%7+1;
        if (vert) id=(id-1+7)%14+1;
        if (dir || vert || ok || code==35) room_.choose(seat,id,ok || code==35);
        if ((code==7 || code==48 || code==GamepadState::PowerKey) && seat==0)
            room_.arena(6+(room_.config().arena-5)%5);
    } else if (phase==Phase::Playing && code==35) back();
}

void Hub::handle(int code,bool down,MouseEvent mouse,bool pad) {
    if (done_) return;
    if (code<0) {
        int n=hit(mouse.x,mouse.y);
        if (mouse.type==MouseEvent::Type::Down) pressed_=n;
        if (mouse.type==MouseEvent::Type::Up) {
            if (n>=0 && n==pressed_) activate(n);
            pressed_=-1;
        }
        return;
    }
    if (playing()) {
        int seat;
        uint8_t bit=button(normalize(code,seat));
        if (bit) {
            if (seat && !localPair()) return;
            // LiveInput merges shared keyboard/pad codes. P2's pad
            // and P1's trigger have their own codes, so keep these
            // contributions separate until the simulation samples them.
            auto& held=code>=GamepadState::SecondPad ? alternate_[seat] : held_[seat];
            if (down) { held|=bit; buffer_[seat]|=bit; }
            else held&=~bit;
            return;
        }
    }
    if (down) key(code,pad);
}

void Hub::tick(uint64_t now) {
    now_=now;
    ++pulse_;
    if (done_ || (confirm_ && !room_.online())) return;
    const auto before=room_.phase();
    const bool sample=room_.sampling();
    const auto fight=room_.fight();
    int waiting[2]{};
    for (int i=0;i<2;++i) {
        if (ready_[i]) --ready_[i];
        if (fight) waiting[i]=fight->state().side[i].recharge;
    }
    room_.tick(held_[0]|alternate_[0]|buffer_[0],held_[1]|alternate_[1]|buffer_[1],now);
    if (sample) buffer_[0]=buffer_[1]=0;
    if (before!=room_.phase()) reset();
    else if (fight && fight==room_.fight() && fight->state().phase==2)
        for (int i=0;i<2;++i) if (waiting[i] && !fight->state().side[i].recharge) ready_[i]=15;
}

} // namespace bb::versus
