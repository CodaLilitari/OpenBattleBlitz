#pragma once
#include "guest_cels.hpp"

namespace bb::versus::cels {

// Local landmarks in the Robin cels. Use the actual elbow-to-knuckle
// vector for the cuff. In a crossed guard it can pass in front of the belt.
struct Cuff { Point elbow,fist; };
struct Vigil {
    Point mask;
    double lean=0;
    int view=0; // 0 three-quarter, 1 side, 2 back and negative for reversed
    Cuff near,far;
    Point waist,emblem,collar,tail;
    double roll=0;
};
inline Vigil vigil(Key m) {
    int n=index(m);
    if(m.starts_with("punch_")) {
        switch(n) {
            case 1:return {{47,17},11,0,{{4,63},{13,48}},{{73,55},{94,39}},
                           {33,67},{40,48},{26,40},{9,121},12};
            case 2:return {{61,17},12,1,{{13,41},{39,37}},{{53,53},{74,55}},
                           {34,55},{49,43},{42,31},{-4,101},20};
            case 3:return {{64,16},16,1,{{81,43},{108,41}},{{21,35},{35,23}},
                           {39,55},{},{43,29},{-14,93},11};
            default:return {{42,16},10,1,{{55,54},{69,46}},{{34,54},{42,57}},
                           {27,58},{},{31,29},{-21,93},10};
        }
    }
    if(m.starts_with("kick_")) {
        switch(n) {
            case 1:return {{52,17},5,1,{{21,65},{5,84}},{{83,46},{72,30}},
                       {57,68},{59,48},{44,40},{14,124},4};
            case 2:return {{50,17},14,0,{{28,38},{38,31}},{{69,17},{98,22}},
                       {56,53},{54,40},{43,26},{-13,58},-18};
            case 3:return {{72,16},21,0,{{39,42},{15,54}},{{89,30},{108,41}},
                       {95,54},{89,39},{67,33},{-12,52},-27};
            default:return {{69,17},16,0,{{34,32},{9,42}},{{96,17},{107,24}},
                       {77,52},{74,39},{57,29},{-9,65},-19};
        }
    }
    if(m.starts_with("jump_")) {
        switch(n) {
            case 1:return {{85,17},29,0,{{35,22},{13,46}},{{114,14},{122,35}},
                         {55,47},{69,40},{70,24},{21,78},19};
            case 2:return {{45,15},6,0,{{7,54},{10,84}},{{67,55},{57,77}},
                         {41,62},{50,45},{34,32},{10,120},11};
            case 3:return {{59,16},15,0,{{17,14},{8,23}},{{73,31},{99,29}},
                         {41,59},{52,44},{41,22},{-30,20},4};
            case 4:return {{45,19},27,0,{{19,14},{23,25}},{{75,24},{95,9}},
                         {34,57},{46,41},{32,29},{-17,12},10};
            default:return {{74,17},19,0,{{34,40},{12,62}},{{92,41},{110,61}},
                         {47,53},{63,45},{59,28},{-15,57},17};
        }
    }
    if (m.starts_with("flyingkick_"))
        return n==1?Vigil{{44,17},11,1,{{49,39},{72,27}},{},
                       {33,55},{},{29,28},{-18,78},-8}:
                   Vigil{{49,16},-8,2,{{34,39},{10,54}},{},
                       {63,54},{},{46,29},{21,92},-30};
    if (m.starts_with("walk_")) {
        switch(n) {
            case 1:return {{99,16},10,1,{{66,15},{49,31}},{{96,48},{106,52}},
                       {73,50},{87,41},{83,32},{21,17},31};
            case 2:return {{85,16},14,1,{{52,49},{76,56}},{{62,55},{86,50}},
                       {},{73,43},{65,27},{-8,52},27};
            case 3:return {{78,15},13,1,{{94,49},{100,30}},{{46,16},{32,35}},
                       {},{},{69,29},{-7,76},22};
            case 4:return {{105,16},13,1,{{110,52},{115,39}},{},
                       {},{},{92,25},{28,10},19};
            case 5:return {{85,16},12,1,{{56,55},{80,50}},{{54,57},{76,59}},
                       {},{},{68,27},{-8,57},18};
            default:return {{78,16},16,1,{{90,51},{99,29}},{{44,16},{29,37}},
                       {53,54},{69,44},{58,30},{-8,69},25};
        }
    }
    if (m.starts_with("hit_")) return {{16,18},-25,-1,{{8,52},{42,59}},{{53,45},{73,70}},
                       {26,66},{28,46},{28,33},{67,98},-19};
    if (m.starts_with("fall_"))
        return n==1?Vigil{{16,20},-33,0,{{9,50},{34,32}},{{47,31},{75,26}},
                       {35,62},{29,51},{29,39},{80,4},-48}:
                      Vigil{{20,24},-85,0,{{5,23},{15,36}},{{67,23},{36,39}},
                       {},{42,26},{36,20},{80,23},-74};
    if (m.starts_with("softlanding_")) return {{54,21},30,1,{{37,43},{66,41}},{{55,30},{80,20}},
                       {36,60},{45,50},{36,31},{-13,65},6};
    if (m.starts_with("standup_")) return {{51,18},15,1,{{12,52},{9,84}},{{51,57},{58,76}},
                       {28,59},{40,45},{29,32},{-14,98},12};
    if (m.find("throw_")!=Key::npos) {
        // In both throws the hand and the load pass over the head. The
        // disc and bomb versions leave the hand at different heights.
        bool disc=m.starts_with("disc");
        switch(n) {
            case 1:return {{42,18},12,1,{{22,39},{12,52}},{{45,53},{61,74}},
                        {27,59},{38,45},{28,32},{1,100},5};
            case 2:return {{66,18},12,1,{{74,55},{82,47}},{},
                        {36,53},{},{54,34},{-18,67},24};
            case 3:return disc?Vigil{{71,19},15,1,{{76,54},{90,39}},{{46,11},{29,3}},
                        {},{},{54,30},{-13,47},17}:
                        Vigil{{71,18},15,1,{{76,54},{90,39}},{{50,8},{25,12}},
                        {},{},{54,30},{-13,47},17};
            case 4:return disc?Vigil{{68,33},22,0,{{36,45},{63,63}},{{92,46},{91,24}},
                        {41,68},{53,54},{48,43},{-8,78},24}:
                       Vigil{{68,26},22,0,{{36,45},{63,59}},{{92,46},{90,12}},
                       {41,61},{53,48},{48,37},{-8,74},24};
            case 5:return disc?Vigil{{62,29},24,0,{{39,37},{25,13}},{{24,48},{10,66}},
                       {36,62},{46,52},{29,40},{-10,85},20}:
                       Vigil{{62,36},25,0,{{39,38},{14,10}},{{24,53},{10,71}},
                       {36,68},{46,57},{29,46},{-10,91},20};
            case 6:return {{59,43},30,0,{{34,42},{50,12}},{{23,58},{13,75}},
                       {35,77},{44,65},{32,53},{-11,95},19};
            case 7:return {{74,17},27,0,{{50,48},{28,24}},{{27,23},{17,41}},
                       {},{55,35},{49,28},{-14,18},34};
            case 8:return {{83,17},9,1,{{38,38},{9,49}},{{99,22},{121,18}},
                       {54,47},{68,40},{61,23},{1,8},30};
            default:return {{71,35},19,1,{{32,52},{12,72}},{{73,28},{80,7}},
                       {38,66},{52,57},{54,43},{-12,63},31};
        }
    }
    return {{24,18},11,0,{{17,63},{42,51}},{{39,65},{59,62}},
            {17,69},{24,48},{12,37},{-1,128},-6};
}

struct XColors {
    Color red,shade,rim,suit,glove,cuff,lining;
    explicit XColors(bool alt):
        red(alt?0x00e8ea:0xd4092e),shade(alt?0x004b7a:0x710b20),
        rim(alt?0x52769a:0x39404c),suit(alt?0x152746:0x0e0f16),
        glove(alt?0xb1d7ef:0x93a3bf),cuff(alt?0x50698e:0x48566b),
        lining(alt?0x304988:0x354655) {}
};

inline void crossMark(Ink d,const XColors& p) {
    d.cel(p.shade,{{-8,-6},{0,-1.9},{7,-5.6},{2,0},{8,6},{0,1.9},{-10,8},{-2,0}});
    d.cel(p.red,{{-7,-5.4},{0,-1.1},{6.7,-5.3},{1.7,-.2},{6.5,4.8},{0,1.2},{-9.3,7.4},{-1.7,-.1}});
}

inline void skull(Ink d,const XColors& p,int view) {
    if(view<0) { d=d.stretch({},-1,1); view=0; }
    d.cel(Outline,{{-12,5},{-17,-14,-3,-15.7},{12,-18,13,0},
                   {13,10,6,14},{-4,16,-12,5}},1.35);
    if(view==2) {
        d.cel(p.rim,{{-12,1},{-12,-16,2,-14},{-9,-11,-12,1}});
        d.cel(0xe8eaf1,{{9,-8},{15,-1,9,10},{11,1}});
        return;
    }
    bool side=view==1;
    d.cel(p.cuff,{{-11,4},{-14,-11,-3,-14},{9,-17,12,-3.5},
                   {13,9,7,12.7},{-2,13.5},{-9,8}});
    d.cel(0xc4ccd7,{{-8,4},{-10,-11,0,-14},{10,-14,12,-3},
               {13,6,8,12},{1,13},{-2,7}});
    d.cel(0xf8f9fa,{{-5,3},{-7,-11,1,-13.5},{9,-13,11,-4},
                 {12,4,9,11.4},{5,12},{3,6.6}});
    d.cel(Outline,{{-11,-.7},{-2,.1,4.5,6},{-4,8.6,-11,-.7}});
    d.cel(0xffffff,{{-7.8,1.2},{-2,2.4,2.2,5.1},{-4,5.8,-7.8,1.2}});
    if (!side) {
        d.cel(Outline,{{7.1,6},{8,1,12.9,-1.4},{12.1,6,7.1,6}});
        d.cel(0xffffff,{{8.8,4.5},{9.8,1.5,11.8,.9},{11.6,4.1,8.8,4.5}});
    } else {
        d.cel(Outline,{{-11,4},{2,11},{3,15},{-6,13}});
    }
    for(int i=0;i<3;++i) {
        double x=(side?5.:1.)+i*(side?2.35:3.05);
        d.stroke(Outline,1.25,{{x-.1,9.1},{x+.5,13.8}});
    }
    auto sigil=d.stretch({side?6.8:4.,-5.7},side?.58:.69,1.);
    crossMark(sigil,p);
}

inline void scallops(Ink d,Point root,Point end,double span,const XColors& p) {
    auto cape=d.local(root,end-root).stretch({},span/32.,(end-root).length()/100);
    cape.cel(Outline,{{-1,0},{-20,17,-17,68},{-18,89,-15,102},
                       {-9,88,-3,96},{1,86,7,95},{12,85,17,100},
                       {19,59,13,25},{10,2}});
    cape.cel(p.lining,{{1,3},{-18,24,-15,91},{-10,85,-4,92},
                      {1,83,7,92},{12,83,15,90},{14,44,9,17}});
    cape.cel(p.suit,{{-10,84},{-10,21,2,7},{-5,35,-10,84}});
    cape.cel(p.suit,{{10,88},{6,64,8,33},{9,64,10,88}});
}
inline void utilityBand(Ink belt,const XColors& p) {
    belt.cel(p.cuff,{{-10,-4},{-4,-1.7,10,-3},{10,3},{-2,5.4,-10,3}},.95);
    belt.cel(p.glove,{{-7,-2.9},{-1,-1.4,9,-2.5},{9,2.6},{0,4.2,-7,3.2}});
    for(double x:{-6.2,-1.2,5.3})belt.stroke(Outline,.73,{{x-.5,-2.3},{x+.12,3.6}});
}
// The raised hands bend at the wrist. The palm follows the guard angle,
// while the two armour seams turn with the forearm.
inline void gauntlet(Ink d,const XColors& p,Cuff c,double size) {
    Point dir=c.fist-c.elbow;
    double length=dir.length();
    if(length<13*size) return;
    auto seam=d.local(mix(c.elbow,c.fist,.19),dir,size);
    for(double y:{0.,length*.145/size}) {
        seam.stroke(p.cuff,1.1,{{-4.3,y-1},{-1.8,y+.6},{.4,y-.6},{2.2,y+.6},{4.3,y-.6}});
        seam.stroke(Outline,.64,{{-4.3,y-.6},{-1.8,y+1},{.4,y-.2},{2.2,y+1},{4.3,y-.2}});
    }
}
inline void openHand(Ink d,const XColors& p) {
    d.cel(p.cuff,{{-7,-2.9},{-4,-5,1,-4.5},{5,-4.6,8,-1.5},{10,1,9.2,4.7},
                  {7.8,5.6},{3.8,2.9},{-.7,2.8},{-3,5.1,-5.1,4.3},{-5,2},{-7,2.9}},1.);
    d.cel(p.glove,{{-7,-2.25},{-4,-4.4,.1,-4},{5,-4,8,-.5},{9,1,8.8,3.5},
                   {5,.8},{.8,1.4},{-2.3,3.3,-4.7,3.7},{-4.5,1},{-7,2}});
    d.taper(p.cuff,{3,-2.5},{8,1},.55,.12);
    d.taper(Outline,{3.5,-.7},{8.8,3},.53,.18);
    d.taper(Outline,{2.7,1},{6.8,3.3},.45,.12);
    d.taper(p.cuff,{-.5,1.4},{-3.5,3.8},.64,.1);
    crossMark(d.stretch({-1.65,-.85},.44,.46),p);
}
inline void clenched(Ink d,const XColors& p) {
    d.cel(p.cuff,{{-7,-3.4},{-1,-5.6},{3.3,-5.3},{5.5,-3.8},{6.15,.2},{4.7,4.2},
                    {-.7,5.2},{-3,4.8},{-6.4,2.7}},1.);
    d.cel(p.glove,{{-7,-3.1},{-.9,-5},{3,-4.9},{4.3,-3.5},{3.9,1.1},
                     {-.8,1.9},{-2,3.7},{-6.5,2.5}});
    d.stroke(Outline,.8,{{4,-3.5},{4,1.55},{.5,2.3},{-1.2,4.7}});
    for(int y:{-2,0,2}) d.taper(Outline,{3.9,double(y)},{5.65,y+.44},.47,.07);
    crossMark(d.stretch({-1.6,-1.6},.44,.45),p);
}

inline bool inSleeve(Point pt,Cuff c,double size) {
    if(!c.fist.x) return false;
    Point arm=c.fist-c.elbow;
    double t=((pt.x-c.elbow.x)*arm.x+(pt.y-c.elbow.y)*arm.y)/
             std::max(.01,arm.x*arm.x+arm.y*arm.y);
    if(t<-.03) return false;
    Point dist=pt-mix(c.elbow,c.fist,std::min(1.,t));
    double r=(t>.7?8.:5.7)*size;
    return dist.x*dist.x+dist.y*dist.y<r*r;
}
inline std::shared_ptr<MemberData> red(const MemberData& base,bool alt,Key move,int id) {
    bool still=move=="still";
    Vigil pose=still?Vigil{{51,25},3,0,{{18,99},{31,133}},{{72,99},{64,132}},
                              {46,95},{52,73},{39,58},{36,201},2}:vigil(move);
    XColors p(alt);
    double s=still?1.48:1.;
    Fit fit=still?Fit{}:Fit{1.02,1.045};
    Cel work(base,fit);
    Ink d=work.draw;
    scallops(d,pose.collar,pose.tail,still?57.:34,p);
    bool floor=move=="fall_02";
    work.stencil([&](Pigment c,int x,int y)->Color {
        Point q{double(x),double(y)};
        double dx=(x-pose.mask.x)/s,dy=(y-pose.mask.y)/s;
        bool hand=inSleeve(q,pose.near,s)||inSleeve(q,pose.far,s);
        bool green=c.g>c.r+12 && c.g>c.b;
        // Overhead throws cross the hair boundary. Keep the whole
        // forearm on that side, including the black contour at the elbow.
        bool windup=move.ends_with("throw_06") && x<44;
        if (!windup && dx> -24 && dx<=14 && dy>=-23 && dy<10 &&
            !(hand && green) && !(hand && dx>12) &&
            !(dy>4&&dx< -12&&c.r>c.g+10)) return 0;
        if (move=="kick_04" && x<83 && y>=97) return 0;
        if (move=="fall_01" && x<19 && y>59) return 0;
        if (move=="walk_03" && x>=90 && x<=94 && y<20) return 0;
        if (move=="walk_06" && x>=57 && x<=61 && y<24) return 0;
        if(c.luma<=18) return 0x06070b;
        if(hand && (green || (c.r>c.b+10 && c.g>c.b+5))) {
            return tint(p.cuff,p.glove,std::clamp((c.luma-24)*4,0,256));
        }
        if (green) return tint(p.suit,p.rim,std::clamp((c.luma-68)*2,0,256));
        if(c.r>c.b+28&&c.g>c.b+20 && c.r<c.g+64) {
            if(c.g>c.r*.77 && c.r-c.b>43 && c.luma>104) {
                return tint(p.suit,p.lining,std::clamp((c.luma-115)*2,0,236));
            }
            return tint(p.suit,p.rim,std::clamp((c.luma-115)*2,0,256));
        }
        if(c.b>c.r+4 || (c.r>105 && std::abs(c.r-c.g)<12))
            return tint(p.suit,p.cuff,std::clamp((c.luma-70)*2,0,200));
        return tint(p.suit,p.rim,std::clamp((c.luma-50)*2,0,220));
    });
    if(pose.waist.x) utilityBand(d.tilt(pose.waist,pose.roll,s*(still?.94:.95)),p);
    if(pose.emblem.x) {
        auto badge=d.tilt(pose.emblem,pose.roll,still?1.15:.74);
        crossMark(badge,p);
    }
    for(auto c:{pose.far,pose.near}) {
        if(!c.fist.x)continue;
        if (move=="stand_01" || (move.starts_with("punch_") && index(move)<=3)) {
            gauntlet(d,p,c,s);
            if (move=="stand_01") {
                bool front=c.elbow.x<30;
                openHand(d.tilt(c.fist,front?-10:11),p);
            } else {
                Point point=c.fist-c.elbow;
                clenched(d.local(c.fist,{-point.y,point.x}),p);
            }
        } else {
            crossMark(d.local(mix(c.elbow,c.fist,.89),c.fist-c.elbow,.36*s),p);
        }
    }
    auto mask=d.tilt(pose.mask,pose.lean,(floor?.91:s));
    skull(mask,p,pose.view);
    return work.finish(id,base.number);
}
} // namespace bb::versus::cels
