#include "versus_hub.hpp"
#include "pixel_font.hpp"
#include "versus_lettering.hpp"
#include <string_view>

namespace bb::versus {
namespace {
using namespace bb::ui;
using std::string_view;
using std::to_string;
constexpr Color rose=0xffed3048,shadow=0xff000000,olive=0xff171c09,slate=0xff444f11,grey=0xffc2c898;
constexpr Color rim=0xff334a03,grass=0xff858e01,white=0xfffdfdfc;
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
constexpr Rect backButton{12,9,80,29}, pickBack{130,65,86,27};
constexpr Rect go{150,347,300,36};
Rect mode(int i) { return {23+(i%2)*280,105+(i/2)*65,272,56}; }
Rect banner(int i) { return {i*330,2,270,60}; }
Rect model(int i) { return {i?475:3,65,122,185}; }
Rect card(int i) { return {13+(i%7)*82,260+(i/7)*59,81,57}; }
Rect arena(int i) { return {128+i*69,133,68,48}; }
Rect lock(int i) { return {134+i*170,198,162,41}; }
Rect option(int i,int n) { return {146,191+(3-n)*14+i*43,308,36}; }
Rect field(int i) { return {36,50+i*36,528,31}; }
Rect padKey(int i) { return {36+i%10*53,199+i/10*33,50,29}; }
std::string who(const Room& r) {
    return r.online()?"ONLINE / YOU ARE "+seat(r.seat(),false):r.config().cpu?"CPU DUEL":"LOCAL / 2 PLAYERS";
}

// The picker and HUD use the same assets the player installed. All menus
// and pointer rectangles stay in the movie's 600 by 400 coordinate space.
struct Sheet:Canvas {
    Ink pen;
    const GameData& game;
    Wardrobe& picker;
    std::array<std::vector<Color>,FighterCount+1>& names;
    Sheet(std::vector<Color>& data,int n,const GameData& g,Wardrobe& collection,
          std::array<std::vector<Color>,FighterCount+1>& plates,const narrow::Book* type):
        Canvas{data,600,400,n,type},pen(data.data(),600*n,400*n,n),game(g),
        picker(collection),names(plates) {}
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
        auto plate=[&](Rect q,Color col) {
            double x=q.x,y=q.y,w=q.w,h=q.h,k=std::min(13.,.37*h);
            pen.poly(col,{{x,y},{x+w,y},{x+w-k,y+h},{x+k,y+h}});
        };
        plate({r.x+1,r.y+2,r.w,r.h},shadow);
        plate(r,focus?c:rim);
        plate({r.x+3,r.y+2,r.w-6,r.h-4},focus?solid(tint(c,shadow,206)):shadow);
        center(r.cx(),r.cy()-7*z/2,label,focus?(c==0xffce001e?0xffff4753:honey):mint,z);
    }
    void background() {
        fill({0,0,600,400},shadow);
        // Flat ink with an uneven edge like the selection strip in the movie.
        for (int x=0;x<600;++x) {
            int y=91+((x/7*37)%5)+(x*17%4);
            box(x,y,1,210-(x/13)%6,0xff20201e);
        }
        for(int i=0;i<2;++i) {
            auto face=picker.closeup(i?Slade:RedX,false);
            sample(face,{i?238:-83,83,445,226},i,[&](int,int,Color c,Color& dst) {
                if(dst!=shadow) {
                    int level=29+int((c>>8)&255)/9;
                    dst=solid(level*0x010101);
                }
            });
        }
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
    // The movie uses matte ink: white inside a mask or an eye is
    // opaque. Only the connected exterior of a native bitmap drops out.
    template<class Paint>
    void sample(const std::shared_ptr<MemberData>& data,Rect r,bool reverse,Paint paint) {
        if (!data || !data->bitmap || r.w<=0 || r.h<=0) return;
        const auto& b=*data->bitmap;
        int w=r.w*scale,h=r.h*scale;
        if (b.width<=0||b.height<=0||b.pixels.size()<size_t(b.width)*b.height) return;
        const bool custom=data->castLib<0;
        const auto* matte=custom?nullptr:&b.getMatteMask();
        const auto* hd=scale>1&&b.texture?b.texture.get():nullptr;
        const auto& src=hd?hd->pixels:b.pixels;
        int sw=hd?hd->width:b.width,sh=hd?hd->height:b.height;
        if (sw<=0 || sh<=0 || src.size()<size_t(sw)*sh) return;
        for (int y=0;y<h;++y) {
            int dy=r.y*scale+y;
            if (dy<0||dy>=height*scale) continue;
            int sy=(y*sh+sh/2)/h;
            for(int x=0;x<w;++x) {
                int dx=r.x*scale+x;
                if (dx<0||dx>=width*scale) continue;
                int sx=((reverse?w-x-1:x)*sw+sw/2)/w;
                if (matte && !(*matte)[size_t(sy*b.height/sh)*b.width+sx*b.width/sw]) continue;
                Color c=src[sy*sw+sx];
                if (custom && !hd && (c&0xffffff)==b.keyColorRGB) continue;
                if (!(c>>24)) continue;
                auto& dst=image[dy*width*scale+dx];
                paint(x,y,c,dst);
            }
        }
    }
    static void blendPixel(Color& dst,Color c) {
        int a=c>>24;
        dst=a==255?c:solid(tint(dst,c,a));
    }
    void member(Rect r,const std::shared_ptr<MemberData>& data,bool reverse=false) {
        sample(data,r,reverse,[](int,int,Color c,Color& dst){ blendPixel(dst,c); });
    }
    void titleName(int id,int anchor,int y,bool reverse,bool hud) {
        if (hud && id<=OriginalCount) {
            auto m=game.findMemberByName(std::string("hud_name_")+roster[id].script,3);
            if (m && m->bitmap) {
                member({anchor-(reverse?m->width:0),y,m->width,m->height},m);
                return;
            }
        }
        auto& title=names[id];
        if (title.empty()) lettering::paint(title,game,id);
        int sw=int(title.size())/lettering::height;
        int w=hud?int(sw*.60+.5):sw,h=hud?11:lettering::height;
        if (!w) {
            if (reverse) right(anchor,y,roster[id].name,ice,hud?1:2);
            else text(anchor,y,roster[id].name,ice,hud?1:2);
            return;
        }
        int x0=anchor-(reverse?w:0);
        for(int row=0;row<h*scale;++row) for(int x=0;x<w*scale;++x) {
            auto c=title[((2*row+1)*lettering::height/(2*h*scale))*sw+(2*x+1)*sw/(2*w*scale)];
            if(!c)continue;
            int dx=x0*scale+x,dy=y*scale+row;
            if(dx<0||dy<0||dx>=width*scale||dy>=height*scale)continue;
            auto rgb=tint(hud?shadow:rim,hud?white:honey,c&255);
            blendPixel(image[dy*width*scale+dx],(c&0xff000000u)|rgb);
        }
    }
    void photo(Rect r,int id,bool reverse=false,bool alt=false,bool hud=false) {
        const bool guest=id>OriginalCount;
        if(!guest) {
            std::string label=hud?std::string("hud_portrait_")+roster[id].script:
                   std::string("selection_")+lettering::shortName(id)+".active";
            auto m=game.findMemberByName(label,hud?3:4);
            member(r,m,reverse);
            return;
        }
        Color accent=id==Blackfire?0x74166b:id==Slade?0xc75900:id==RedX?0x960212:0xe99e13;
        bool foe=id==Slade||id==Blackfire;
        int w=r.w*scale,h=r.h*scale;
        auto border=[&](int x,int y) {
            if(hud) return x<w-y?1:0;
            int left=(foe?y:h-y)/6;
            int right=w-(foe?h-y:y)/14;
            if (x<left||x>=right) return 0;
            return (x<left+2*scale||x>=right-2*scale||y<2*scale||y>=h-2*scale)?2:1;
        };
        // Use the same four-sided framing as the original roster cards.
        for (int y=0;y<h;++y) for(int x=0;x<w;++x) {
            int edge=border(x,y);
            if(!edge)continue;
            image[(r.y*scale+y)*width*scale+r.x*scale+(reverse?w-x-1:x)]=solid(
                hud?accent:edge==2?(foe?0x471506:rim):grass);
        }
        Rect crop=hud?Rect{r.x-(reverse?3:13),r.y-6,r.w+16,r.h+11}:r;
        sample(picker.closeup(id,alt),crop,reverse!=(!hud && foe),[&](int x,int y,Color c,Color& dst){
            x+=(crop.x-r.x)*scale; y+=(crop.y-r.y)*scale;
            if(x>=0&&x<w&&y>=0&&y<h && border(reverse?w-x-1:x,y)==1) blendPixel(dst,c);
        });
    }
    void figure(int id,int i,bool alt) {
        Rect r=model(i);
        std::shared_ptr<MemberData> m;
        int h=0;
        if (id<=OriginalCount) {
            const char* label=id==5?"beast":roster[id].script;
            m=game.findMemberByName(std::string("figure_still_")+label,4);
            if(m&&alt) {
                SpriteChannel ch; ch.member=m;
                m=picker.costume(ch,id,true);
            }
            if(m) h=m->height*59/100;
        } else {
            SpriteChannel ch;
            ch.member=game.findMemberByName(std::string("figure_still_")+roster[id].script,4);
            m=picker.costume(ch,id,alt);
            if(m) h=id==Slade?182:id==Blackfire?152:id==RedX?145:140;
        }
        if(!m || !m->bitmap || m->height<1 || m->width<1 || h<=0) return;
        h=std::min({h,r.h,r.w*m->height/m->width});
        int w=m->width*h/m->height;
        Rect body{r.cx()-w/2,r.y+r.h-h-1,w,h};
        for(int n:{-1,1}) {
            auto silhouette=[&](int,int,Color c,Color& dst) {
                if ((c>>24)>135) dst=i?0xff5f090d:0xff788300;
            };
            sample(m,{body.x+n,body.y,w,h},i,silhouette);
            sample(m,{body.x,body.y+n,w,h},i,silhouette);
        }
        member(body,m,i);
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
        const auto& cfg=room.config();
        int ids[]{cfg.p1,cfg.p2};
        // The stock picker has a torn horizontal strip with the two
        // selected characters repeated in grey behind the standing figures.
        fill({0,0,600,400},shadow);
        for (int i=0;i<2;++i) {
            int id=ids[i];
            bool guest=id>OriginalCount;
            auto face=guest?picker.closeup(id,false):
                game.findMemberByName(std::string("bg_head_")+lettering::shortName(id),4);
            const int origin=300*i;
            auto inside=[&](int x,int y) {
                int a=x+origin;
                return y>=101+(a*37%19)/6+(a/11%4) && y<243-(a*27%11)/4-(a/7%3);
            };
            for(int x=0;x<300;++x) for(int y=100;y<244;++y)
                if (inside(x,y)) box(origin+x,y,1,1,0xff454545);
            Rect frame{origin,guest?87:6,300,guest?174:340};
            sample(face,frame,i,[&](int x,int y,Color c,Color& dst) {
                if (!inside(x/scale,y/scale+frame.y)) return;
                int luma=((c>>16)&255)+2*((c>>8)&255)+(c&255);
                int value=42+luma/27;
                dst=solid(value*0x010101u);
            });
            auto cap=banner(i);
            Color stroke=i==focus?rim:0xff334600;
            auto slab=[&](Rect r,Color color) {
                auto p=pen.local({i?double(r.x+r.w):double(r.x),double(r.y)},{0,1},1,i?-1:1);
                p.poly(color,{{0,0},{r.w-23.,0},{double(r.w),double(r.h)},{0,double(r.h)}});
            };
            slab(cap,stroke);
            slab({cap.x+2*i,cap.y+2,cap.w-2,cap.h-4},i==focus?0xff2f3314:shadow);
            titleName(id,i?593:7,8,i,false);
            auto tag=seat(i,cfg.cpu)+(room.locked(i)?" READY":id>OriginalCount?" GUEST":"");
            auto special=std::string("- ")+roster[id].technique;
            if(i) {
                right(591,32,tag,room.locked(i)?honey:mint,1);
                right(591,46,special,grey,1);
            } else {
                text(9,32,tag,room.locked(i)?honey:mint,1);
                text(9,46,special,grey,1);
            }
            figure(id,i,i && ids[0]==ids[1]);
        }
        member({283,20,34,38},game.findMemberByName("static_versus",4));
        button(pickBack,"< BACK",false,honey,1);
        right(468,75,who(room),grey,1);
        button({184,98,232,31},scenes[cfg.arena-6],false,honey,2);
        for (int i=0;i<5;++i) {
            auto r=arena(i);
            bool on=cfg.arena==i+6;
            fill({r.x+2,r.y+2,r.w,r.h},shadow);
            fill(r,on?honey:shadow);
            landscape({r.x+2,r.y+2,r.w-4,r.h-4},i);
            if (!on) {
                for(int y=r.y*scale+2;y<(r.y+r.h)*scale-2;++y)
                    for(int x=r.x*scale+2;x<(r.x+r.w)*scale-2;++x) {
                        auto& dst=image[y*width*scale+x];
                        dst=solid(tint(dst,shadow,85));
                    }
            }
        }
        for (int i=0;i<2;++i) {
            bool owned=room.online()?room.seat()==i:cfg.cpu?focus==i:true;
            auto label=seat(i,cfg.cpu);
            if (room.locked(i)) label+=" READY";
            else if (!owned) label+=" PICK";
            else label="LOCK "+label+(mobile?"":room.online() || cfg.cpu || !i?" / Z":" / F");
            button(lock(i),label,owned && !room.locked(i),i?0xffce001e:mint);
        }
        for (int id=1;id<=FighterCount;++id) {
            auto r=card(id-1);
            bool a=id==ids[0],b=id==ids[1];
            Rect crop{r.x,r.y+1,r.w,42};
            photo(crop,id);
            if (a||b) {
                for(int y=0;y<crop.h*scale;++y) for(int x=0;x<crop.w*scale;++x) {
                    auto& px=image[(crop.y*scale+y)*width*scale+crop.x*scale+x];
                    Color col=b&&(!a||x>=crop.w*scale/2)?0xffdc0527:0xffd9da00;
                    if (px!=shadow) px=solid(tint(px,col,103));
                }
                for(int i=0;i<2;++i) {
                    if (ids[i]!=id) continue;
                    int x=r.x+(i?53:3);
                    slash({x-1,crop.y-4,27,15},shadow,4);
                    center(x+12,crop.y,seat(i,cfg.cpu),i?0xffff4856:honey,1);
                }
            }
            center(r.cx(),r.y+46,roster[id].name,a||b?ice:id>10?honey:grey,1);
        }
        center(300,385,mobile?"TAP A FIGHTER AND ARENA THEN LOCK   /   YELLOW NAMES ARE GUESTS":
               room.online()?"ARROWS TO PICK   /   Z TO LOCK   /   HOST CHOOSES ARENA WITH X   /   ESC LEAVES":
               cfg.cpu?"ARROWS TO PICK   /   Z TO LOCK   /   X FOR ARENA   /   ESC BACK":
               "P1 ARROWS / Z    P2 WASD / F    ARENA X    PAD A TO LOCK    ESC BACK",grey,1);
    }
    void overlay() {
        for (auto& px:image) px=0xff060801+((px&0xfcfcfc)>>2);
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
    // Reuse the installed life gauges, clock and round markers. The round
    // script updates these on the same tick it samples health and time.
    s.pen.poly(shadow,{{0,0},{600,0},{600,3},{520,3},{502,20},{98,20},{80,3},{0,3}});
    for(int i=0;i<2;++i) {
        const auto& f=state.side[i];
        const auto& hero=roster[f.id];
        const bool local=!room.online() || room.seat()==i;
        const Color col=sideColor[i];
        s.photo({i?522:0,3,78,38},f.id,i,i && state.side[0].id==f.id,true);
        s.titleName(f.id,i?591:9,50,i,true);
        // Both halves of the touch overlay actually say C. Leave enough
        // room for "P2 YOU" and the full name even in the online layout.
        std::string button=!mobile && !room.online() && i?"H":"C";
        auto label=seat(i,room.config().cpu);
        if(room.online() && local) label+=" YOU";
        std::string hint=((room.config().cpu&&i)||!local?"":button+" / ")+hero.technique;
        int x=i?355:76;
        s.box(x,0,169,19,shadow);
        int tagWidth=6*int(label.size());
        if(i) {
            s.right(519,4,label,col,1);
            s.right(519-tagWidth-10,4,hint,f.recharge?grey:ice,1);
        } else {
            s.text(82,4,label,col,1);
            s.text(92+tagWidth,4,hint,f.recharge?grey:ice,1);
        }
        int duration=std::max(1,f.duration);
        int fill=std::clamp(duration-f.recharge,0,duration)*160/duration;
        s.box(i?359:81,15,160,3,slate);
        s.box(i?519-fill:81,15,fill,3,f.recharge?col:honey);
    }
    s.slash({243,0,114,19},shadow,6);
    s.center(300,5,room.online()?to_string(room.ping())+" MS":mobile?"MENU":"ROUND "+to_string(std::max(1,state.round)),honey,1);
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
    if ((phase==Phase::Select?pickBack:backButton).has(x,y)) return 99;
    if (setup_) {
        for (int i=0;i<4;++i) if (enabled(i) && field(i).has(x,y))
            return i==3 && x>455?5:i;
        for (int i=0;i<40;++i) if (padKey(i).has(x,y)) return 10+i;
        if (go.has(x,y)) return 4;
    } else if (phase==Phase::Closed) {
        for (int i=0;i<6;++i) if (mode(i).has(x,y)) return i;
    } else if (phase==Phase::Select) {
        for (int i=0;i<2;++i) {
            if (banner(i).has(x,y) || model(i).has(x,y)) return 30+i;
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
        Sheet s(surface_,scale,game_,picker_,nameplates_,type_.get());
        scoreboard(s,room_,mobile_);
        if (phase==Phase::Result || confirm_) s.prompt(room_,confirm_,choice_);
        return surface_;
    }
    surface_.resize(600*400*scale*scale);
    Sheet s(surface_,scale,game_,picker_,nameplates_,type_.get());
    if(phase!=Phase::Select) s.background();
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
            s.fill(r,on?honey:olive);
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
