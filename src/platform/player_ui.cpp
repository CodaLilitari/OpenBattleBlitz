#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
#include "player_ui.hpp"
#include "version.hpp"
#include "movie_type.hpp"
#include <chrono>
#include <fstream>

#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cmath>
#include <string_view>

namespace bb {
namespace {
constexpr int firstRow=70, step=24, rowCount=int(PlayerUi::Action::Quit);
using Action=PlayerUi::Action;
struct Target {
    int channel, x, y, hitX, hitY;
};

LVal property(const LVal& val, const char* name) {
    if (val.inst) {
        if (auto p=val.inst->findPropPtr(name)) return *p;
    }
    return LVal::makeVoid();
}

bool clickable(const DirectorEngine& engine, int id) {
    const auto& s=engine.stage().sprite(id);
    if (!s.visible || !s.isPresent() || !s.scriptInstanceList) return false;
    const auto& scripts=engine.game().scripts;
    for (auto& v:s.scriptInstanceList->items) {
        if (!v.inst || size_t(v.inst->scriptId)>=scripts.size()) continue;
        auto& h=scripts[v.inst->scriptId].handlerByLowerName;
        if (h.contains("mousedown") || h.contains("mouseup")) return true;
    }
    return false;
}

std::vector<Target> controls(const DirectorEngine& engine) {
    const auto& stage=engine.stage();
    std::vector<Target> out;
    for (int i=1;i<=kChannelCount;++i) {
        if (!clickable(engine,i)) continue;
        auto r=stage.sprite(i).getRect();
        int l=std::max(0,r.left), t=std::max(0,r.top);
        int w=std::min(stage.width(),r.right)-l, h=std::min(stage.height(),r.bottom)-t;
        if (w<=0 || h<=0) continue;
        // Transparent pixels and overlaid art can make the center miss.
        // Selection rings sometimes cover everything but a one pixel edge.
        int cx=l+w/2, cy=t+h/2;
        for (auto [x,y]:{std::pair{cx,cy},{l+w/4,cy},{l+w*3/4,cy},{cx,t+h/4},{cx,t+h*3/4},
                         {l,cy},{l+w-1,cy},{cx,t},{cx,t+h-1},{l,t},{l+w-1,t+h-1}}) {
            if (stage.spriteAt(x,y)==i) { out.push_back({i,cx,cy,x,y}); break; }
        }
    }
    return out;
}

bool title(const DirectorEngine& engine) {
    for (int id=1; id<=kChannelCount; ++id) {
        const auto& s=engine.stage().sprite(id);
        if (s.visible && s.member && s.member->castLib==10 &&
            (s.member->number==53 || (s.member->number>=35 && s.member->number<=38))) return true;
    }
    return false;
}
bool accept(int code) { return code==36 || code==6 || code==49; }
bool arrow(int code) { return code>=123 && code<=126; }
} // namespace

PlayerPreferences PlayerPreferences::read(const std::filesystem::path& root) {
    std::error_code ec;
    auto file=root/"player.cfg";
    if (root.empty() || !std::filesystem::is_regular_file(std::filesystem::symlink_status(file,ec)) ||
        std::filesystem::file_size(file,ec)>96) return {};
    std::ifstream stream(file);
    std::string header, extra;
    PlayerPreferences prefs;
    if (!(stream>>header>>prefs.sharp>>prefs.panels>>prefs.automatic>>prefs.volume) ||
        header!="OBB-PLAYER-1" || (stream>>extra) || prefs.volume<0 || prefs.volume>100) return {};
    return prefs;
}

bool PlayerPreferences::save(const std::filesystem::path& root) const {
    namespace fs=std::filesystem;
    if (root.empty()) return false;
    const auto file=root/"player.cfg";
    const auto pending=root/("pref-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::error_code ec;
    fs::create_directories(root,ec);
    if (ec || !fs::create_directory(pending,ec)) return false;
    const auto temp=pending/"player.cfg";
    std::ofstream stream(temp);
    stream<<"OBB-PLAYER-1 "<<sharp<<' '<<panels<<' '<<automatic<<' '<<volume<<'\n';
    stream.close();
    bool saved=false;
    if (stream) {
#ifdef _WIN32
        saved=MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
        fs::rename(temp,file,ec);
        saved=!ec;
#endif
    }
    if (!saved) fs::remove(temp,ec);
    fs::remove(pending,ec);
    return saved;
}

void PlayerUi::configure(const std::filesystem::path& settings, DirectorEngine& engine, bool picture) {
    audio.route(engine.audio());
    type_=ui::movieType(engine.game());
    root=settings;
    prefs=PlayerPreferences::read(settings);
    hd=picture;
    engine.audio().setMaster(prefs.volume);
}

void PlayerUi::apply(DirectorEngine& engine, Action action) {
    auto& audio=engine.audio();
    switch (action) {
        case Action::Picture: hd=!hd; return;
        case Action::Sound:
            if (engine.game().soundCount) audio.setEnhanced(!audio.isEnhanced());
            return;
        case Action::Mute: audio.setMuted(!audio.isMuted()); return;
        case Action::Filter: prefs.sharp=!prefs.sharp; break;
        case Action::Panels: prefs.panels=!prefs.panels; break;
        case Action::Automatic: prefs.automatic=!prefs.automatic; break;
        case Action::Volume: break;
        case Action::Fullscreen: if (mobile) touch=!touch; return;
        default: return;
    }
    if (!root.empty() && !prefs.save(root)) {
        if (action==Action::Automatic) prefs.automatic=!prefs.automatic;
        updateText="Save failed";
    }
}

bool PlayerUi::inFight(const DirectorEngine& engine) {
    auto screen=property(property(engine.getGlobal("g"),"main"),"screen");
    return property(screen,"player").inst && property(screen,"enemy").inst;
}

bool PlayerUi::navigate(DirectorEngine& engine, int code) {
    if (!(arrow(code) || accept(code) || code==48) || inFight(engine)) return false;
    auto list=controls(engine);
    if (list.empty()) return false;
    auto current=std::find_if(list.begin(),list.end(),[&](const Target& a){return a.channel==focus_;});
    const auto* next=&list.front();
    if (code==48) {
        if (current!=list.end() && ++current!=list.end()) next=&*current;
    } else {
        if (current!=list.end()) next=&*current;
        if (arrow(code)) {
            const auto here=*next;
            int best=INT_MAX;
            for (auto& t:list) {
                int dx=t.x-here.x, dy=t.y-here.y;
                int forward=code==123?-dx:code==124?dx:code==125?dy:-dy;
                int side=std::abs(code<125?dy:dx);
                // Allow staggered rows. A few pixels of baseline jitter
                // between adjacent buttons should not steal an Up press.
                if (forward<=0 || forward*4<side) continue;
                int score=forward+side*2;
                if (score<best) { best=score; next=&t; }
            }
        }
    }
    focus_=next->channel;
    engine.setMousePos(next->hitX,next->hitY);
    if (accept(code)) {
        engine.queueMouseEvent(MouseEvent::Type::Down,next->hitX,next->hitY);
        engine.queueMouseEvent(MouseEvent::Type::Up,next->hitX,next->hitY);
    }
    return true;
}

void PlayerUi::toggle(DirectorEngine& engine) {
    active_=!active_;
    row_=0;
    pressed_=-1;
    confirm_=false;
    if (active_) {
        for (int i=0;i<256;++i) engine.setKeyState(i,false);
        engine.queueMouseEvent(MouseEvent::Type::Up,-1,-1);
    }
    engine.audio().suspend(active_);
}

void PlayerUi::enterVersus(DirectorEngine& engine) {
    if (!active_) toggle(engine);
    active_=false;
    focus_=0;
    titlePressed_=false;
    hub_=std::make_unique<versus::Hub>(engine.game(),mobile,type_);
}

void PlayerUi::soundFocus(DirectorEngine& engine,bool active) {
    auto& mixer=engine.audio();
    mixer.suspend(!active || open());
    if (hub_ && hub_->room().fight()) {
        auto& match=hub_->room().fight()->audio();
        match.setMaster(prefs.volume);
        if (match.isEnhanced()!=mixer.isEnhanced()) match.setEnhanced(mixer.isEnhanced());
        if (match.isMuted()!=mixer.isMuted()) match.setMuted(mixer.isMuted());
        match.suspend(!active || hub_->muted());
        audio.route(mixer,hub_->room().fight());
    } else audio.route(mixer);
}

void PlayerUi::activate(DirectorEngine& engine,int direction) {
    auto action=Action(row_+1);
    if (direction && action!=Action::Volume) return;
    if (action==Action::Versus) { enterVersus(engine); return; }
    if (action==Action::Resume) { toggle(engine); return; }
    if (action==Action::Quit && !confirm_) { confirm_=true; return; }
    if (action==Action::Volume) {
        int level=prefs.volume+(direction<0?-10:10);
        prefs.volume=(!direction && level>100)?0:std::clamp(level,0,100);
        engine.audio().setMaster(prefs.volume);
    }
    actions_.push_back(action);
}

bool PlayerUi::handle(DirectorEngine& engine,int code,bool down,MouseEvent mouse) {
    if (code<0) {
        if (!active_) {
            focus_=0;
            bool over=mouse.x>=430 && mouse.x<590 && mouse.y>=364 && mouse.y<400 && title(engine);
            if (mouse.type==MouseEvent::Type::Down) titlePressed_=over;
            if (mouse.type==MouseEvent::Type::Up && titlePressed_) {
                titlePressed_=false;
                if (over) enterVersus(engine);
                return true;
            }
            return over || titlePressed_;
        }
        int y=mouse.y-firstRow;
        const int row=(mouse.x>=94 && mouse.x<506 && y>=0 && y<step*rowCount)?y/step:-1;
        if (row>=0 && row_!=row) { row_=row; confirm_=false; }
        if (mouse.type==MouseEvent::Type::Down) pressed_=row;
        if (mouse.type==MouseEvent::Type::Up) {
            if (row>=0 && row==pressed_) activate(engine,Action(row+1)==Action::Volume ? (mouse.x<300?-1:1):0);
            pressed_=-1;
        }
        return true;
    }
    if (!down) {
        const bool eat=active_ || swallowed_[code];
        swallowed_[code]=false;
        return eat;
    }
    if (code==VersusKey) enterVersus(engine);
    else if (code==MenuKey || (active_ && (code==53 || code==7))) {
        toggle(engine);
    } else if (active_) {
        if (code==125 || code==126 || code==48) {
            row_=(row_+rowCount+(code==126?-1:1))%rowCount;
            confirm_=false;
        }
        if (accept(code) || code==35 || code==123 || code==124) activate(engine,code==123?-1:code==124?1:0);
    } else if (!navigate(engine,code)) return false;
    swallowed_[code]=true;
    return true;
}

std::vector<KeyTransition> PlayerUi::take(LiveInput& input,DirectorEngine& engine,double through) {
    if (focus_ && (!clickable(engine,focus_) || inFight(engine))) focus_=0;
    auto keys=input.take(engine,through,[&](int c,bool d,MouseEvent m,bool pad) {
        if (hub_) {
            if (c>=0) swallowed_[c]=d;
            hub_->handle(c,d,m,pad);
            return true;
        }
        if (c>=GamepadState::SecondPad && c<=GamepadState::PowerKey) return true;
        return handle(engine,c,d,m);
    });
    if (open()) keys.clear();
    if (hub_) {
        hub_->tick(uint64_t(std::max(through,0.)));
        if (hub_->done()) hub_.reset();
        soundFocus(engine,true);
    }
    return keys;
}

PlayerUi::Action PlayerUi::pop() {
    if (actions_.empty()) return Action::None;
    auto result=actions_.front();
    actions_.pop_front();
    return result;
}

namespace {
using namespace bb::ui;
std::vector<uint32_t> skyline(bool right) {
    constexpr int w=PlayerUi::PanelWidth,h=PlayerUi::PanelHeight;
    std::vector<uint32_t> image(w*h);
    Canvas c{image,w,h,1};
    for (int y=0;y<h;++y) {
        c.box(0,y,w,1,0xff0c0e15u+0x000c0c03u*(y/68));
        int start=(right?y:-y)/2;
        if (y%5==0) for (int x=start%6;x<w;x+=6) c.box(x,y,1,1,0xff3d421e);
    }
    for (int y=0;y<56;++y) {
        int x=y<28?39+(28-y)/2:52-(y-28)/2;
        int width=y<28?y/2+6:(56-y)/2+2;
        c.box(x-width/2,54+y,width,1,right?0xffcf354a:mint);
    }
    // Receding silhouettes and a different skyline on each side of the stage.
    for (int layer=0;layer<3;++layer) {
        int step=13+layer*5;
        for (int x=-4;x<w;x+=step) {
            int id=(x+13)*(right?73:37)+layer*31;
            int roof=150+65*layer+id%83;
            uint32_t color=layer==0?0xff25291c:layer==1?0xff101414:navy;
            c.box(x+3,roof-7,step/3,7,color);
            if (id%3==1) c.box(x+5,roof-27,1,20,color);
            c.box(x,roof,step-1,h-roof,color);
            for (int u=x+2;u<x+step-3;u+=5) for (int y=roof+6;y<h;y+=9) {
                int n=(u*67+y*89+id)%19;
                if (n<10) c.box(u,y,2,3,n==1?0xffbfaa45:0xff4c5226);
            }
        }
    }
    c.box(right?0:w-1,0,1,h,0xff3f5004);
    return image;
}
} // namespace

std::vector<uint8_t> PlayerUi::touchInk() const {
    constexpr std::string_view keys="ZXCP12I";
    // Four-byte aligned rows for Bitmap.Config.ALPHA_8. Each mask fits
    // the same 28 x 56 rectangle regardless of viewport and game scale.
    const auto& font=ui::narrow::bank(3,2);
    const auto& rows=type_ ? type_->pages[ui::narrow::Book::page(3,2)] : font.cover;
    std::vector<uint8_t> alpha(keys.size()*28*56);
    for (size_t i=0;i<keys.size();++i) {
        size_t glyph=ui::narrow::alphabet.find(keys[i]);
        for (int y=0;y<56;++y) for (int x=0;x<26;++x) {
            size_t src=(glyph*font.height+y*font.height/56)*font.pitch+x*font.pitch/26;
            alpha[(i*56+y)*28+x+1]=uint8_t((rows[src]*255+8)/16);
        }
    }
    return alpha;
}

const std::vector<uint32_t>& PlayerUi::panel(bool right) {
    static const auto left=skyline(false), other=skyline(true);
    return right?other:left;
}

const std::vector<uint32_t>& PlayerUi::pixels(const DirectorEngine& engine,bool enhanced) {
    const auto& stage=engine.stage();
    if (hub_) return hub_->pixels(stage.displayScale(enhanced));
    const auto& source=stage.displayBuffer(enhanced);
    const bool showTitle=!active_ && title(engine);
    if (!active_ && !focus_ && !showTitle) return source;
    surface_=source;
    Canvas c{surface_,stage.width(),stage.height(),stage.displayScale(enhanced),type_.get()};
    if (active_) {
        for (auto& p:surface_) p=0xff000000u | ((p&0x00fcfcfcu)>>2);
        c.box(91,20,426,366,navy);
        c.box(87,16,426,366,mint);
        c.box(89,18,422,362,navy);
        c.box(89,18,422,40,mint);
        c.text(108,28,"QUICK SETTINGS",navy,3);
        c.text(408,33,"PAUSED",navy);
        for (int x=379;x<392;x+=6) for (int i=0;i<28;++i) c.box(x-i/3,24+i,3,1,navy);
        std::array<std::string,rowCount> values{
            ">",hd?(engine.game().textureCount?"HD PACK":"INK 2X"):"ORIGINAL",
            !engine.game().soundCount?"SETUP NEEDED":engine.audio().isEnhanced()?"HD AUDIO":"ORIGINAL",
            "< "+std::to_string(prefs.volume)+"% >",engine.audio().isMuted()?"ON":"OFF",
            prefs.sharp?"SHARP":"SMOOTH",prefs.panels?"SKYLINE":"BLACK",
            mobile?(touch?"ON":"OFF"):(fullscreen?"FULLSCREEN":"WINDOWED"),
            !allowUpdates?(prefs.automatic?"TURN OFF":"OFFLINE"):prefs.automatic?"ON":"OFF",updateText,"LOCAL / ONLINE",confirm_?"PRESS AGAIN":""};
        const std::string updateLabel=std::string("UPDATE ")+playerVersion;
        const char* labels[rowCount]={"RESUME","PICTURE","SOUND","VOLUME","MUTE","FILTER","SIDE PANELS",
                                      mobile?"TOUCH PAD":"DISPLAY","AUTO UPDATE",updateLabel.c_str(),"VERSUS",mobile?"BACK TO SETUP":"QUIT"};
        for (int i=0;i<rowCount;++i) {
            int y=firstRow+step*i;
            bool selected=i==row_;
            c.box(94,y,412,step-2,selected?honey:i%2?0xff151806:0xff202609);
            c.box(94,y,4,step-2,selected?ice:steel);
            c.text(111,y+4,labels[i],selected?navy:ice);
            auto value=values[i].substr(0,17);
            c.text(490-int(value.size())*12,y+4,value,selected?navy:mint);
        }
        c.text(108,362,mobile?"TAP TO CHANGE   /   BACK TO RESUME":"ARROWS OR PAD   /   ENTER OR A   /   ESC TO RESUME",ice,1);
    } else if (clickable(engine,focus_)) {
        auto r=stage.sprite(focus_).getRect();
        for (int i:{-1,1}) for (int j:{-1,1}) {
            int x=std::clamp(i<0?r.left:r.right-1,2,c.width-3);
            int y=std::clamp(j<0?r.top:r.bottom-1,2,c.height-3);
            c.box(x-(i<0?1:12),y-2,14,5,navy);
            c.box(x-2,y-(j<0?1:12),5,14,navy);
            c.box(x-(i<0?0:11),y-1,12,3,honey);
            c.box(x-1,y-(j<0?0:11),3,12,honey);
        }
    }
    if (showTitle) {
        bb::versus::Ink pen(surface_.data(),c.width*c.scale,c.height*c.scale,c.scale);
        pen.poly(steel,{{430,367},{588,367},{576,399},{442,399}});
        pen.poly(0,{{433,369},{585,369},{575,397},{443,397}});
        c.text(mobile?462:451,376,"VERSUS",mint);
        c.text(mobile?550:544,376,mobile?">":"F8",honey);
    }
    return surface_;
}
} // namespace bb
