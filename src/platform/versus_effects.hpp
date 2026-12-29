#pragma once
#include "versus_fight.hpp"
#include "versus_ink.hpp"

// Power effects for Versus, drawn over a finished frame. Nothing here reaches
// the simulation. behind() holds everything that belongs under the fighters.
// front() is limited to projectiles, loose rock and the moment of contact.
namespace bb::versus::effects {

constexpr double Turn=6.283185307179586;

// A slim blade, pointed at both ends and fullest near the leading tip.
inline void streak(Ink d,Color col,Point tail,Point head,double width) {
    if (width<=.05 || (head-tail).length()<1) return;
    const Point n=(head-tail).unit().side()*(width*.5);
    constexpr double at[]{.38,.74,.93}, full[]{.6,1,.55};
    Point p[8];
    p[0]=tail;
    p[4]=head;
    for (int i=0;i<3;++i) {
        const Point c=mix(tail,head,at[i]);
        p[1+i]=c+n*full[i];
        p[7-i]=c-n*full[i];
    }
    d.path(col,p,8);
}
// The same idea with its weight in the middle.
inline void slash(Ink d,Color col,Point a,Point b,double width) {
    if (width<=.05) return;
    const Point n=(b-a).unit().side()*(width*.5);
    constexpr double at[]{.2,.5,.8}, full[]{.6,1,.6};
    Point p[8];
    p[0]=a;
    p[4]=b;
    for (int i=0;i<3;++i) {
        const Point c=mix(a,b,at[i]);
        p[1+i]=c+n*full[i];
        p[7-i]=c-n*full[i];
    }
    d.path(col,p,8);
}
// Part of a circle that swells from nothing to its full weight and back.
inline void crescent(Ink d,Color col,double radius,double weight,double start,double sweep) {
    constexpr int n=18;
    Point p[2*n+2];
    for (int i=0;i<=n;++i) {
        const double u=double(i)/n, a=(start+sweep*u)*Turn/360, r=radius-weight*std::sin(u*Turn/2);
        const Point way{std::cos(a),std::sin(a)};
        p[i]=way*radius;
        p[2*n+1-i]=way*r;
    }
    d.path(col,p,2*n+2);
}
// A flat hoop lying on the floor.
inline void hoop(Ink d,Color col,Point at,double rx,double ry,double weight) {
    if (rx<=weight || ry<=0) return;
    constexpr int n=40;
    Point p[2*n+2];
    const double inner=std::max(0.,ry-weight*.45);
    for (int i=0;i<=n;++i) {
        const double a=i*Turn/n;
        p[i]={at.x+std::cos(a)*rx,at.y+std::sin(a)*ry};
        p[2*n+1-i]={at.x+std::cos(a)*(rx-weight),at.y+std::sin(a)*inner};
    }
    d.path(col,p,2*n+2);
}

inline void rock(Ink d,Point at,double angle,double size) {
    auto r=d.tilt(at,angle,size/6);
    r.poly(0x1d1210,{{-6.4,-3.4},{2.2,-7},{7.2,1.1},{-.8,6.2},{-7,1.6}});
    r.poly(0xa8743a,{{-5,-2.6},{2,-5.6},{5.8,1},{-.8,4.8},{-5.6,1.2}});
    r.poly(0xdfb06a,{{-5,-2.6},{2,-5.6},{1.2,-1},{-3.2,.6}});
}
// Flat two-tone dust, lumpy on top and level with the floor.
inline void puff(Ink d,Point at,double r) {
    if (r<=.8) return;
    constexpr Point lobe[]{{-1.05,.2},{-.3,-.34},{.52,-.1},{1.18,.3}};
    constexpr double size[]{.58,.86,.72,.46};
    for (int layer=0;layer<2;++layer) for (int i=0;i<4;++i)
        d.oval(layer?0xd9d0b6:0x94866b,at+lobe[i]*r+Point{0,layer?-.2*r:0},size[i]*r,size[i]*r*.78);
}
// One shard of broken floor with a lit side, a shaded side and a dark rim.
inline void shard(Ink d,double x,double height,double half,double lean) {
    if (height<3) return;
    auto s=d.local({x,0});
    const double h=height;
    s.shape(0xa8743a,{{-half,3},{-half*.62+lean*.45,-h*.52},{lean-half*.16,-h},{lean+half*.2,-h*.95},
                      {half*.66+lean*.4,-h*.46},{half,3}},1.7,0x1d1210);
    s.poly(0xdfb06a,{{-half+1,2.4},{-half*.56+lean*.45,-h*.52},{lean-half*.12,-h+1.5},
                     {lean*.55-half*.05,-h*.42},{-half*.18,2.4}});
    s.poly(0x67421f,{{half*.24,2.4},{lean*.55+half*.12,-h*.4},{lean+half*.14,-h*.9},
                     {half*.58+lean*.4,-h*.45},{half-1,2.4}});
}

struct Frame {
    double offset, ground, x;   // world to screen, floor line, the fighter's own anchor
};

inline void crossStep(Ink pen,const Frame& at,const Combatant& f) {
    const double t=f.fx;
    auto mark=[&](double x,double reach,double weight) {
        const Point c{x,at.ground-80};
        for (int i:{-1,1}) {
            const Point arm{reach*.8*i,reach};
            slash(pen,0x35040f,c-arm,c+arm,weight+3);
        }
        for (int i:{-1,1}) {
            const Point arm{reach*.76*i,reach*.95};
            slash(pen,i<0?0xd80f33:0xff2f4a,c-arm,c+arm,weight);
        }
    };
    if (t<6) {
        // The tell. He gathers behind the mark while a hoop closes on his target.
        hoop(pen,0x6e0c20,{at.offset+f.target,at.ground+1},58-t*4,8.5-t*.5,3.4);
        hoop(pen,0xff2f4a,{at.offset+f.target,at.ground+1},56-t*4,7.6-t*.5,1.8);
        mark(at.offset+f.origin,44+t*7,2+t*1.5);
        return;
    }
    const double left=(17-t)/11, way=(t-6)/7;
    if (way<1) {
        constexpr double height[]{137,116,94,71,47,24}, lag[]{.16,0,.24,.07,.2,.03};
        for (int i=0;i<6;++i) {
            const double begun=std::clamp(way*1.25-lag[i],0.,1.);
            streak(pen,i%2?0x9d1130:0xff2f4a,
                {at.offset+f.origin+(f.target-f.origin)*begun,at.ground-height[i]+7},
                {at.offset+f.target,at.ground-height[i]},(i%2?6.5:4.8)*(1-way*.6));
        }
    }
    mark(at.offset+f.origin,72,8.5*left);
    mark(at.offset+f.target,88+(t-6)*1.5,9.5*left);
}

inline void ironRush(Ink pen,const Frame& at,const Combatant& f) {
    const int t=f.fx;
    const double hold=t<=12?1.:std::max(0.,(17-t)/5.);
    auto d=pen.local({at.x,at.ground},{0,1},1,f.facing);
    constexpr Color tone[]{0xd9530f,0xff8a22,0xffd766,0xff8a22,0xd9530f,0xff8a22};
    for (int i=0;i<6;++i) {
        const double y=-158+i*29, length=78+((2*t+3*i)%5)*15;
        streak(d,tone[i],{-28-length,y-2},{-6,y},(i==2?5.2:6.4)*hold);
    }
    // Air piling up ahead of him. An ellipse, so it hugs a tall fighter.
    const double push=(t%2?2.:0.)+std::min(t,6);
    auto bow=d.stretch({20+push,-84},.62,1);
    crescent(bow,0xd9530f,98,25*hold,-66,132);
    crescent(bow,0xff9a2e,95,17*hold,-58,116);
    crescent(bow,0xffe39a,92,8*hold,-46,92);
}

// The floor gives its warning for fifteen ticks and breaks on the sixteenth.
inline void faultGround(Ink d,int t) {
    // The hoop spans the same sixty pixels either way as the hit itself.
    const double grow=std::min(1.,.45+t*.07);
    d.oval(0x1c1418,{0,1.5},68,7.6);
    hoop(d,t<16 && t%4>1?0xfff3b0:0xffae24,{0,1.5},65,6.8,4);
    constexpr double xs[]{-61,-45,-34,-19,-8,7,18,32,45,61}, ys[]{0,-2.5,1.9,-2.8,2.3,-2.1,2.8,-2.4,1.7,0};
    for (int layer=0;layer<2;++layer) {
        const double weight=(2.2+std::min(t,16)*.16)*(layer?.45:1);
        Point p[20];
        for (int i=0;i<10;++i) {
            const double body=weight*std::sin((i+.35)/9.7*Turn/2);
            p[i]={xs[i]*grow,ys[i]-body};
            p[19-i]={xs[i]*grow,ys[i]+body};
        }
        d.path(layer?0xfff3b0:0xffae24,p,20);
    }
}
inline double faultRise(int t) { return t<19?(t-15)/3.:std::max(0.,(29-t)/10.); }
inline void faultRocks(Ink d,int t,int first) {
    for (int i=first;i<8;i+=2) {
        const double side=(i-3.5)/3.5;
        if (t<16) {
            const double hop=std::abs(std::sin(t*.95+i*1.9))*(1.5+t*.75);
            rock(d,{side*54,-2-hop},i*47+t*9,2.6+(i*5%4)*.55);
        } else {
            const double age=t-15, up=(9.5+(i*7%5)*1.5)*age-.62*age*age;
            if (up>-4) rock(d,{side*(30+age*4.6),-6-up},i*47+t*(side<0?-17:17),3.4+(i*5%4)*1.05);
        }
    }
}
inline void faultLineBehind(Ink pen,const Frame& at,const Combatant& f) {
    auto d=pen.local({at.offset+f.target,at.ground});
    const int t=f.fx;
    faultGround(d,t);
    if (t>=16) {
        const double rise=faultRise(t);
        shard(d,-42,78*rise,13,-15);
        shard(d,40,92*rise,14,16);
        shard(d,-15,126*rise,16,-7);
        shard(d,14,142*rise,17,6);
    }
    faultRocks(d,t,0);
}
inline void faultLineFront(Ink pen,const Frame& at,const Combatant& f) {
    auto d=pen.local({at.offset+f.target,at.ground});
    const int t=f.fx;
    if (t>=16) {
        const double rise=faultRise(t), age=t-15;
        shard(d,-54,36*rise,11,-10);
        shard(d,55,31*rise,10,10);
        shard(d,27,20*rise,9,3);
        shard(d,-25,17*rise,9,-3);
        for (int i:{-1,1})
            puff(d.local({i*(60+age*3.6),-3-age*.5},{0,1},1,i),{},age<5?4+age*1.5:11.5-(age-5)*1.25);
    }
    faultRocks(d,t,1);
}

// Gathers in the outstretched hand, then settles at the height where it can land.
inline Point novaAt(const Frame& at,const Combatant& f,double t) {
    const double flown=std::max(0.,f.fx-std::max(t,5.)), fall=std::clamp((t-5)/7,0.,1.);
    const double hand=(1-fall)*(1-fall);
    return {at.offset+f.target+f.facing*(26*hand-16*flown),at.ground-79-64*hand};
}
inline void darkNova(Ink pen,const Frame& at,const Combatant& f) {
    const double t=f.fx;
    const Point now=novaAt(at,f,t);
    if (t>5) {
        const Point was=novaAt(at,f,std::max(5.,t-4.6)), half=novaAt(at,f,std::max(5.,t-2.8));
        streak(pen,0x4a16a0,was+Point{0,-9},now+Point{0,-7},13);
        streak(pen,0x4a16a0,was+Point{0,9},now+Point{0,7},13);
        streak(pen,0x9a45f5,was,now,15);
        streak(pen,0xf0b4ff,half,now,7);
    }
    // A black disc inside a ragged corona.
    auto star=pen.tilt(now,t*23*f.facing,std::min(1.,.25+t*.15));
    auto corona=[&](Color col,double tip,double base) {
        Point p[20];
        for (int i=0;i<20;++i) {
            const double a=i*Turn/20, r=i%2?base:i%4?tip*.84:tip;
            p[i]={std::cos(a)*r,std::sin(a)*r};
        }
        star.path(col,p,20);
    };
    corona(0x4a16a0,26,16.5);
    corona(0xa04cf8,22,14.6);
    corona(0xf5c4ff,17.8,13.2);
    star.dot(0x0c0416,{0,0},12.2);
    crescent(star,0x7c2be0,12.2,4,20,150);
    crescent(star,0x4a16a0,12.2,2.8,205,110);
}

inline void contact(Ink pen,const Frame& at,const Combatant& f) {
    const int age=7-f.impact;
    auto d=pen.local({at.offset+f.target,at.ground-(f.id==Terra?48:79)});
    const Color accent=roster[f.id].accent&0xffffffu;
    constexpr double reach[]{1.12,.8,1,.72,1.2,.84,.95,.76,1.06};
    if (age<3) for (int layer=0;layer<2;++layer) {
        const double size=(34-age*5)*(layer?.56:1);
        Point p[18];
        for (int i=0;i<18;++i) {
            const double a=(i*20-90+age*7)*Turn/360, r=i%2?size*.42:size*reach[i/2];
            p[i]={std::cos(a)*r,std::sin(a)*r};
        }
        d.path(layer?0xfffbe9:accent,p,18);
    }
    if (age>0) for (int i=0;i<9;++i) {
        const double a=(i*40-74)*Turn/360, from=13+age*6.5, length=(20-age*1.6)*reach[i];
        const Point way{std::cos(a),std::sin(a)};
        streak(d,i%3?accent:0xfffbe9,way*from,way*(from+length),5.2*(1-age/7.5));
    }
}

inline bool frame(const Stage& stage,const Combatant& f,Frame& at) {
    if ((!f.fx && !f.impact) || f.channel<1 || f.channel>kChannelCount) return false;
    const auto& ch=stage.sprite(f.channel);
    at={ch.locH-f.x,ch.locV-f.y,double(ch.locH)};
    return true;
}
inline void behind(Ink pen,const Stage& stage,const Combatant& f) {
    Frame at;
    if (!frame(stage,f,at) || !f.fx) return;
    if (f.id==RedX) crossStep(pen,at,f);
    else if (f.id==Terra) faultLineBehind(pen,at,f);
    else if (f.id==Slade) ironRush(pen,at,f);
    else if (f.id<=OriginalCount) {
        const Color accent=roster[f.id].accent&0xffffffu;
        hoop(pen,accent,{at.x,at.ground+1},22+f.fx*5.5,3+f.fx*.75,4.6-f.fx*.35);
    }
}
inline void front(Ink pen,const Stage& stage,const Combatant& f) {
    Frame at;
    if (!frame(stage,f,at)) return;
    if (f.id==Terra && f.fx) faultLineFront(pen,at,f);
    if (f.id==Blackfire && f.fx) darkNova(pen,at,f);
    if (f.impact) contact(pen,at,f);
}

} // namespace bb::versus::effects
