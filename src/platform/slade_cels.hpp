#pragma once
#include "guest_cels.hpp"

namespace bb::versus::cels {

// Slade wears the same mask on both sides. The far eye is deliberately
// absent. The segmented visor turns with his head, independently of his torso.
inline void helmet(Ink d,bool alt,double yaw=1) {
    Color amber=alt?0xf7d43e:0xe77517, shine=alt?0xfff5a1:0xffb16c;
    Color rim=alt?0x945018:0x923610;
    d.cel(0x050508,{{-12,-2},{-12,-14,-3,-15},{8,-17,12,-7},{15,-2,11,6},
        {9,12,5,15},{0,16,-6,13},{-11,9,-12,-2}},1.15);
    d.cel(0x262b2e,{{-11,1},{-12,-13,-2,-14},{-10,-10,-9,1},{-7,11},{-9,9}});
    d.cel(0x343939,{{-12,0},{-15,1,-11,6},{-10,6},{-11,0}},.85);
    auto p=d.stretch({(1-yaw)*12,0},yaw,1);
    p.cel(amber,{{-.5,-14.6},{10,-15,12.5,-5.5},{14,3,10,9},{7,14.5,4,14.5},
        {1.5,14},{1,4},{0,-4},{-1,-11,-.5,-14.6}});
    p.cel(rim,{{12,-5},{14,2,10,9},{7,14,4,14},{5,10},{9,5,12,-5}});
    p.cel(shine,{{0,-11},{5,-10,9,-11},{11,-9,11,-7},{7,-6,7,1},{8,10},
        {6.5,12},{5,-6,0,-9}});
    p.cel(0x050508,{{2,1},{6,-1,10,-5},{10,-8},{12,-6},{11,4,4,2.7}});
    p.cel(0xfffcef,{{3.2,.9},{9.7,-3},{9,3.5,3.2,.9}});
    p.dot(0x070709,{8,-.7},1.35);
    for (int n:{0,2}) p.taper(0x170b07,{2.4+n,6.5},{3.3+n,12},.77,.6);
}

struct Armor {
    Color mid,light,shade,trim,suit,fold;
    explicit Armor(bool alt):
        mid(alt?0x955e54:0x868f94),light(alt?0xf9bda2:0xc1cbce),
        shade(alt?0x4c3331:0x4d5b60),trim(alt?0x6f3f36:0x616e73),
        suit(alt?0x28151f:0x0a0c0e),fold(alt?0x5f303a:0x293136){}
    void pin(Ink d,Point c,double r) const {
        d.dot(Outline,c,r); d.dot(trim,c,r-.55);d.dot(mid,c+Point{.22,-.4},r-.8);
    }
    void plate(Ink d) const {
        d.cel(shade,{{-12,-10},{-4,-13,9,-12},{15,-10,14,0},{13,11,9,12},
            {-7,14,-12,10},{-15,3,-12,-10}},1.25);
        d.cel(mid,{{-9,-10},{-4,-11,10,-11},{14,-8,13,1},{12,10,9,11},
            {-6,12,-9,9},{-12,1,-9,-10}});
        d.cel(light,{{3,-11},{8,-11},{9,-4,7,0},{10,6,8,11},{4,11},{6,5,2,0},{4,-7,3,-11}});
        d.cel(trim,{{-7,-10},{-4,-11},{-7,-2,-4,1},{-2,8,-3,11},{-7,10},{-10,2,-7,-10}});
        pin(d,{-8,-6},2.15);pin(d,{-8,6},1.95);
    }
    void vest(Ink d) const {
        d.cel(suit,{{-28,0},{28,0},{25,21,17,29},{16,45},{-18,45},{-19,29},{-28,20}},1.2);
        d.cel(fold,{{-25,6},{-15,14,-8,13},{12,15,23,8},{16,18,8,17},
                  {2,15,-18,17},{-17,27},{-21,24}});
        d.cel(trim,{{-18,20},{-8,26,17,21},{15,35},{13,44},{-17,44}},1.05);
        d.cel(shade,{{-17,22},{-11,25,-4,25},{-6,38},{-15,43}});
        d.cel(mid,{{8,25},{16,23},{14,41},{8,41}});
        d.stroke(Outline,.8,{{-1,26},{1,39}});
    }
    void mantle(Ink d) const {
        d.cel(trim,{{-27,0},{-18,-3,-12,-7},{-9,-12,8,-11},{13,-6},
            {23,-4,27,0},{12,13,-7,10},{-18,8,-27,0}},1.1);
        d.cel(mid,{{-25,0},{-17,-2,-11,-6},{-1,-2,11,-6},{24,0},{2,17,-25,0}});
        d.cel(light,{{5,-5},{10,-7},{21,-1},{16,1},{10,6,9,6},{14,2}});
        d.cel(shade,{{-23,-1},{0,7,25,-1},{0,10,-23,-1}});
        d.cel(mid,{{-11,-7},{-10,-14},{10,-14},{12,-7},{3,-1,-11,-7}},.85);
        d.cel(shade,{{-11,-7},{-10,-13},{-5,-13},{-3,-6},{2,-5},{-7,-5,-11,-7}});
        pin(d,{0,4.5},1.75);pin(d,{17,1.5},1.5);
    }
    void belt(Ink d) const {
        d.cel(shade,{{-20,-4},{-3,0,17,-4},{16,5},{1,9,-20,5}},1.05);
        for (int x:{-16,-8,9,16}) {
            auto p=d.tilt({double(x),.6},-x*.72);
            p.cel(trim,{{-4,-4},{2,-5,4,-4},{3,5},{-4,5}},.85);
            p.poly(mid,{{-3.5,-3},{3.2,-3.5},{2,1},{-3.2,1}});
        }
        d.shape(mid,{{-5,-3},{5,-3},{5,5},{-5,5}},.8);
        d.box(shade,-3.5,-1,7,4);d.box(light,-3.5,-1,7,.65);
    }
    void sash(Ink d,Point a,Point b) const {
        d.taper(Outline,a,b,3.7,2.5);
        d.taper(mid,a,b,2.95,1.8);
        d.taper(trim,a,b,2.2,1.4);
    }
    // Detachable shin armor follows the ankle and toe angle of this cel,
    // including the bent rear leg of the run and the airborne knee.
    void leg(Ink d, Point hip,Point knee,Point ankle,double toe,bool rear) const {
        auto t=d.local(hip,knee-hip);
        double h=(knee-hip).length();
        Color edge=rear?trim:mid,gloss=rear?mid:light;
        t.cel(suit,{{-11,-4},{2,-8,10,-3},{14,h*.3,7,h+2},{-6,h+3},{-11,h*.55,-11,-4}},1.25);
        t.cel(fold,{{-10,1},{-4,h*.45,-5,h},{-8,h*.72},{-10,h*.28}});
        t.cel(edge,{{-6,h*.24},{6,h*.23},{7,h*.60},{-5,h*.65}},1);
        t.cel(gloss,{{1,h*.28},{4,h*.3},{6,h*.57},{3,h*.6}});
        t.stroke(Outline,.85,{{-5,h*.38},{6,h*.37}});
        auto s=d.local(knee,ankle-knee);
        h=(ankle-knee).length();
        s.cel(suit,{{-6,-3},{6,-4},{9,h*.34,5,h+5},{-5,h+5},{-5,h*.6,-9,h*.41},{-9,h*.16,-6,-3}},1.1);
        s.cel(edge,{{-8,h*.27},{0,h*.24,9,h*.28},{8,h*.67,6,h*.86},{1,h*.89,-6,h*.85},
                   {-9,h*.48,-8,h*.27}},1.05);
        s.cel(gloss,{{4,h*.28},{8,h*.3},{7,h*.67,5,h*.84},{2,h*.86},{4,h*.52}});
        s.cel(shade,{{-8,h*.3},{-4,h*.28},{-4,h*.60,-2,h*.84},{-6,h*.83}});
        for(double level:{.45,.68}) {
            double q=h*level;
            s.cel(shade,{{-8,q-1},{0,q+1,8,q-1},{8,q+1},{0,q+3,-8,q+1}},.55);
        }
        s.cel(trim,{{-5,-4},{-1,-9,5,-6},{10,-2,6,5},{4,12,0,10},{-7,5,-5,-4}},1);
        s.cel(gloss,{{-3,-3},{0,-7,4,-5},{8,-1,4,6},{2,10,0,7},{-4,3,-3,-3}});
        s.cel(edge,{{-3,0},{1,-2,5,3},{4,9,1,8}});
        auto f=d.tilt(ankle,toe);
        f.cel(0x14171a,{{-7,-4},{4,-5},{8,0,15,1},{24,2,24,8},{24,12},
                 {-9,12},{-9,8,-7,-4}},1.2);
        f.cel(edge,{{-7,-4},{4,-5},{7,-1,14,1},{21,2,22,6},{13,7,5,6},{2,6,-7,-4}},.9);
        f.cel(gloss,{{-2,-3},{3,-4},{7,1,16,2},{13,3,12,6},{9,6},{5,1,-2,-3}});
        f.cel(shade,{{-7,-3},{0,2,5,6},{-7,5}});
        f.cel(edge,{{-8,8},{8,11,23,8},{24,11},{-8,12}},.8);
        for (int j=-5;j<21;j+=5) f.box(Outline,j,10.4,1.5,2);
        pin(f,{2,0},1.35);
    }
    void cuff(Ink d,Point elbow,Point hand) const {
        auto s=d.local(elbow,hand-elbow);
        double h=(hand-elbow).length();
        s.cel(shade,{{-8,0},{0,-4,9,-1},{10,h*.42,6,h},{-6,h},{-10,h*.48,-8,0}},1.05);
        s.cel(mid,{{-6,.2},{-1,-2,8,.1},{8,h*.48,5,h-1},{-5,h-1},{-6,h*.5}});
        s.cel(light,{{3,0},{6,0},{5,h*.70,3,h-1},{1,h-1},{3,h*.52}});
        s.cel(trim,{{-8,5},{-1,3,9,6},{9,8},{-1,5.5,-8,7}},.7);
        s.cel(trim,{{-7,h-5},{4,h-6,7,h-4},{6,h-2},{-2,h-3,-7,h-3}},.65);
    }
    void fist(Ink d,Point elbow,Point wrist) const {
        auto s=d.local(wrist,wrist-elbow);
        s.cel(trim,{{-6,-2},{5,-2},{10,3,8,10},{6,14,2,15},{-8,14,-9,9},{-9,3,-6,-2}},1.15);
        s.cel(mid,{{-6,0},{3,-2},{8,1,7,9},{2,12,-6,9},{-8,3}});
        s.poly(light,{{-4,0},{2,-1},{6,3},{3,8},{-2,7}});
        s.cel(shade,{{4,4},{9,6,7,10},{1,12,-6,10},{-5,8},{0,9,4,4}},.65);
        for(int j=-4;j<=3;j+=3) s.taper(Outline,{double(j),10},{j-.6,14},.45,.24);
    }
};
struct SteelPose {
    Point mask,collar,buckle;
    double tilt,roll,hip;
    Point shoulder;
    double slope,depth;
    Point far{};
    double scale=1;
};
inline SteelPose steelPose(Key m) {
    int n=index(m);
    if (m.starts_with("punch_")) {
        switch(n) {
            case 1:return {{65,12},{63,32},{70,84},-4,-2,-11,{29,42},-27,1.1,{98,31}};
            case 2:return {{99,13},{83,27},{53,66},12,19,21,{99,38},-8,1.05,{39,25}};
            case 3:return {{98,13},{82,28},{47,66},10,18,23,{96,39},22,1.05,{47,24}};
            case 4:return {{94,14},{79,28},{49,69},14,22,28,{72,40},19,1.08};
        }
    }
    if (m.starts_with("run_")) {
        static constexpr SteelPose run[]{
            {{102,13},{87,31},{77,80},14,17,16,{96,40},14,1.1,{55,32}},
            {{79,13},{68,30},{52,79},12,16,12,{62,42},-4,1.12},
            {{66,13},{55,32},{36,80},11,16,8,{37,43},-12,1.13,{69,35}},
            {{89,13},{81,33},{64,78},13,16,12,{55,40},21,1.13,{97,40}},
            {{93,13},{86,34},{73,83},9,15,12,{56,40},33,1.09,{107,43}},
            {{77,13},{67,34},{52,82},15,13,15,{44,37},33,1.15,{85,38}},
            {{66,13},{57,33},{37,85},11,15,16,{40,40},16,1.09,{70,43}},
            {{97,13},{81,32},{69,81},18,23,13,{82,40},23,1.11,{57,31}}};
        return run[std::min(n,8)-1];
    }
    if (m.starts_with("knee_"))
        return n==1?SteelPose{{97,12},{84,31},{65,74},9,19,15,{54,23},9,1.03,{116,33}}
                   :SteelPose{{84,14},{77,28},{85,77},-10,26,25,{49,25},9,1.05};
    if (m.starts_with("jump_punch_"))
        return n==1?SteelPose{{81,56},{72,70},{46,111},28,28,26,{47,53},-20,.88,{89,82}}
                   :SteelPose{{126,39},{108,43},{55,79},45,36,31,{113,68},32,1.13,{89,22}};
    if (m.starts_with("jump_"))
        return n==1?SteelPose{{60,36},{62,57},{62,107},-12,0,-2,{37,54},-30,.87,{85,54}}
                   :SteelPose{{67,16},{58,34},{42,68},21,9,12,{33,15},-15,.78,{88,25}};
    if (m.starts_with("hit_")) {
        if (n==1) return {{42,15},{45,32},{60,82},-32,-23,-18,{17,58},17,1.11,{74,22}};
        if (n==2) return {{13,44},{30,50},{62,65},-78,-66,-69,{22,44},-66,1.05,{},.93};
        return {{14,45},{29,36},{72,34},-100,-98,-85,{25,56},-38,1};
    }
    if (m.starts_with("cannon_")) {
        if (n==1) return {{59,13},{54,32},{36,77},9,8,-4,{26,35},14,1.1,{67,34}};
        if (n==2) return {{57,13},{46,31},{35,78},14,12,-6,{34,34},19,1.12};
        return {{55,13},{42,30},{33,78},17,11,-8,{52,33},12,1.1};
    }
    if (m.starts_with("crouch_")) return {{86,14},{79,32},{60,57},21,12,6,{35,29},14,1.12,{108,25}};
    return {{61,11},{55,33},{47,79},4,-7,-9,{18,44},-1,1.07,{78,37}};
}

struct Leg { Point knee,ankle; double toe; };
struct Stride { Leg rear,near; Point elbow{},hand{}; };
inline Stride stance(Key m) {
    int n=index(m);
    if (m.starts_with("punch_")) {
        switch(n) {
            case 1:return {{{107,116},{91,151},0},{{71,125},{50,164},5},{123,56},{139,78}};
            case 2:return {{{74,108},{62,143},0},{{49,111},{22,156},6},{136,47},{164,63}};
            case 3:return {{{67,108},{53,137},0},{{44,112},{21,149},6},{117,51},{131,61}};
            case 4:return {{{77,103},{63,132},2},{{48,105},{22,142},3},{92,66},{111,70}};
        }
    }
    if (m.starts_with("run_")) {
        static constexpr Stride cycle[]{
            {{{110,110},{129,139},-44},{{58,125},{24,127},70},{117,61},{134,51}},
            {{{88,111},{83,144},0},{{54,122},{17,128},76},{86,65},{108,62}},
            {{{62,110},{51,143},1},{{51,112},{20,139},28},{29,72},{54,77}},
            {{{56,122},{32,151},4},{{102,97},{85,137},22},{34,68},{56,85}},
            {{{50,133},{19,132},67},{{91,116},{116,148},-34},{26,62},{43,82}},
            {{{54,125},{19,123},63},{{86,127},{74,164},2},{24,67},{42,88}},
            {{{44,117},{19,134},54},{{60,125},{44,154},1},{24,68},{41,93}},
            {{{116,96},{89,130},33},{{55,121},{27,160},4},{110,71},{134,70}}};
        return cycle[std::min(n,8)-1];
    }
    if (m.starts_with("crouch_"))
        return {{{105,78},{84,108},0},{{61,85},{50,124},6},{11,56},{24,78}};
    if (m.starts_with("knee_"))
        return n==1?Stride{{{117,95},{94,127},0},{{47,114},{21,141},10},{37,41},{72,32}}
                   :Stride{{{92,109},{75,155},28},{{132,73},{108,113},50},{22,34},{16,44}};
    if (m.starts_with("jump_punch_"))
        return n==1?Stride{{{80,151},{41,178},70},{{30,132},{14,150},60},{21,35},{35,13}}
                   :Stride{{{97,95},{72,117},25},{{57,128},{20,149},64},{132,98},{135,126}};
    if (m.starts_with("jump_"))
        return n==1?Stride{{{72,153},{64,207},18},{{48,151},{41,205},32},{16,41},{25,16}}
                   :Stride{{{102,92},{74,114},25},{{40,91},{45,117},52},{9,29},{14,13}};
    if (m.starts_with("hit_"))
        return n==2?Stride{{{107,37},{151,45},-71},{{99,58},{138,68},-46}}:
               n==3?Stride{{{111,12},{139,45},-21},{{118,34},{160,46},-49}}:
               Stride{{{95,111},{81,147},2},{{51,118},{40,158},7},{19,92},{38,87}};
    if (m.starts_with("cannon_"))
        return {{{79,104},{62,137},2},{{34,109},{19,151},2}};
    return {{{81,111},{66,143},1},{{36,114},{21,157},3},{19,80},{44,65}};
}
inline std::shared_ptr<MemberData> slade(const MemberData& base,bool alt,Key move,int id) {
    auto p=steelPose(move);
    auto q=stance(move);
    Armor a(alt);
    int n=index(move);
    bool prone=move.starts_with("hit_")&&n>=2;
    bool back=(move.starts_with("punch_")&&n>=2) || (move.starts_with("run_")&&(n<3||n==8)) ||
        (move.starts_with("jump_punch_") && n==2);
    bool ready=move.starts_with("stand_");
    bool air=move.starts_with("jump") || (move.starts_with("knee_")&&n==2);
    bool guard=move.starts_with("cannon_")||move.starts_with("crouch_");
    Fit fit=prone?Fit{1.10,1.0}:Fit{ready?.94:1.,air?1.105:1.15,0,-1.};
    Cel work(base,fit);
    Ink d=work.draw;
    {
        double turn=q.near.knee.x>q.rear.knee.x?9:-9;
        auto hip=d.tilt(p.buckle,p.hip);
        hip.cel(a.suit,{{-18,-1},{19,-3},{17,13},{1,22},{-16,14}},1.2);
        a.leg(d,p.buckle+(prone?Point{4,-8}:Point{-turn,6}),q.rear.knee,q.rear.ankle,q.rear.toe,true);
        a.leg(d,p.buckle+(prone?Point{3,8}:Point{turn,6}),q.near.knee,q.near.ankle,q.near.toe,false);
    }
    work.stencil([&](const Pigment& c,int x,int y)->Color {
        const double u=x-p.mask.x,v=y-p.mask.y;
        // The old knuckle starts six pixels above the end of the cuff.
        // Mask its entire contour before fitting the shorter gauntlet.
        if (ready && x>73 && y>=60) return 0;
        if (!prone && std::abs(u)<=15 && v<13 && v>=-17) return 0;
        if (prone && x>=p.buckle.x+4 && (n==2 ? y>23 || x>114 : y<60 || x>115)) return 0;
        if (move.starts_with("knee_") && n==2 && x>99 && y>55) return 0;
        if (move.starts_with("punch_") && n==2 && x>162) return 0;
        if (move.starts_with("jump_punch_") && n==1 && y<26 && x>35) return 0;
        if (move.starts_with("run_") && (n==4 || n==8) && x>p.buckle.x+17 && y>=p.buckle.y+2)
            return 0;
        if (!prone && y>p.buckle.y+3) {
            if (move.starts_with("knee_")) return 0;
            bool arm=(x>p.buckle.x+32||x<p.buckle.x-35) && y<p.buckle.y+(guard && !move.starts_with("cannon_")?38:20);
            if (!arm || (guard && x>p.buckle.x+32 && x<p.buckle.x+48 && y>p.buckle.y+16)) return 0;
        }
        if (c.luma<25) return 0x06070a;
        bool blue=c.b>c.r+32 && c.b>c.g+15;
        bool skin=c.r>c.b+14;
        if (skin) return tint(a.suit,a.fold,c.luma+25);
        if (blue) return tint(a.shade,a.mid,std::clamp((c.luma-60)*2,0,256));
        bool shirt=y<p.buckle.y+6 && x>std::min(p.buckle.x,p.collar.x)-25 &&
                   x<std::max(p.buckle.x,p.collar.x)+24;
        if (ready && y>41 && y<76 && x<67) shirt=false;
        if (shirt || (prone && x<80)) return c.luma>200?a.suit:tint(a.suit,a.fold,c.luma+20);
        if (c.luma<105) return tint(0x08090a,a.shade,c.luma*2);
        return tint(a.trim,a.light,std::clamp((c.luma-90)*3/2,0,255));
    });
    if (ready) {
        a.cuff(d,{80,56},{87,73});
        a.fist(d,{78,60},{89,72});
        a.vest(d.tilt({51,34},5));
    }
    if (p.far.x) a.plate(d.tilt(p.far,-23,.84));
    d.taper(a.suit,p.mask,p.collar,8,10);
    a.mantle(d.tilt(p.collar,p.roll));
    if (ready) {
        a.sash(d,{32,29},{64,76});
    } else if (prone) {
        a.sash(d,p.collar+Point{0,11},p.buckle+Point{0,-11});
    } else if (!back) {
        a.sash(d,p.collar+Point{-17,-2},p.buckle+Point{14,-4});
    } else a.sash(d,p.collar+Point{13,5},p.buckle+Point{-8,-5});
    a.belt(d.tilt(p.buckle,p.hip));
    a.plate(d.tilt(p.shoulder,p.slope,p.depth));
    if (q.hand.x && !prone) {
        a.cuff(d,q.elbow,q.hand);
        const bool fist=move.starts_with("run_")?(n==3||n==4||n==5||n==6||n==7):
            move.starts_with("jump_punch_")||move.starts_with("crouch_")||move.starts_with("knee_")||
            (move.starts_with("punch_")&&n==2);
        if (fist || ready) a.fist(d,q.elbow,q.hand);
    }
    helmet(d.tilt(p.mask,p.tilt,p.scale),alt,back?.71:1);
    return work.finish(id,base.number);
}


// Selection uses the full standing cast, with hands lowered and feet
// apart. Keep the heavy upper silhouette but lengthen the shin guards.
inline std::shared_ptr<MemberData> sladeStill(const MemberData& base,bool alt,int id) {
    Cel work(base,{});
    Armor a(alt);
    auto d=work.draw.stretch({80,0},1.42,1.42);
    a.leg(d,{8,89},{16,127},{21,169},0,true);
    a.leg(d,{-8,89},{-18,129},{-20,172},7,false);
    d.cel(a.suit,{{-18,73},{18,73},{22,94},{11,106},{-3,97},{-18,107},{-20,86}},1.15);
    d.cel(a.fold,{{-3,89},{9,91},{0,97},{-9,93}});
    for(int side:{-1,1}) {
        auto arm=d.stretch({},side,1.);
        arm.cel(a.suit,{{19,32},{43,36},{41,53,45,66},{46,75,39,83},
                         {31,84},{27,71,26,53}},1.1);
        arm.cel(a.trim,{{27,53},{41,51},{42,63},{30,66}},.95);
        arm.cel(a.fold,{{28,53},{33,55},{34,63},{29,63}});
        arm.cel(a.mid,{{37,53},{40,52},{41,62},{37,63}});
        a.cuff(arm,{38,71},{34,102});
        a.fist(arm,{38,71},{34,102});
    }
    d.taper(Outline,{3,18},{0,39},9,13);
    a.vest(d.stretch({0,36},1.08,1.09));
    a.mantle(d.stretch({2,35},1.26,1.14));
    a.plate(d.tilt({-32,43},9,1.10));
    a.plate(d.tilt({32,42},-9,1.04));
    a.sash(d,{-22,33},{14,81});
    a.belt(d.stretch({0,84},1.19,1.17));
    helmet(d.tilt({4,14},-4,.97),alt,.92);
    return work.finish(id,base.number);
}
} // namespace bb::versus::cels
