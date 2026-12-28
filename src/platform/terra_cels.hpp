#pragma once
#include "guest_cels.hpp"

namespace bb::versus::cels {

// Jinx's raised heels, flared tunic and hair would read through Terra's
// outline. Fit new cels to the installed key poses instead of tinting them.
// The coordinates are bitmap-local, including for the inverted jumps.
struct GlovePose { Point elbow,palm; bool open=false; double turn=0; };
struct BootPose { Point knee,ankle; double angle; };
struct Fault {
    Point face;
    double nod;
    int yaw; // -1 left, 0 front, 1 right, 2 away
    Point hair,collar,waist;
    GlovePose arm,farArm;
    BootPose leg,farLeg;
    double belt=0;
};
inline Fault fault(Key move) {
    int n=index(move);
    if (move.starts_with("punch_")) {
        if(n==1)return {{40,29},-15,0,{28,67},{46,46},{57,67},
            {{17,57},{13,69},true},{{66,56},{41,56},true},
            {{58,97},{35,116},19},{{93,77},{104,112},3},-36};
        if(n==2)return {{61,21},-10,1,{12,31},{52,35},{38,55},
            {{76,34},{104,28},true,-76},{{31,40},{19,46},true},
            {{38,79},{10,103},18},{{72,64},{75,97},7},14};
        return {{34,27},7,1,{5,59},{31,43},{22,69},
            {{26,67},{49,74},true},{{45,71},{61,82},true},
            {{31,97},{7,124},19},{{54,89},{86,118},2},21};
    }
    if(move.starts_with("kick_")) {
        switch(n) {
            case 1:return {{45,29},17,1,{14,34},{35,42},{20,54},
                {{13,42},{18,53}},{{48,60},{48,52}},
                {{29,76},{6,104},23},{{46,71},{46,102},3},28};
            case 2:return {{46,29},4,2,{29,60},{48,44},{48,71},
                {{24,59},{6,66},true},{{68,44},{70,39}},
                {{45,101},{48,127},65},{{56,105},{60,153},46},-1};
            case 3:return {{22,29},33,0,{21,-8},{39,36},{65,46},
                {{26,53},{10,66},true},{{67,32},{68,23},true},
                {{39,65},{64,72},-25},{{90,57},{67,61},61},75};
            case 4:return {{39,16},7,0,{1,27},{43,32},{63,48},
                {{34,53},{32,71},true},{{71,31},{90,28},true},
                {{52,68},{60,79},71},{{110,46},{147,43},16},-52};
            case 5:return {{68,23},-10,2,{99,23},{72,41},{74,68},
                {{55,56},{32,58},true},{{93,43},{104,38},true},
                {{42,94},{12,108},168},{{96,97},{77,95},44},-10};
            case 6:return {{38,29},3,0,{15,63},{42,48},{46,75},
                {{17,47},{7,62},true},{{63,45},{66,52},true},
                {{39,113},{36,157},71},{{60,100},{53,105},45},-9};
            default:return {{42,26},7,0,{14,40},{39,42},{28,60},
                {{16,46},{7,53},true},{{56,54},{74,53},true},
                {{31,77},{18,105},8},{{63,67},{62,96},1},20};
        }
    }
    if(move.starts_with("jump_")) {
        switch(n) {
            case 1:return {{35,30},14,0,{21,63},{30,47},{19,69},
                {{4,51},{12,61}},{{53,47},{56,58}},
                {{28,87},{10,116},21},{{54,79},{51,111},-5},19};
            case 2:return {{21,23},-56,0,{-4,53},{36,29},{51,54},
                {{49,14},{60,13},true},{{64,27},{87,34},true},
                {{52,93},{37,128},83},{{60,97},{67,150},29},-32};
            case 3:return {{20,21},-114,1,{2,61},{34,10},{60,3},
                {{29,29},{31,54},true},{{46,29},{44,54},true},
                {{80,26},{63,65},73},{{92,11},{93,48},40},-96};
            case 4:return {{35,67},160,1,{3,89},{32,50},{24,30},
                {{46,38},{62,65},true},{{17,46},{24,63},true},
                {{28,10},{12,24},159},{{6,9},{14,41},152},166};
            case 5:return {{43,30},7,0,{16,37},{45,49},{40,81},
                {{22,44},{4,34},true},{{65,42},{84,33},true},
                {{36,124},{36,159},25},{{67,107},{48,124},46},4};
            default:return {{51,28},12,0,{31,51},{51,44},{42,70},
                {{24,54},{10,51},true},{{72,55},{86,50},true},
                {{48,98},{31,127},15},{{70,90},{72,123},1},17};
        }
    }
    if(move.starts_with("hit_"))return {{20,24},-22,-1,{6,59},{32,43},{52,69},
        {{16,61},{32,71},true},{{60,48},{83,53},true},
        {{54,101},{27,131},16},{{76,89},{68,97},58},-19};
    if(move.starts_with("fall_")) {
        if(n==1)return {{56,27},-28,-1,{90,18},{51,47},{45,74},
            {{28,53},{12,70},true},{{70,56},{77,76},true},
            {{26,108},{63,114},19},{{59,106},{99,133},22},11};
        return n==2?Fault{{37,38},-17,-1,{64,9},{45,53},{74,57},
             {{66,59},{65,85},true},{{14,58},{15,74},true},
             {{94,77},{112,59},43},{{94,63},{79,69},98},-78}:
                    Fault{{38,26},-8,0,{17,-3},{49,25},{76,25},
             {{66,36},{68,65},true},{{21,31},{17,51},true},
             {{99,50},{115,37},41},{{87,39},{77,41},109},-84};
    }
    if(move.starts_with("walk_")) {
        static constexpr Fault run[]{
            {{77,25},10,1,{31,39},{68,45},{62,63},
                {{94,64},{101,55}},{{49,52},{51,69}},
                {{89,79},{98,116},-11},{{49,91},{17,80},110},26},
            {{67,25},9,1,{24,34},{63,45},{56,67},
                {{82,64},{87,53}},{{47,47},{38,66}},
                {{72,100},{83,132},-8},{{44,98},{22,79},132},11},
            {{62,25},9,1,{22,43},{52,45},{47,65},
                {{46,57},{65,69}},{{41,49},{42,65}},
                {{64,83},{49,116},6},{{51,90},{18,85},127},17},
            {{57,20},11,1,{13,25},{50,37},{41,58},
                {{35,40},{42,62}},{{65,56},{73,49}},
                {{23,79},{10,98},42},{{68,64},{46,90},65},19},
            {{68,26},11,1,{26,37},{63,44},{55,63},
                {{45,51},{40,71}},{{78,64},{86,55}},
                {{47,91},{18,80},138},{{72,80},{81,114},-9},21},
            {{60,24},10,1,{16,37},{53,45},{45,66},
                {{36,47},{27,66}},{{68,64},{72,54}},
                {{39,99},{18,79},144},{{50,94},{64,132},-3},9},
            {{56,25},11,1,{17,35},{48,44},{39,64},
                {{29,67},{39,72}},{{56,62},{65,55}},
                {{40,87},{18,80},148},{{52,87},{35,115},10},18},
            {{55,20},11,1,{16,16},{48,37},{43,55},
                {{59,54},{67,45}},{{34,39},{40,56}},
                {{66,64},{45,86},75},{{22,79},{12,103},43},12}};
        return run[std::min(n,8)-1];
    }
    if(move.starts_with("spin_")) {
        switch(n) {
            case 1:return {{29,26},3,-1,{61,25},{32,43},{33,70},
                {{9,46},{28,52}},{{52,51},{62,72},true},
                {{32,101},{22,135},29},{{54,93},{65,127},12},-10};
            case 2:return {{49,28},-3,2,{16,24},{51,44},{49,69},
                {{23,55},{6,63},true},{{65,46},{72,41}},
                {{41,104},{48,127},65},{{51,105},{56,153},44},-1};
            case 3:return {{41,27},-18,1,{12,31},{46,40},{45,67},
                {{25,51},{17,62},true},{{66,34},{85,38},true},
                {{52,105},{15,104},126},{{42,114},{38,155},10},-3};
            case 4:return {{29,25},2,0,{52,9},{32,41},{32,66},
                {{9,47},{15,36}},{{48,49},{57,51},true},
                {{27,103},{25,152},8},{{42,101},{13,100},120},0};
            default:return {{44,31},8,0,{36,-7},{45,49},{39,73},
                {{17,53},{8,70},true},{{68,54},{79,71},true},
                {{42,106},{31,142},13},{{65,95},{57,128},32},14};
        }
    }
    if(move=="still")return {{31,40},-3,0,{30,98},{31,68},{31,115},
               {{15,100},{14,139},true},{{47,100},{47,138},true},
               {{20,164},{14,211},-8},{{41,162},{45,208},2},-2};
    return {{34,28},8,0,{21,68},{31,47},{25,71},
         {{10,60},{8,83}},{{51,59},{47,79}},
         {{29,103},{13,136},12},{{47,96},{52,130},1},11};
}

struct Canyon {
    Color hair=0xf3d999,tan=0xe49c62, skin=0xffd6a2,ash=0xb48c51;
    Color gold,shade,khaki,dark,light,black,edge;
    explicit Canyon(bool alt):
        gold(alt?0x68d8df:0xffcc04),shade(alt?0x2784b9:0xcf7810),
        khaki(alt?0x6482a2:0x948553),dark(alt?0x294269:0x53451e),
        light(alt?0xb9dbeb:0xd3c28c),black(alt?0x172449:0x090911),
        edge(alt?0x434f85:0x292333) {}
    void mane(Ink d,Point root,Point tip,double scale) const {
        auto v=tip-root;
        auto q=d.local(root,v).stretch({},scale,v.length()/42);
        q.cel(ash,{{-13,-1},{-16,10,-16,25},{-17,38,-13,45},{-13,34},
              {-9,43,-6,44},{-7,38},{-2,45,4,47},{2,42},{8,46,13,44},
              {10,37},{14,42},{11,36,14,24},{17,-1,9,-7}},1.12);
        q.cel(hair,{{-11,-4},{-15,4,-13,30},{-13,22,-10,19},{-11,34,-9,40},
                {-7,20,-5,19},{-2,30,1,40},{-1,25,3,13},{9,25,9,40},
                {7,17,11,6},{13,19,12,29},{18,-12,5,-10}});
        q.cel(0xffebba,{{-13,10},{-13,24,-10,37},{-11,19,-6,9}});
        q.taper(0x875526,{-7,14},{-7,42},.7,.06);
        q.taper(0x875526,{7,9},{5,38},.55,.06);
    }
    void face(Ink d,int yaw,bool hurt,bool charge) const {
        if(yaw<0) { d=d.stretch({},-1,1); yaw=1; }
        bool side=yaw==1;
        d.cel(ash,{{-14,7},{-18,-14,-2,-16},{16,-18,14,12},{12,18},
                   {7,6},{-6,9},{-13,17}},1.1);
        if(yaw==2) {
            d.cel(hair,{{-13,6},{-13,-18,4,-14},{13,-11,13,9},{9,14},
                  {8,4,6,0},{5,9,7,15},{1,16,-10,13}});
            d.cel(0xffefbf,{{-12,0},{-8,-19,7,-12},{-4,-10,-12,0}});
            return;
        }
        d.cel(tan,{{-9,-8},{9,-10},{13,0},{12,6,5,12.7},{0,13,-8,6}},1);
        d.cel(skin,{{-7,-6},{4,-14,10,-6},{13,2,10,6},{8,10,5,11.7},{0,12,-6,6}});
        auto eye=[&](Ink e) {
            e.cel(0x703818,{{-5.6,-5},{-3.5,-5.2,3,-2.3},{-1.4,-2.9,-5.6,-5}});
            e.cel(Outline,{{-6,-2.2},{3,-.3},{4.5,1.3},{0,2,-4,.9}});
            if (hurt) return;
            e.cel(0xfffdfa,{{-4,-.85},{-2,-.95,3.6,1.2},{-1.5,5.1,-4,-.85}},.62);
            e.cel(charge?0xffdd22:0x1781b8,{{-2,-.45},{2,.2},{2,3.2,.1,3},{-2.3,2.4,-2,-.45}});
            e.oval(0x122638,{.25,1.04},1.39,1.27);
            e.dot(0xfffdf9,{-.59,.62},.69);
        };
        eye(d.local({side?3.:-2.,-.4}));
        if(!side) eye(d.stretch({8.5,-.6},-.7,.87));
        if (side) {
            d.cel(skin,{{9.8,1},{14,3.6},{10.8,4.4}});
            d.stroke(Outline,.76,{{11.6,1.1},{14,3.6},{11.5,4.4}});
        } else d.taper(0xad5732,{4,4},{5.7,4.3},.6,.27);
        auto mouth=d.local({side?8.:4.,7.9});
        if(hurt) mouth.oval(0x4a1720,{},2,1.15);
        else mouth.cel(0xfff5e3,{{-2.6,.7},{-.2,-1.2,2.3,-.2},{1.9,.8}},.75,0x633018);
        // Side part and long, tapered front lock.
        d.cel(hair,{{-13,4},{-14,-16,1,-15},{10,-15,12,-6},{8,-12,2,-11},
                 {-6,-9,-6,1},{-7,13,-4,24},{-11,17,-11,4},{-13,9}},.82,0x7c522d);
        d.cel(0xfff1c6,{{-12,0},{-11,-14,2,-14},{6,-14,8,-12},
                        {-3,-14,-10,1},{-10,-3}});
        d.taper(0x805729,{-9,3},{-6.7,19},.52,.09);
        d.cel(0x966238,{{5,-11},{10,-9,11,-3},{9,-8}});
    }
    void trunk(Ink d,Point head,Point top,Point waist,double size,bool back,int turn) const {
        auto neck=top-head;
        d.taper(Outline,head,top,3.4*size,4.2*size);
        d.taper(tan,head,top,2.4*size,3.1*size);
        d.taper(black,head+neck*.76,top,3.5*size,5.8*size);
        Point axis=waist-top;
        auto q=d.local(top,axis).stretch({},size,axis.length()/25.);
        q.cel(tan,{{-8,10},{6,11},{5,18,8,26},{-9,26},{-6,19}},1.1);
        q.cel(skin,{{-5,13},{5,13},{4,19,6.8,25},{-5,25}});
        q.cel(black,{{-11,1},{-8,-2,-3,-4},{2,-5,10,-1},{14,3,9,9},
                    {7,12,7,16},{-2,18,-8,16},{-12,9,-11,1}},1.05);
        q.cel(edge,{{-10,1},{-6,-1,-3,-2},{-9,4,-6,13},{-9,9}});
        q.cel(edge,{{7,0},{13,2,9,8},{7,10,5,9},{10,5,7,0}});
        if(!back) {
            auto stamp=q.local({turn==0?2.0:turn*5.,5.6}).stretch({},turn?.85:1,1);
            stamp.dot(gold,{},5.2);
            stamp.dot(black,{},4.25);
            stamp.box(gold,-3,-2.2,6,1.85);
            stamp.box(gold,-.96,-1.1,2,4.15);
        }
    }
    void belt(Ink d,bool back) const {
        d.cel(dark,{{-11,-3},{0,-1,11,-3},{11,3},{0,6,-11,3}},.98);
        for(int s:{-1,1}) {
            auto side=d.stretch({},s,1);
            side.cel(khaki,{{5,-3},{11,-4},{12,3},{5,4}},.8);
            side.cel(light,{{5.4,-2.5},{10,-3},{11,.4},{6,1}},.54);
        }
        if(!back) {
            d.dot(Outline,{1,.6},4.7);d.dot(light,{1,.55},4.);
            d.dot(dark,{1,.55},3);d.dot(khaki,{1,.55},2.35);
            d.oval(light,{.4,-.4},1.68,1);
        }
    }
    void arm(Ink d,Point shoulder,GlovePose g,double s,bool rear) const {
        auto bend=g.elbow-shoulder;
        auto q=d.local(shoulder,bend,s);
        double len=bend.length()/s;
        q.cel(black,{{-3.8,0},{-4,-4,1,-3.8},{4,-3,3.5,2},
                     {2.4,len+2},{-2.6,len+1.4}},1);
        q.cel(edge,{{-3,0},{0,-4,2,-2},{-2,1,-2,len*.84}});
        auto e=d.local(g.elbow,g.palm-g.elbow,s);
        double b=(g.palm-g.elbow).length()/s;
        e.cel(black,{{-2.5,-1.5},{-.2,-4,2,-1.7},{4.3,b*.3,2.4,b},
                      {-2.6,b}},1.05);
        e.cel(edge,{{-2,-1},{1,-1},{-1.9,b*.7}});
        auto palm=e.local({0,b});
        double reach=std::min(11.,b*.58);
        palm.cel(khaki,{{-4.6,-reach},{0,-reach-1.4,4.6,-reach},{3.2,-3},{-3.3,-2}},1.12);
        palm.cel(rear?khaki:light,{{-3.9,-reach+.2},{.8,-reach-.4},{1,-4},{-3,-3.4}});
        palm=palm.tilt({},g.turn);
        if(g.open) {
            palm.cel(khaki,{{-3.2,-3.5},{2,-4},{4.3,-3,6,3},{3.8,4},
                       {2,.6},{1.2,7},{-1,10,-3.6,9},{-4,7,-3.2,-3.5}},1.1);
            palm.cel(rear?khaki:light,{{-2.6,-3},{1,-3.5},{-1,3,-1.7,7},{-3,8}});
            for(int j:{-2,0}) palm.taper(dark,{j+.55,3},{j-.5,8},.54,.28);
        } else {
            palm.cel(khaki,{{-4,-3},{2,-4},{5,-2,4.6,3},{3,6,-4,5},{-5,3}},1.06);
            palm.cel(rear?khaki:light,{{-3,-2},{1,-3},{3,1,2,2},{-3,3}});
            palm.cel(khaki,{{3,-3},{5,-2,5,2},{2,2},{1,-1}},.86);
            for(int j:{-2,0})palm.taper(dark,{double(j),2},{j-.2,5},.29,.4);
        }
    }
    void step(Ink d,Point hip,BootPose p,double s,bool rear,bool left=false) const {
        auto shank=p.ankle-p.knee;
        double h=shank.length()/s;
        auto shin=d.local(p.knee,shank,s);
        shin.cel(rear?tan:skin,{{-3.3,-2},{3.5,-1},{5.8,h*.29,3.5,h*.50},
                 {2,h*.81,2,h+1},{-2.7,h+1},{-5,h*.22,-3.3,-2}},1.12);
        shin.cel(rear?0xbd713e:tan,{{-2.8,-1},{0,.3},{-2.6,h*.29,-1.3,h*.88},
                  {-2.6,h*.85},{-4,h*.28,-2.8,-1}});
        auto thigh=p.knee-hip;
        h=thigh.length()/s;
        auto q=d.local(hip,thigh,s);
        q.cel(rear?tan:skin,{{-5.8,0},{6,0},{5.2,h*.73,3.1,h+1},
                 {1,h+4,-3.3,h+2},{-5.8,h*.53,-5.8,0}},1.05);
        q.cel(rear?0xc07949:tan,{{-5.3,4},{2,6},{-1.5,8,-2,h-4},
                  {-.4,h+1},{-2.7,h+.4},{-4.6,h*.45}});
        // Leave a continuous highlight from the thigh onto the shin.
        // A short inner crease replaces the dark seam across the knee.
        shin.oval(rear?tan:skin,{.28,1.6},2.6,2.8);
        q.taper(rear?0x954f2e:0xba6f3b,{-2.5,h-.8},{-.55,h+1},.43,.09);
        double cut=h*.40;
        q.cel(shade,{{-6,-3},{4,-4},{6,-2,5.6,cut},{-5.9,cut+1}},1.05);
        q.cel(gold,{{-3.8,-4},{4.9,-4},{5,cut-.3},{-3.5,cut}});
        auto foot=d.tilt(p.ankle,p.angle,s).stretch({},left?-1.:1.,1);
        foot.cel(dark,{{-5,-5},{4,-6},{6,.3,14,1},{19,1,19,10},
                 {4,12,-6,10},{-7,4}},1.2);
        foot.cel(khaki,{{-4,-7},{4,-7},{4,-2,7,1},{15,2,17,6.6},
                 {-5,6},{-5,2}},.9);
        foot.cel(rear?khaki:light,{{4.5,6},{9,-1,14,3},{16,5,16,6}});
        foot.cel(light,{{-4,-6},{-1,-6},{-1,2,2,6},{-4,5}});
        for(int v:{-4,-1,2}) foot.cel(dark,{{-.5,v+.4},{5,v-.3},{5.4,v+1.2},{0,v+2.}},.53);
        for(int j=-2;j<=15;j+=4)foot.box(Outline,j,9,1.2,2);
    }
};

inline std::shared_ptr<MemberData> terra(const MemberData& base,bool alt,Key move,int id) {
    auto p=fault(move);
    Canyon c(alt);
    bool still=move=="still", back=p.yaw==2;
    bool hit=move.starts_with("hit_")||move.starts_with("fall_");
    double size=still?1.68:1;
    Cel work(base,{});
    Ink d=work.draw;
    c.mane(d,p.face,p.hair,size);
    Point across=(p.waist-p.collar).unit().side()*(p.yaw==1?6.4:9.)*size;
    c.arm(d,p.collar+across,p.farArm,size,true);
    auto belt=d.tilt(p.waist,p.belt,size);
    const double nearSide=p.leg.knee.x<p.farLeg.knee.x?-1.:1.;
    Point gap=(p.waist-p.collar).unit().side()*(nearSide*4.6*size);
    Point axis=(p.waist-p.collar).unit()*(6*size);
    c.step(d,p.waist+axis-gap,p.farLeg,size,true);
    belt.cel(c.shade,{{-9,.5},{8,0},{12,10,4,14},{-3,16,-10,11}},1);
    belt.cel(c.gold,{{-6,.5},{7,.1},{11,10,4,13},{-4,11}});
    c.step(d,p.waist+axis+gap,p.leg,size,false,still);
    c.trunk(d,p.face,p.collar,p.waist,size,back,p.yaw);
    c.belt(belt,back);
    c.arm(d,p.collar-across,p.arm,size,false);
    c.face(d.tilt(p.face,p.nod,size),p.yaw,hit,move.starts_with("spin_"));
    return work.finish(id,base.number);
}
} // namespace bb::versus::cels
