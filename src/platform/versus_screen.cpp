#include "versus_hub.hpp"
#include "pixel_font.hpp"
#include <string_view>

namespace bb::versus {
namespace {
using namespace bb::ui;
using std::string_view;
using std::to_string;
constexpr Color rose=0xffff5369,shadow=0xff050918,blue=0xff152942,slate=0xff294967,grey=0xff9bbad3;
constexpr Color sideColor[2]{mint,rose};
constexpr Color solid(Color c) { return c|0xff000000; }
std::string seat(int i,bool cpu) { return i?(cpu?"CPU":"P2"):"P1"; }
const char* scenes[]{"DOWNTOWN","UNDERPASS","ROOFTOP","MOONLIT RUINS","FACTORY"};
struct Rect {
    int x,y,w,h;
    bool has(int a,int b) const { return a>=x && a<x+w && b>=y && b<y+h; }
    int cx() const { return x+w/2; }
    int cy() const { return y+h/2; }
};
constexpr Rect backButton{12,9,80,29};
constexpr Rect go{150,347,300,36};
Rect mode(int i) { return {23+(i%2)*280,105+(i/2)*65,272,56}; }
Rect banner(int i) { return {22+i*287,49,269,54}; }
Rect card(int i) { return {22+(i%7)*80,111+(i/7)*71,76,65}; }
Rect arena(int i) { return {22+i*112,260,108,55}; }
Rect lock(int i) { return {22+i*281,325,275,38}; }
Rect option(int i,int n) { return {146,191+(3-n)*14+i*43,308,36}; }
Rect field(int i) { return {36,50+i*36,528,31}; }
Rect padKey(int i) { return {36+i%10*53,199+i/10*33,50,29}; }
std::string two(int n) { return (n<10?"0":"")+to_string(std::clamp(n,0,99)); }
std::string who(const Room& r) {
    return r.online()?"ONLINE / YOU ARE "+seat(r.seat(),false):r.config().cpu?"CPU DUEL":"LOCAL / 2 PLAYERS";
}

// The picker and HUD use the same assets the player installed. All menus
// and pointer rectangles stay in the movie's 600 by 400 coordinate space.
struct Sheet:Canvas {
    Ink pen;
    const GameData& game;
    Sheet(std::vector<Color>& data,int n,const GameData& g):
        Canvas{data,600,400,n},pen(data.data(),600*n,400*n,n),game(g) {}
    void center(int x,int y,string_view s,Color c,int z=2) {
        text(x-(int(s.size())*6-1)*z/2,y,s,c,z);
    }
    void right(int x,int y,string_view s,Color c,int z=2) {
        text(x-(int(s.size())*6-1)*z,y,s,c,z);
    }
    void fill(Rect r,Color c) { box(r.x,r.y,r.w,r.h,solid(c)); }
    void slash(Rect r,Color c,int k=8) {
        double x=r.x,y=r.y,w=r.w,h=r.h;
        pen.poly(c,{{x+k,y},{x+w,y},{x+w-k,y+h},{x,y+h}});
    }
    void button(Rect r,string_view label,bool focus=false,Color c=honey,int z=2) {
        slash({r.x+3,r.y+4,r.w,r.h},shadow);
        slash(r,focus?c:slate);
        slash({r.x+2,r.y+2,r.w-4,r.h-4},focus?c:blue);
        center(r.cx(),r.cy()-7*z/2,label,focus?shadow:ice,z);
    }
    void background() {
        for (int y=0;y<400;++y)
            box(0,y,600,1,solid(tint(0x162a50,0x061126,y*256/400)));
        pen.poly(0x19385c,{{0,0},{352,0},{210,400},{0,400}});
        pen.poly(0x133452,{{0,0},{252,0},{75,400},{0,400}});
        pen.poly(0x132341,{{355,0},{600,0},{600,400},{230,400}});
        for (int i=0;i<10;++i) {
            double a=40.+i*61;
            pen.poly(i%2?0x102945:0x1d3858,{{a,0},{a+19,0},{210,400}});
        }
        for (int y=3;y<400;y+=7)
            for (int x=(y/7%2)*4;x<600;x+=8)
                if (x<120-y/5 || x>550-y/6) box(x,y,y%3?2:1,2,x>300?0xff2b4265:0xff285479);
        for (int i=0;i<33;++i) {
            int x=19*i-3, h=34+(i*73)%65;
            box(x,400-h,20,h,blue);
            box(x+2,395-h,12,6,blue);
            if (i%3==0) box(x+10,383-h,1,18,blue);
            for (int j=x+3;j<x+17;j+=5)
                for (int y=406-h;y<396;y+=8) if ((y+j*i)%5==1) box(j,y,2,3,steel);
        }
        box(0,371,600,29,shadow);
        box(0,371,600,1,slate);
        box(0,0,300,3,mint);
        box(300,0,300,3,rose);
    }
    void header(string_view title,string_view badge={}) {
        button(backButton,"< BACK",false,honey,1);
        center(300,16,title,ice);
        right(582,19,badge,mint,1);
    }
    void logo() {
        // Six hand-lettered, interlocking speed blocks.
        for (int i=0;i<2;++i) {
            double dy=i?0:4;
            auto d=pen.italic({188,14+dy},.205);
            auto c=i?honey:shadow;
            d.poly(c,{{0,0},{14,0},{20,35},{29,0},{43,0},{27,53},{12,53}});
            d.poly(c,{{45,0},{78,0},{76,12},{58,12},{58,20},{74,20},{74,31},{58,31},
                      {58,41},{78,41},{78,53},{45,53}});
            d.poly(c,{{81,0},{110,0},{117,7},{117,24},{111,30},{120,53},{105,53},{97,33},
                      {94,33},{94,53},{81,53}});
            d.box(shadow,94,12,10,10);
            for (int x:{122,200}) {
                auto s=d.local({double(x),0});
                s.poly(c,{{7,0},{36,0},{36,12},{14,12},{14,20},{30,20},{36,26},{36,46},
                          {29,53},{0,53},{0,41},{22,41},{22,32},{7,32},{0,25},{0,7}});
            }
            d.poly(c,{{161,0},{174,0},{174,41},{184,41},{184,0},{197,0},{197,46},{190,53},
                      {168,53},{161,46}});
        }
        center(300,80,"FIRST TO TWO   /   14 FIGHTERS   /   5 ARENAS",ice,1);
    }
    void photo(Rect r,int id,bool reverse=false,bool alt=false) {
        auto accent=roster[id].accent;
        auto data=game.findMemberByName(std::string("hud_portrait_")+roster[id].script,3);
        const int w=r.w*scale,h=r.h*scale;
        const auto b=data?data->bitmap:nullptr;
        const bool hd=b && scale>1 && b->texture;
        const int sw=b?(hd?b->texture->width:b->width):0,sh=b?(hd?b->texture->height:b->height):0;
        std::vector<Color> scratch;
        if (id>OriginalCount) {
            scratch.resize(w*h);
            Ink tile(scratch.data(),w,h,scale);
            tile.poly(tint(accent,shadow,135),{{0.,0.},{r.w*.93,0.},{r.w*.65,double(r.h)},{0.,double(r.h)}});
            tile.poly(accent,{{0.,r.h*.76},{r.w*.56,0.},{r.w*.84,0.},{r.w*.05,double(r.h)}});
            portrait(tile,id,alt,{r.w*.49,r.h*.50},r.h/24.);
        }
        for (int y=0;y<h;++y) for (int j=0;j<w;++j) {
            int x=reverse?w-1-j:j;
            Color col=solid(tint(accent,shadow,198));
            if (!scratch.empty()) {
                if (Color ink=scratch[y*w+x]) col=ink;
            } else if (sw>0 && sh>0) {
                auto& p=hd?b->texture->pixels:b->pixels;
                size_t ix=size_t(y*sh/h)*sw+x*sw/w;
                if (ix<p.size() && (p[ix]>>24)>122 && (p[ix]&0xffffffu)!=b->keyColorRGB)
                    col=solid(p[ix]);
            }
            image[(r.y*scale+y)*width*scale+r.x*scale+j]=col;
        }
    }
    void landscape(Rect r,int n) {
        auto data=game.findMemberByName(std::string(roster[n+6].script)+"_background");
        if (!data || !data->bitmap) return;
        auto& b=*data->bitmap;
        int w=r.w*scale,h=r.h*scale;
        int crop=std::min(b.width,b.height*w/h);
        if (crop<1 || b.height<1) return;
        for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
            size_t ix=size_t(y*b.height/h)*b.width+(b.width-crop)/2+x*crop/w;
            if (ix<b.pixels.size()) image[(r.y*scale+y)*width*scale+r.x*scale+x]=solid(b.pixels[ix]);
        }
    }
    void modes(int focus,bool mobile) {
        button(backButton,"< SOLO",false,ice,1);
        logo();
        constexpr const char* labels[]{"LOCAL 2P","VS CPU","HOST","JOIN","RELAY HOST","RELAY JOIN"};
        constexpr const char* desc[]{"SHARE THIS DEVICE","PICK YOUR OPPONENT","DIRECT CONNECTION",
                                     "FRIEND ADDRESS","CREATE PRIVATE ROOM","USE A ROOM CODE"};
        constexpr int ids[]{11,14,1,12,13,2};
        for (int i=0;i<6;++i) {
            auto r=mode(i);
            auto col=i%2?rose:mint;
            bool on=focus==i;
            slash({r.x+4,r.y+5,r.w,r.h},shadow,13);
            slash(r,on?honey:slate,13);
            slash({r.x+2,r.y+2,r.w-4,r.h-4},on?honey:navy,13);
            photo({r.x+16,r.y+7,76,42},ids[i],false);
            box(r.x+13,r.y+7,3,42,on?shadow:col);
            text(r.x+103,r.y+12,labels[i],on?navy:ice);
            text(r.x+103,r.y+35,desc[i],on?navy:grey,1);
            if (on) text(r.x+241,r.y+19,">",navy);
        }
        for (int i=0;i<2;++i) {
            int x=34+280*i;
            text(x,315,seat(i,false),sideColor[i]);
            text(x+38,315,mobile?(i?"RIGHT / PAD 2":"LEFT / PAD 1"):(i?"WASD   F G H":"ARROWS   Z X C"),ice);
            text(x+38,341,mobile?(i?"BOTH CAN PLAY ON ONE SCREEN":"TAP A MODE TO PLAY"):
                 "MOVE     PUNCH  KICK  POWER",grey,1);
        }
        center(300,382,"PRIVATE PLAY   /   TRUSTED PEERS ONLY   /   BOTH NEED THE SAME ORIGINAL",grey,1);
    }
    void select(const Room& room,int focus,bool mobile) {
        header("CHOOSE FIGHTERS",who(room));
        const auto& cfg=room.config();
        int ids[]{cfg.p1,cfg.p2};
        for (int i=0;i<2;++i) {
            const int n=ids[i];
            auto r=banner(i);
            auto col=sideColor[i];
            fill(r,i==focus?col:slate);
            fill({r.x+2,r.y+2,r.w-4,r.h-4},navy);
            bool reverse=i==1;
            photo({r.x+(reverse?r.w-98:4),r.y+4,94,46},n,reverse,reverse && ids[0]==ids[1]);
            int x=r.x+(i?12:107);
            text(x,r.y+7,seat(i,cfg.cpu)+(room.locked(i)?" / READY":n>OriginalCount?" / GUEST":" / ORIGINAL"),col,1);
            text(x,r.y+20,roster[n].name,ice);
            text(x,r.y+40,roster[n].technique,honey,1);
        }
        for (int id=1;id<=FighterCount;++id) {
            bool a=id==ids[0],b=id==ids[1];
            auto r=card(id-1);
            fill(r,a && b?honey:a?mint:b?rose:slate);
            fill({r.x+2,r.y+2,r.w-4,r.h-4},shadow);
            photo({r.x+3,r.y+3,r.w-6,43},id);
            if (a || b) for (int i=0;i<2;++i) {
                if (id!=ids[i]) continue;
                int x=r.x+(i?55:1);
                box(x,r.y+1,20,15,sideColor[i]);
                text(x+4,r.y+5,i?"P2":"P1",shadow,1);
            }
            center(r.cx(),r.y+51,roster[id].name,a || b?ice:id>10?honey:grey,1);
        }
        for (int i=0;i<5;++i) {
            auto r=arena(i);
            bool on=cfg.arena==i+6;
            fill(r,on?honey:slate);
            landscape({r.x+2,r.y+2,r.w-4,r.h-17},i);
            if (!on) box(r.x+2,r.y+r.h-15,r.w-4,13,blue);
            center(r.cx(),r.y+r.h-12,scenes[i],on?shadow:ice,1);
        }
        for (int i=0;i<2;++i) {
            bool owned=room.online()?room.seat()==i:cfg.cpu?focus==i:true;
            auto label=seat(i,cfg.cpu);
            if (room.locked(i)) label+=" READY";
            else if (!owned) label+=" PICK";
            else label="LOCK "+label+(mobile?"":room.online() || cfg.cpu || !i?" / Z":" / F");
            button(lock(i),label,owned && !room.locked(i),sideColor[i]);
        }
        center(300,382,mobile?"TAP A FIGHTER AND ARENA THEN LOCK   /   GOLD NAMES ARE GUESTS":
               room.online()?"ARROWS TO PICK   /   Z TO LOCK   /   HOST CHOOSES ARENA WITH X   /   ESC LEAVES":
               "P1 ARROWS / Z    P2 WASD / F    ARENA X    PAD A TO LOCK    ESC BACK",grey,1);
    }
    void overlay() {
        for (auto& px:image) px=0xff050614+((px&0xfcfcfc)>>2);
        fill({112,82,382,247},shadow);
        fill({108,78,384,247},mint);
        fill({110,80,380,243},navy);
        for (int j=0;j<5;++j) slash({114+12*j,85,10,18},steel,6);
        for (int j=0;j<5;++j) slash({426+12*j,300,10,18},steel,6);
    }
    void prompt(const Room& room,bool pause,const int* choices) {
        overlay();
        bool cpu=room.config().cpu;
        int count=pause?2:3;
        std::string main=room.online()?"LEAVE MATCH":"PAUSED";
        std::string sub=room.online()?"THE FIGHT CONTINUES WHILE THIS MENU IS OPEN":"FIRST TO TWO ROUNDS";
        if (!pause) {
            int who=room.fight()->state().winner;
            main=who==3?"DRAW":seat(who-1,cpu)+" WINS";
            const auto& sides=room.fight()->state().side;
            sub=to_string(sides[0].wins)+"  /  "+to_string(sides[1].wins);
            if (who!=3) sub=std::string(roster[sides[who-1].id].name)+"   "+sub;
        }
        center(300,108,main,honey,3);
        center(300,147,sub,ice,pause?1:2);
        if (room.peerLeft()) {
            button(option(0,1),"LEAVE ROOM",true);
            center(300,288,"PEER LEFT AFTER THE MATCH",grey,1);
            return;
        }
        for (int i=0;i<count;++i) {
            auto r=option(i,count);
            int first=room.online() && !pause?room.seat():0;
            button(r,pause?(i?"LEAVE MATCH":"RESUME"):(i==0?"REMATCH":i==1?"PICK AGAIN":"LEAVE ROOM"),choices[first]==i);
            if (!pause) for (int j=0;j<2;++j) {
                auto v=room.choice(j);
                if (v==Vote::Pending && ((cpu && j) || (room.online() && j!=room.seat()))) continue;
                if ((v==Vote::Pending?choices[j]:v==Vote::Again?0:1)!=i) continue;
                int x=j?416:157;
                box(x,r.y+8,30,20,sideColor[j]);
                center(x+15,r.y+15,v==Vote::Pending?seat(j,cpu):"YES",shadow,1);
            }
        }
        center(300,343,pause?"CHOOSE RESUME OR LEAVE":cpu?"CHOOSE THE NEXT MATCH":"BOTH PLAYERS VOTE   /   PICK AGAIN TAKES PRIORITY",ice,1);
    }
};

void effect(Ink pen,const Stage& stage,const Combatant& f) {
    if ((!f.fx && !f.impact) || f.channel<1 || f.channel>kChannelCount) return;
    const auto& ch=stage.sprite(f.channel);
    const double x=ch.locH, offset=x-f.x, ground=ch.locV-f.y;
    auto d=pen.local({offset+f.target,ground},{0,1},1,f.facing);
    const double t=f.fx;
    auto col=roster[f.id].accent;
    if (f.id==RedX) {
        if (t<6) {
            d.oval(0x4d0712,{0,0},36,4);
            d.oval(rose,{0,0},t*5,2);
        }
        if (t>=6 && t<13) {
            for (int i=0;i<6;++i) {
                double y=ground-26-17*i;
                pen.taper(i%2?0xff2944:0x830d26,
                    {offset+f.origin+(t-6)*(f.target-f.origin)/7,y+15},
                    {offset+f.target,y},.2,2);
            }
        }
        for (int n=0;n<(t<6?1:2);++n) {
            auto stamp=pen.local({offset+(n?f.target:f.origin),ground-74},{0,1},t<6?.25+t*.11:(17-t)*.10);
            for (int i:{-1,1}) {
                stamp.taper(0x380618,{i*38.,-47},{0,0},0,7);
                stamp.taper(0x380618,{-i*43.,47},{0,0},0,7);
                stamp.taper(0xf3133b,{i*36.,-45},{0,0},0,5);
                stamp.taper(0xff2533,{-i*41.,45},{0,0},0,5);
            }
        }
    } else if (f.id==Terra && t) {
        d.oval(0x321d22,{0,2},63,5);
        d.oval(honey,{0,1},t<16?8+t*3:55,3);
        if (t<16) {
            for (int i:{-1,1}) {
                d.stroke(0xfccc37,2,{{i*63.,4},{i*44.,2},{i*55.,-4},{i*16.,0}});
                d.shape(0xfdaf26,{{i*61.,-14},{i*51.,-19},{i*58.,-31}},1);
            }
        } else {
            for (int i=-2;i<=2;++i) {
                const double peak=(120-std::abs(i)*24)*(t<19?(t-15)/3:(29-t)/10);
                auto s=d.local({i*22.,0});
                s.shape(0xb97338,{{-16,0},{-8,-peak*.60},{i*5.-7,-peak},{i*5.+6,-peak*.9},{14,0}},2);
                s.poly(0xffd344,{{-14,-1},{-7,-peak*.6},{i*5.-7,-peak+2},{-2,-peak*.64},{-2,-1}});
                s.poly(0x744025,{{0,-1},{6,-peak*.5},{13,-1}});
                auto rock=s.tilt({i*(t-15)*1.7,-10-peak-2*(t-15)},t*12+i*37);
                rock.shape(0xb47844,{{-5,-3},{2,-6},{6,1},{-1,5},{-6,1}});
            }
        }
    } else if (f.id==Blackfire && t) {
        auto orb=d.local({0,-79},{0,1},std::min(1.,t/6));
        for (int i=0;i<3;++i) {
            orb.taper(i==1?0xec8fff:0x6321b6,{-58.+i*6,(i-1)*15.},{0,(i-1)*9.},0.,7.);
        }
        orb.dot(0x3a1269,{0,0},17);
        orb.dot(0xe796ff,{0,0},14);
        orb.dot(0x28084a,{0,0},11);
        orb.dot(0x7727bc,{3,-2},6);
        orb.dot(0xfcd8ff,{6,-6},3);
        auto spark=orb.tilt({},t*29);
        for (int i:{-1,1}) spark.taper(ice,{i*24.,-3},{0,0},0,2);
    } else if (f.id==Slade) {
        auto a=pen.local({x,ground-64},{0,1},1,f.facing);
        for (int i=0;i<7;++i)
            a.taper(i==3?honey:0xff7e18,{-103.+(int(t+3*i)%5)*8.,(i-3)*13.},{-17.,(i-3)*16.},0,2.);
        a.stroke(0x3e1624,6,{{23,-62},{45,-43},{54,-6},{50,32},{29,56}});
        a.stroke(t<10?0xff9231:0xffdb80,3,{{23,-62},{45,-43},{54,-6},{50,32},{29,56}});
    } else if (f.id<=OriginalCount) {
        pen.oval(col,{x,ground},t*5.,2);
    }
    if (f.impact) {
        auto zap=d.local({0,f.id==Terra?-48.:-79.});
        for (int i=0;i<10;++i) {
            auto s=zap.tilt({},i*36+f.impact*4);
            s.taper(i%2?col:ice,{0,-8.},{0,-14.-f.impact*(i%2?6:3)},3.,0.);
        }
    }
}

void scoreboard(Sheet& s,const Room& room,bool mobile) {
    const auto& fight=*room.fight();
    const auto& state=fight.state();
    for (auto& f:state.side) effect(s.pen,fight.stage(),f);
    s.box(0,0,600,64,shadow);
    s.box(0,63,600,1,slate);
    for (int i=0;i<2;++i) {
        const auto& f=state.side[i];
        const auto& hero=roster[f.id];
        int x=i?516:6;
        Color col=sideColor[i];
        s.box(x-2,5,82,42,col);
        s.photo({x,7,78,38},f.id,i,i && state.side[0].id==f.id);
        s.center(x+39,50,seat(i,room.config().cpu)+(room.online() && room.seat()==i?" / YOU":""),col,1);
        if (i) s.right(507,5,hero.name,ice);
        else s.text(94,5,hero.name,ice);
        for (int w=0;w<2;++w)
            s.slash({i?334+13*w:253-13*w,6,12,11},f.wins>w?honey:slate,3);
        auto bar=[&](int y,int height,int full,int total,Color fill) {
            int n=std::clamp(full,0,total)*172/total;
            s.box(i?334:94,y,172,height,slate);
            s.box(i?506-n:94,y,n,height,fill);
            if (height>7) {
                s.box(i?506-n:94,y,n,2,solid(tint(fill,ice,100)));
                for (int b=1;b<10;++b) s.box((i?334:94)+b*172/10,y,1,height,navy);
            }
        };
        bar(23,13,f.hp,1000,f.hp>200?col:honey);
        int duration=std::max(1,f.duration);
        bar(39,4,duration-f.recharge,duration,f.recharge?grey:honey);
        std::string button=mobile?"POWER":!room.online() && i?"H":"C";
        const std::string cap=room.config().cpu && i?hero.technique:button+" / "+hero.technique;
        if (i) s.right(506,50,cap,f.recharge?grey:honey,1);
        else s.text(94,50,cap,f.recharge?grey:honey,1);
    }
    s.pen.poly(honey,{{268,0},{332,0},{332,48},{319,66},{281,66},{268,48}});
    s.pen.poly(navy,{{270,0},{330,0},{330,47},{318,64},{282,64},{270,47}});
    s.center(300,5,"RND "+to_string(std::max(1,state.round)),ice,1);
    s.center(300,18,two(state.seconds),honey,4);
    s.center(300,51,room.online()?to_string(room.ping())+" MS":mobile?"MENU":"P / ESC",grey,1);
    if (room.waiting()) {
        s.slash({181,76,238,23},shadow);
        s.center(300,84,"WAITING FOR PEER",honey,1);
    }
}
} // namespace

int Hub::hit(int x,int y) const {
    auto phase=room_.phase();
    if (confirm_ || phase==Phase::Result) {
        int count=confirm_?2:room_.peerLeft()?1:3;
        for (int i=0;i<count;++i) if (option(i,count).has(x,y)) return i;
        return -1;
    }
    if (playing()) return Rect{265,0,70,70}.has(x,y)?99:-1;
    if (backButton.has(x,y)) return 99;
    if (setup_) {
        for (int i=0;i<4;++i) if (enabled(i) && field(i).has(x,y))
            return i==3 && x>455?5:i;
        for (int i=0;i<40;++i) if (padKey(i).has(x,y)) return 10+i;
        if (go.has(x,y)) return 4;
    } else if (phase==Phase::Closed) {
        for (int i=0;i<6;++i) if (mode(i).has(x,y)) return i;
    } else if (phase==Phase::Select) {
        for (int i=0;i<2;++i) {
            if (banner(i).has(x,y)) return 30+i;
            if (lock(i).has(x,y)) return 40+i;
        }
        for (int i=0;i<FighterCount;++i) if (card(i).has(x,y)) return 1+i;
        for (int i=0;i<5;++i) if (arena(i).has(x,y)) return 20+i;
    } else if (go.has(x,y)) return 99;
    return -1;
}

const std::vector<Color>& Hub::pixels(int scale) {
    const auto phase=room_.phase();
    if (phase==Phase::Playing || phase==Phase::Result) {
        surface_=room_.fight()->stage().displayBuffer(scale>1);
        Sheet s(surface_,scale,game_);
        scoreboard(s,room_,mobile_);
        if (phase==Phase::Result || confirm_) s.prompt(room_,confirm_,choice_);
        return surface_;
    }
    surface_.resize(600*400*scale*scale);
    Sheet s(surface_,scale,game_);
    s.background();
    if (setup_) {
        s.header(menu_==2?"DIRECT HOST":menu_==3?"DIRECT JOIN":menu_==4?"RELAY HOST":"RELAY JOIN",
                 host()?"PLAYER 1":"PLAYER 2");
        constexpr const char* labels[]{"ADDRESS","ROOM CODE","TCP PORT","INPUT DELAY"};
        for (int i=0;i<4;++i) {
            auto r=field(i);
            bool on=i==field_;
            auto col=on?honey:enabled(i)?ice:grey;
            s.fill(r,on?slate:navy);
            s.box(r.x,r.y,4,r.h,on?honey:steel);
            s.text(50,r.y+9,labels[i],col);
            std::string txt=i==3?"<   "+to_string(delay_)+" TICKS   >":fields_[i];
            if (!enabled(i)) txt=i?"SET BY HOST":"LISTEN / ALL IPV4";
            else if (txt.empty()) txt=i?"SIX DIGITS":menu_>3?"RELAY IP OR NAME":"HOST IP OR NAME";
            else if (txt.size()>28) txt="..."+txt.substr(txt.size()-25);
            s.right(548,r.y+9,txt,col);
        }
        for (int i=0;i<40;++i) {
            auto r=padKey(i);
            bool on=edit_ && cursor_==i;
            const auto color=i<38?ice:mint;
            s.fill(r,on?honey:blue);
            s.box(r.x,r.y+r.h-2,r.w,2,on?shadow:slate);
            s.center(r.cx(),r.cy()-(i<38?7:3),
                     i==38?"DELETE":i==39?"NEXT":std::string(1,characters[i]),on?navy:color,i<38?2:1);
        }
        s.center(300,333,!note_.empty()?note_:mobile_?"TAP A FIELD THEN USE THE KEYPAD":
                 "TYPE OR USE PAD A AND B   /   TAB NEXT   /   ENTER TO CONFIRM",note_.empty()?grey:honey,1);
        s.button(go,host()?"OPEN ROOM":"CONNECT",field_==4);
        s.center(300,388,"TRUSTED NETWORKS ONLY   /   UNENCRYPTED   /   CODE IS FOR PAIRING",grey,1);
    } else if (phase==Phase::Closed) {
        s.modes(menu_,mobile_);
    } else if (phase==Phase::Select) {
        s.select(room_,pickSide(),mobile_);
    } else {
        s.header(phase==Phase::Error?"CONNECTION ENDED":phase==Phase::Loading?"GET READY":"ROOM LOBBY",
                 menu_>3?"RELAY":"DIRECT");
        s.photo({154,67,143,75},RedX);
        s.photo({303,67,143,75},Slade,true);
        s.center(300,169,phase==Phase::Loading?"LOADING MATCH":room_.status(),ice,room_.status().size()>44?1:2);
        if (phase!=Phase::Error) {
            s.center(300,212,"ROOM   "+fields_[1],honey,3);
            s.center(300,255,"TCP "+fields_[2]+"  /  "+to_string(room_.delay())+" TICKS",mint);
            for (int i=0;i<5;++i) s.slash({264+16*i,302,12,13},(pulse_/6)%5==unsigned(i)?honey:slate,4);
            s.center(300,283,host()?(menu_==2?"SHARE YOUR REACHABLE IPV4 ADDRESS AND ROOM CODE WITH P2":
                                      "SHARE YOUR RELAY ADDRESS AND ROOM CODE WITH P2"):"BOTH PEERS MUST HAVE THE SAME GAME AND RULES",grey,1);
        } else {
            s.center(300,226,"CHECK THE ADDRESS / PORT / ROOM CODE AND GAME VERSION",grey,1);
        }
        s.button(go,phase==Phase::Error?"GO BACK":"CANCEL",true);
    }
    return surface_;
}

} // namespace bb::versus
