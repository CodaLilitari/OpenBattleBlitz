#pragma once
#include "guest_cels.hpp"

namespace bb::versus::cels {

// Eyes, collar jewel, belt buckle and bare hands follow the Starfire
// animation. The hands need to stay clear of the segmented silver sleeves.
struct Flight {
    Point face,gem,belt,left,right;
    double roll=0;
    bool profile=false;
};
inline Flight flight(Key m) {
    int n=index(m);
    if(m.starts_with("float_up"))return {{24,13},{19,32},{25,66},{9,87},{},-8,true};
    if(m.starts_with("float_"))return {{39,14},{35,30},{35,64},{5,77},{49,76},-4};
    if(m.starts_with("punch_")) {
        if(n==1)return {{55,14},{53,35},{54,60},{37,30},{69,49},8};
        if(n==2)return {{74,17},{},{58,57},{109,18},{70,49},13,true};
        return {{45,14},{41,32},{37,60},{55,51},{},4};
    }
    if(m.starts_with("kick_")) {
        if(n==1)return {{33,19},{25,34},{20,56},{14,76},{},24,true};
        if(n==2)return {{48,20},{39,34},{47,58},{10,63},{4,49},26,true};
        return {{37,15},{29,32},{35,59},{14,70},{45,64},6};
    }
    if(m.starts_with("flyingkick_"))
        return n==1?Flight{{32,15},{34,30},{55,51},{3,48},{89,46},-27}:
                    Flight{{63,15},{65,31},{80,56},{10,15},{69,44},-27};
    if(m.starts_with("flyingknee_")) {
        if(n==1)return {{59,19},{46,33},{38,62},{7,75},{47,69},23};
        if(n==2)return {{92,17},{79,29},{67,55},{42,54},{74,65},29};
        return {{60,17},{49,33},{47,62},{22,65},{54,65},18};
    }
    if(m.starts_with("hit_")) {
        if(n==1)return {{16,17},{26,36},{34,72},{4,92},{64,70},-10};
        if(n==2)return {{33,15},{33,32},{44,56},{18,66},{79,34},-1};
        return {{},{},{},{43,47},{},-90};
    }
    if(m.starts_with("fall_"))
        return n==1?Flight{{34,16},{27,33},{31,60},{10,68},{35,49},8}:
                    Flight{{41,17},{31,33},{34,62},{5,78},{41,68},18};
    if(m.starts_with("attack_")) {
        if(n==1)return {{41,17},{38,34},{33,62},{6,74},{74,70},7};
        if(n==2)return {{53,29},{43,42},{52,73},{5,10},{68,86},21};
        if(n==3)return {{35,17},{},{28,62},{55,18},{63,66},10};
        return {{27,55},{},{25,102},{27,8},{60,86},14};
    }
    return {{27,14},{24,31},{28,64},{5,78},{39,76},2};
}

inline void crown(Ink d,bool alt,bool side,bool powering,bool hit) {
    const Color hair=0x080615,shine=alt?0x6b274b:0x392471;
    const Color skin=0xea9b60, tan=0xb35c35;
    const Color iris=alt?0xc23167:0x6925b8;
    d.cel(hair,{{-16,5},{-19,-11,-8,-14},{6,-17,10,-12},
                {14,-10,10,4},{2,7},{-11,14}},.8);
    d.cel(shine,{{-17,0},{-14,-10,-9,-9},{-12,-7,-12,-2},{-14,-5}});
    d.cel(tan,{{-9,-6},{8,-9},{9,5,2,12},{-10,9,-9,-6}},1);
    d.cel(skin,{{-6,-5},{6,-8},{8,-2,8,2},{6,10,2,11},{-6,7,-6,-5}});
    d.cel(tan,{{-9,3},{-14,-1,-12,4},{-11,7,-9,6}},.65);
    d.cel(hair,{{-16,-6},{-7,-13,11,-9},{10,-5,6,-3},{7,-6},{3,-4,1,-2},
               {-2,-5,-7,-6},{-10,0,-7,14},{-10,12},{-11,18},{-13,-3}});
    d.cel(shine,{{-12,-9},{-7,-7,-4,-8},{0,-4},{-9,-6}});
    d.cel(shine,{{2,-5},{6,-9,9,-8},{6,-6}});
    auto eye=[&](Ink q) {
        q.cel(shine,{{-4,-4},{-1,-4,3,-1.3},{-3,-2.4}},.38);
        q.cel(Outline,{{-5,-1},{-4,-2},{3,.3},{4,1.1},{-1,5.7,-5,-1}});
        if(hit)return;
        q.cel(powering?0xcd88f9:0xf9e7e9,{{-3,-.35},{3,1},{-.4,4.6,-3,-.35}});
        q.oval(iris,{.7,1.1},1.6,1.45);
        if (!powering) q.dot(Outline,{1.1,1.1},1.04);
        q.dot(0xfffdfe,{.15,.55},.5);
    };
    eye(d.local({side?1.5:-2,0},{0,1},1));
    if(!side) eye(d.local({6.1,-.2},{0,1},.84,-.67));
    d.taper(0x6a311d,{side?7.:3.,4},{side?9.:4.7,4.3},.08,.6);
    if(hit) d.oval(0x3a1919,{2,6.8},1.8,.86);
    else d.cel(0x522316,{{side?1.:-1.,6},{4,7,side?6.:4.5,6.4},{3,8,side?1.:-1.,6}});
    d.taper(shine,{-11,8},{-9,20},1.8,.08);
}

inline std::shared_ptr<MemberData> blackfire(const MemberData& base,bool alt,Key move,int id) {
    bool still=move=="still";
    double s=still?1.56:1.;
    Flight p=still?Flight{{35,22},{36,56},{36,103},{17,144},{46,142},-1}:flight(move);
    bool hit=move.starts_with("hit_");
    const Color ink=0x070615,edge=alt?0x793559:0x392774,
                violet=alt?0xe692ab:0x988ac8,metal=alt?0xffd4c9:0xd7dcf4;
    Fit fit{1,still?1.:1.02};
    Cel work(base,fit);
    if (still) {
        work.draw.cel(ink,{{12,24},{49,22},{52,85},{52,99,45,106},
                            {45,94},{40,99},{39,88},{13,99}},1.05);
        work.draw.cel(edge,{{13,44},{20,39},{20,87},{16,79},{14,88}});
    }
    work.stencil([&](Pigment c,int x,int y)->Color {
        double dx=(x-p.face.x)/s,dy=(y-p.face.y)/s;
        if(p.face.x && dx>=-12&&dx<=9 && dy>=-13 && dy<7) return 0;
        bool hand=(p.left.x && std::abs(x-p.left.x)<7*s && std::abs(y-p.left.y)<9*s) ||
                  (p.right.x && std::abs(x-p.right.x)<7*s && std::abs(y-p.right.y)<9*s);
        if(c.luma<22) return 0x060612;
        if (c.r>c.g+25 && c.g<c.b+4) {
            // Rim lights follow the hair's original motion.
            return tint(ink,edge,std::clamp((c.luma-54)*4,0,256));
        }
        if(c.r>c.b+19 && c.g>c.b+10) {
            if (hand || (!p.face.x && y<28) || (dy<10&&dx> -12&&dx<=9))
                return tint(0x87422a,0xf3aa69,std::min(c.luma*5/4,255));
            if(c.luma<77) return tint(ink,edge,c.luma*2);
            return tint(violet,metal,std::min(256,(c.luma-77)*2));
        }
        if(c.g>c.r+15&&c.g>c.b) return edge;
        if(c.r>c.g+8 && c.b>c.r+12) {
            return tint(ink,edge,std::clamp((c.luma-35)*3,0,256));
        }
        if(c.b>c.r+10 || c.b>110) {
            if(c.luma>140) return tint(violet,metal,std::clamp((c.luma-137)*3,0,255));
            return tint(edge,violet,std::clamp((c.luma-45)*3,0,255));
        }
        return tint(ink,edge,c.luma);
    });
    Ink d=work.draw;
    if (p.belt.x) {
        auto belt=d.tilt(p.belt,p.roll*.7,s);
        belt.oval(Outline,{},4.8,4.7);
        belt.oval(metal,{},4.1,4);
        belt.oval(edge,{},2.95,3);
        belt.dot(violet,{.45,.65},2.35);
        belt.dot(0xf8f6fd,{-1.2,-1.25},1);
    }
    if(p.gem.x) {
        auto stone=d.local(p.gem,{0,1},s);
        stone.dot(Outline,{},3.4);stone.dot(metal,{},2.9);
        stone.dot(ink,{},2.22);stone.dot(edge,{.55,.55},1.5);
        stone.dot(0xfefcf2,{-.66,-.76},.68);
    }
    if(p.face.x) {
        auto head=d.tilt(p.face,p.roll,s);
        if(hit && index(move)==1) head=head.stretch({},-1,1);
        crown(head,alt,p.profile,move.starts_with("attack_"),hit);
    }
    return work.finish(id,base.number);
}
} // namespace bb::versus::cels
