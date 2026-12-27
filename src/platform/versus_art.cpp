#include "versus_art.hpp"
#include "versus_fight.hpp"
#include "pixel_font.hpp"
#include <string_view>

namespace bb::versus {
namespace {
// Joint coordinates are relative to the live stage registration, in pixels.
// Each pair is an elbow and fist or a knee and ankle. The two blades of a
// guard, the contact frame and recovery use different silhouettes.
struct Chain { Point bend, end; };
struct Pose {
    Point head, chest, hip;
    Chain backArm, arm, backLeg, leg;
    double lean=0, backToe=0, toe=0;
    int sweep=0;
};
using Key = std::string_view;
constexpr Pose readyX{{-2,-126},{-10,-100},{-8,-73},
    {{8,-81},{31,-83}},{{-11,-81},{13,-94}},{{18,-42},{6,-8}},{{-5,-36},{-15,-4}},9,0,0,-8};

int phase(Key name) {
    size_t start=name.rfind('_');
    if (start==Key::npos) return 1;
    int index=0;
    for (char c : name.substr(start+1)) {
        if (c<'0' || c>'9') break;
        index=index*10+c-'0';
    }
    return std::clamp(index,1,9);
}

Pose run(int n,int id) {
    // Passing foot rises behind the body, then the heel comes forward to
    // take the weight. Swap the near and far limbs for the second stride.
    bool six=id==RedX;
    int half=six?3:4;
    bool swap=n>half;
    int k=(n-1)%half;
    bool heavy=id==Slade;
    Pose p;
    if (k==0) p={{31,-119},{13,-98},{-4,-69},
        {{-14,-92},{-21,-72}},{{30,-75},{44,-92}},
        {{-28,-43},{-60,-55}},{{26,-47},{38,-13}},19,58,-12,-66};
    else if (k==1) p={{30,-112},{12,-94},{-6,-64},
        {{-19,-84},{-32,-67}},{{27,-71},{44,-86}},
        {{-30,-33},{-51,-40}},{{19,-39},{5,-5}},22,53,2,-58};
    else if (k==2) p={{29,-119},{11,-99},{-3,-70},
        {{-12,-73},{4,-58}},{{15,-74},{35,-76}},
        {{10,-45},{-28,-47}},{{0,-43},{-22,-5}},21,65,10,-51};
    else p={{27,-126},{12,-104},{-1,-72},
        {{30,-80},{38,-96}},{{-12,-83},{-29,-69}},
        {{32,-60},{11,-24}},{{-14,-36},{-46,-15}},19,27,38,-58};
    if (swap) {
        std::swap(p.backLeg,p.leg);
        std::swap(p.backToe,p.toe);
        std::swap(p.backArm,p.arm);
    }
    if (heavy) {
        p.head.y-=22; p.head.x-=17; p.chest=p.chest+Point{-11,-16}; p.hip.y-=10;
        p.backArm.bend.y-=14; p.backArm.end.y-=18;
        p.arm.bend.y-=14; p.arm.end.y-=18;
        p.leg.bend.y-=6; p.backLeg.bend.y-=6;
    }
    return p;
}

Pose reaction(int n,bool down) {
    if (down) return {{-45,1},{-23,6},{5,5},{{-7,-10},{11,-5}},{{-18,11},{7,11}},
        {{32,-9},{61,-4}},{{32,5},{63,10}},-82,-65,-42};
    if (n==1) return {{-30,-127},{-12,-103},{3,-75},{{17,-103},{32,-87}},
        {{-25,-84},{-35,-62}},{{27,-43},{11,-7}},{{-9,-45},{-16,-4}},-25,0,2,-6};
    return {{-34,-91},{-15,-72},{12,-60},{{10,-79},{33,-84}},
        {{-27,-49},{-7,-39}},{{25,-86},{56,-74}},{{43,-51},{64,-34}},-49,-30,6,-15};
}

Pose xPose(Key move) {
    if (move.starts_with("walk_")) return run(phase(move),RedX);
    if (move.starts_with("fall_")) return reaction(2,phase(move)==2);
    if (move=="hit_01") return reaction(1,false);
    if (move=="standup_01" || move=="softlanding_01" || move=="throw_01")
        return {{12,-105},{0,-83},{-10,-55},{{14,-66},{26,-49}},{{-19,-62},{-1,-46}},
            {{19,-42},{9,-8}},{{-6,-27},{-21,-4}},10,0,13,-6};
    if (move=="jump_01" || move=="jump_05")
        return {{19,-72},{1,-58},{-16,-35},{{23,-51},{47,-43}},{{-25,-45},{-45,-25}},
            {{21,-33},{6,-9}},{{10,-25},{-16,-4}},18,3,17,-14};
    if (move=="jump_02")
        return {{1,-147},{0,-119},{-4,-83},{{13,-92},{21,-72}},{{-20,-97},{-18,-74}},
            {{12,-53},{10,-16}},{{-6,-47},{-8,-8}},-4,35,39,2};
    if (move=="jump_03" || move=="jump_04")
        return {{13,-130},{2,-105},{-6,-73},{{31,-103},{57,-106}},{{-30,-111},{-27,-136}},
            {{26,-77},{4,-52}},{{-2,-43},{-21,-24}},14,39,49,-30};
    if (move=="kick_01") return {{-18,-141},{-11,-114},{-1,-83},
        {{18,-104},{26,-118}},{{-23,-87},{-2,-92}},{{26,-69},{6,-45}},{{3,-46},{-9,-6}},-7,40,5,-20};
    if (move=="kick_02") return {{-14,-107},{-8,-84},{-3,-61},
        {{17,-84},{36,-89}},{{-24,-67},{-4,-80}},{{26,-81},{3,-63}},{{19,-48},{-9,-35}},2,32,40,-37};
    if (move=="kick_03" || move.starts_with("flyingkick_"))
        return {{-35,-105},{-23,-82},{2,-66},{{2,-85},{16,-80}},{{-57,-81},{-75,-95}},
            {{23,-48},{43,-45}},{{38,-64},{74,-60}},-17,19,-52,-47};
    if (move=="kick_04") return {{-34,-105},{-21,-82},{-7,-60},
        {{5,-83},{17,-85}},{{-48,-85},{-70,-76}},
        {{21,-85},{39,-62}},{{9,-34},{-7,-17}},-8,17,44,-40};
    if (move=="throw_02" || move.ends_with("throw_03") || move=="throw_08")
        return {{20,-60},{3,-43},{-16,-27},{{18,-34},{34,-49}},{{-22,-60},{-6,-66}},
            {{12,-30},{26,-6}},{{9,-18},{-34,-5}},17,-5,27,-16};
    if (move.ends_with("throw_04") || move.ends_with("throw_05") || move.ends_with("throw_06"))
        return {{14,-84},{0,-65},{-7,-33},{{19,-52},{28,-34}},{{-25,-78},{-6,-101}},
            {{17,-36},{21,-7}},{{12,-25},{-25,-5}},12,-5,30,-26};
    if (move.ends_with("throw_07") || move=="throw_09")
        return {{23,-69},{7,-52},{-15,-32},{{28,-48},{44,-58}},{{-19,-55},{-9,-31}},
            {{13,-31},{23,-7}},{{8,-22},{-27,-7}},26,2,36,-18};
    if (move=="punch_01") return {{8,-135},{-3,-107},{-10,-76},
        {{10,-84},{31,-94}},{{-16,-91},{-9,-111}},{{21,-46},{10,-9}},{{-5,-36},{-15,-4}},-4,0,-4,-19};
    if (move=="punch_02") return {{16,-120},{3,-98},{-7,-72},
        {{19,-79},{39,-85}},{{-20,-89},{-5,-83}},{{21,-43},{9,-9}},{{-6,-38},{-18,-5}},12,0,7,-24};
    if (move=="punch_03") return {{32,-118},{20,-100},{2,-75},
        {{2,-112},{-9,-104}},{{49,-94},{76,-96}},{{29,-43},{13,-9}},{{-6,-37},{-25,-6}},15,0,17,-48};
    if (move=="punch_04") return {{19,-115},{7,-94},{-6,-69},
        {{11,-80},{28,-91}},{{-5,-78},{18,-81}},{{21,-41},{9,-9}},{{-6,-35},{-18,-5}},13,0,3,-36};
    return readyX;
}

Pose starPose(Key move) {
    int k=phase(move);
    if (move.starts_with("hit_")) return reaction(k,k==3);
    if (move=="fall_01") return {{1,-138},{-5,-109},{-2,-78},
        {{14,-91},{20,-73}},{{-14,-87},{5,-99}},{{21,-72},{9,-50}},{{-6,-55},{-24,-66}},4,48,64};
    if (move=="fall_02" || move.starts_with("float_"))
        return {{5,-137},{0,-111},{-5,-80},{{16,-91},{26,-117}},{{-18,-87},{-20,-69}},
            {{10,-45},{15,-12}},{{-4,-45},{-9,-9}},9,50,58};
    if (move=="punch_01") return {{0,-139},{-9,-111},{-7,-83},
        {{14,-90},{25,-114}},{{-28,-99},{-40,-117}},{{21,-56},{26,-18}},{{-12,-50},{-40,-15}},9,0,41};
    if (move=="punch_02") return {{15,-141},{3,-112},{-11,-81},
        {{11,-86},{22,-102}},{{24,-105},{51,-106}},{{14,-56},{13,-18}},{{-26,-51},{-46,-22}},6,8,54};
    if (move=="punch_03") return {{10,-135},{3,-109},{-4,-80},
        {{12,-86},{19,-106}},{{-9,-83},{11,-93}},{{14,-47},{-11,-18}},{{-6,-44},{5,-11}},3,48,31};
    if (move=="kick_02") return {{8,-143},{0,-113},{-6,-83},
        {{16,-94},{26,-110}},{{-21,-87},{-17,-64}},{{-6,-45},{-13,-10}},{{28,-111},{52,-142}},8,40,-87};
    if (move=="kick_01" || move=="kick_03")
        return {{6,-137},{-3,-109},{-4,-76},{{15,-91},{16,-111}},{{-13,-86},{-4,-65}},
            {{-5,-41},{-10,-8}},{{23,-85},{6,-56}},4,40,55};
    if (move=="flyingkick_02")
        return {{-34,-99},{-18,-77},{10,-61},{{11,-98},{35,-108}},{{-46,-78},{-71,-82}},
            {{18,-41},{47,-40}},{{44,-58},{71,-39}},-28,24,-50};
    if (move=="flyingkick_01")
        return {{-8,-98},{-4,-77},{4,-51},{{21,-78},{38,-68}},{{-23,-85},{-36,-71}},
            {{31,-67},{39,-43}},{{-19,-40},{-28,-17}},-23,19,64};
    if (move.starts_with("flyingknee_")) {
        Pose p{{23,-128},{5,-105},{-6,-77},{{19,-80},{30,-89}},{{-21,-82},{-17,-65}},
            {{28,-83},{-6,-65}},{{-14,-43},{-36,-14}},19,64,59};
        if (k==1) {
            p.leg={{-13,-42},{-25,-12}}; p.backLeg={{16,-58},{-8,-39}};
        } else if (k==3) p.leg={{-21,-48},{-43,-14}};
        return p;
    }
    return {{2,-143},{0,-114},{-4,-84},{{15,-89},{18,-65}},{{-14,-90},{-16,-67}},
        {{11,-46},{13,-14}},{{-4,-47},{-9,-12}},3,54,56};
}

Pose stonePose(Key move) {
    int k=phase(move);
    if (move.starts_with("walk_")) return run(k,Terra);
    if (move=="hit_01" || move=="fall_01") return reaction(1,false);
    if (move=="fall_03") return {{-37,-12},{-17,-10},{11,-16},
         {{-9,7},{-32,10}},{{-32,8},{-14,10}},{{24,2},{49,-23}},{{33,6},{54,-4}},-94,34,20};
    if (move=="fall_02") return {{-28,-42},{-20,-30},{4,-29},
         {{-42,-27},{-52,-10}},{{-13,-9},{-34,-3}},{{8,-6},{41,-16}},{{30,-14},{49,-26}},-56,18,22};
    if (move=="jump_02") return {{-8,-104},{-7,-77},{-3,-47},
         {{10,-56},{19,-29}},{{-16,-52},{-21,-27}},{{14,-27},{27,-2}},{{-10,-22},{-3,-4}},-27,2,11};
    if (move=="jump_03") return {{-35,-73},{-11,-92},{13,-95},
         {{9,-106},{7,-79}},{{-12,-65},{-5,-53}},{{30,-110},{38,-78}},{{1,-68},{24,-52}},-105,19,12};
    if (move=="jump_04") return {{-6,-72},{-5,-96},{0,-124},
         {{9,-104},{25,-85}},{{-22,-95},{-25,-75}},{{6,-156},{-17,-143}},{{18,-141},{8,-115}},171,-65,-8};
    if (move=="jump_05" || move=="jump_06" || move.starts_with("spin_")) {
        bool open=k%2!=0;
        Pose p{{3,-142},{-1,-116},{-5,-85},{{21,-112},{38,-128}},{{-26,-115},{-36,-133}},
            {{14,-56},{1,-25}},{{-3,-43},{-7,-7}},6,43,46};
        if (open) {
            p.arm={{-26,-98},{-42,-84}}; p.backArm={{16,-102},{32,-86}};
            p.backLeg={{21,-82},{11,-57}};
        }
        if (move.starts_with("spin_") && k==3) {
            p.arm={{-24,-113},{-43,-126}}; p.backArm={{24,-107},{41,-101}};
            p.lean=-9;
        }
        return p;
    }
    if (move=="punch_01" || move=="punch_03")
        return {{-13,-112},{-14,-86},{-3,-57},{{7,-66},{14,-84}},{{-39,-79},{-54,-64}},
         {{21,-35},{29,-8}},{{-13,-28},{-27,-7}},-7,6,18};
    if (move=="punch_02")
        return {{15,-95},{0,-77},{-12,-54},{{-26,-56},{-38,-44}},{{23,-85},{48,-88}},
         {{17,-35},{22,-8}},{{-25,-33},{-49,-7}},17,0,30};
    if (move=="kick_04")
        return {{-36,-117},{-20,-99},{-3,-74},{{9,-101},{29,-90}},{{-28,-73},{-38,-57}},
         {{-4,-45},{-6,-21}},{{35,-82},{83,-85}},-21,57,-54};
    if (move=="kick_03" || move=="kick_05")
        return {{-24,-119},{-16,-92},{-6,-72},{{7,-102},{28,-104}},{{-35,-81},{-52,-65}},
         {{20,-83},{2,-58}},{{11,-54},{-17,-44}},-10,33,52};
    if (move=="kick_02" || move=="kick_06")
        return {{-13,-144},{-10,-117},{-5,-88},{{14,-120},{26,-131}},{{-31,-111},{-43,-124}},
         {{7,-48},{14,-8}},{{-6,-49},{-19,-8}},0,22,26};
    if (move=="kick_01" || move=="kick_07" || move=="jump_01")
        return {{1,-97},{1,-72},{-11,-47},{{21,-56},{29,-68}},{{-20,-58},{3,-67}},
         {{16,-38},{16,-8}},{{11,-31},{-17,-5}},11,0,12};
    return {{3,-124},{-3,-97},{-8,-68},{{18,-82},{29,-93}},{{-17,-77},{5,-86}},
        {{16,-42},{18,-7}},{{-13,-38},{-17,-5}},9,0,3};
}

Pose sladePose(Key move) {
    int k=phase(move);
    if (move.starts_with("run_")) return run(k,Slade);
    if (move.starts_with("hit_")) {
        auto p=reaction(k,k==3);
        if (k==1) {p.head.y-=16; p.chest.y-=13;}
        return p;
    }
    if (move.starts_with("crouch"))
        return {{-8,-109},{-12,-79},{-3,-45},{{25,-72},{35,-89}},{{-34,-56},{-23,-29}},
            {{34,-43},{36,-9}},{{-30,-34},{-28,-8}},-4,0,0};
    if (move.starts_with("knee"))
        return k==1?Pose{{-5,-127},{-12,-100},{-9,-70},{{20,-106},{45,-114}},{{-44,-83},{-15,-108}},
               {{24,-45},{46,-12}},{{-31,-45},{-64,-12}},11,0,26}:
             Pose{{13,-149},{-4,-127},{-10,-86},{{19,-119},{27,-144}},{{-36,-144},{-24,-171}},
               {{27,-88},{0,-62}},{{-12,-50},{-24,-12}},12,51,26};
    if (move.starts_with("jump"))
        return k==1?Pose{{3,-156},{0,-125},{-4,-86},{{24,-154},{28,-186}},{{-27,-152},{-33,-187}},
               {{9,-50},{13,-14}},{{-10,-45},{-21,-13}},-4,44,49}:
             Pose{{13,-144},{0,-116},{-4,-80},{{25,-111},{48,-126}},{{-26,-128},{-40,-149}},
               {{28,-99},{8,-75}},{{8,-57},{-12,-41}},8,44,38};
    if (move.starts_with("punch_")) {
        if (k==1) return {{-8,-146},{-20,-118},{-8,-80},{{24,-126},{47,-107}},{{-45,-89},{-65,-112}},
            {{23,-41},{18,-7}},{{-15,-44},{-26,-7}},-9,0,2};
        if (k==2 || k==3) return {{36,-133},{18,-110},{-4,-80},
            {{3,-92},{23,-76}},{{51,-97},{k==2?105.:84.,-96}},
            {{34,-52},{13,-10}},{{-13,-42},{-31,-8}},12,0,22};
        return {{25,-121},{11,-101},{-3,-73},{{33,-78},{47,-109}},{{-7,-72},{25,-86}},
            {{23,-43},{16,-8}},{{-13,-34},{-26,-9}},10,0,5};
    }
    if (move.starts_with("cannon_"))
        return {{9,-129},{3,-106},{-1,-76},{{26,-89},{51,-95}},{{21,-101},{k==3?73.:41.,-103}},
            {{23,-46},{16,-8}},{{-23,-42},{-29,-8}},7,0,0};
    return {{7,-143},{0,-115},{-4,-77},{{23,-87},{36,-113}},{{-19,-84},{9,-108}},
            {{22,-47},{22,-9}},{{-18,-40},{-28,-6}},3,3,6};
}

struct Style {
    int id;
    bool alt;
    Color base, shade, light, metal, silver, shadow, accent;
};
Style style(int id, bool alt) {
    if (id==Blackfire)
        return {id,alt,alt?0x582549u:0x1e123au,0x0c0a1e,alt?0xb55b90u:0x584497u,
                alt?0xe7becfu:0xb6b0dc,0xf8efff,alt?0x955775u:0x7365a3u,alt?0xff6388u:0x8825e1u};
    if (id==Terra)
        return {id,alt,0x151523,0x080915,0x383847,alt?0x827688u:0x998b62u,alt?0xe8cfbdu:0xdbc68du,
                alt?0x463d5eu:0x524b33u,alt?0xf08733u:0xffcc0fu};
    if (id==Slade)
        return {id,alt,alt?0x281925u:0x10141bu,0x060910,alt?0x763747u:0x394553u,
                alt?0x9a666au:0x737f8bu,alt?0xf7b689u:0xb8c3cau,alt?0x483145u:0x3a4856u,0xee791e};
    if (alt) return {id,true,0x18304a,0x10192f,0x3c6184,0x94b7c6,0xddfeff,0x587790,0x42f2fb};
    return {id,false,0x10101a,0x06060c,0x343a4b,0x8796b2,0xc9d7ee,0x43506a,0xe21839};
}

void cross(Ink d,Color color,double w=1) {
    d.poly(color,{{-10*w,-6},{0, -1.3},{10*w,-7},{2.5*w,0},{9*w,5.2},
                  {0,1.5},{-13*w,8},{-2.1*w,.1}});
}

void maskX(Ink d,const Style& s) {
    d.shape(s.light,{{-13,-2},{-12,-9},{-7,-15},{-1,-17},{6,-16},{12,-12},{15,-6},
                     {15,2},{12,8},{8,13},{1,12},{-8,6}},1.8);
    d.shape(0xe9eef6,{{-11,-5},{-9,-10},{-5,-14},{.5,-15.8},{7,-14.5},{11.5,-11},
        {14,-6},{14,.6},{11,5},{10,11},{4,14},{-2,13},{-5,11},{-7,6},{-10,3},{-11,0}},1);
    d.poly(0xfefefe,{{-7,-7},{-3,-13},{2,-15},{8,-13},{12,-8},{12,-2},{10,4},
        {9,10},{4,12},{-2,10},{-3,5},{-6,2}});
    d.poly(0xa5b5ca,{{-11,-3},{-7,3},{-4,4},{-2,10},{4,13},{-2,12},{-5,10},{-7,5},{-10,2}});
    d.poly(Outline,{{-9,-1},{-4,-.7},{2,2},{4,5},{-1,4.8},{-5,3}});
    d.poly(0xfefefe,{{-6.2,.4},{-3.4,1.3},{1.6,3.6},{-1.3,3.35},{-4.6,2.1}});
    d.poly(Outline,{{6.2,4.8},{8,1.4},{12.1,-1.5},{14,-1.9},{12.4,2.1},{9,4.2}});
    d.poly(0xfefefe,{{7.8,3.45},{9.5,1.4},{12.7,-.4},{11.3,1.85}});
    d.poly(s.accent,{{-5.5,-13},{2,-8.7},{8.6,-14},{4.5,-6.8},{8.7,-2},
                     {2,-4.9},{-4.1,.8},{.1,-6.8}});
    d.stroke(Outline,1.15,{{-6,7},{-4.2,10.5},{-.7,12.8},{4,14},{8.5,12.5},{11,9}});
    for (int i=0;i<4;++i) {
        double x=-1.6+i*3.1;
        d.taper(Outline,{x,7.3},{x+.45,13.2-std::abs(x-4)*.21},.51,.85);
    }
    d.stroke(s.silver,.6,{{-12,-6},{-9,-12},{-5,-15}});
}

void maskSlade(Ink d,const Style& s) {
    d.shape(s.base,{{-13,-6},{-9,-13},{-3,-16},{5,-16},{11,-13},{15,-7},
        {15,5},{10,13},{4,16},{-2,15},{-10,9},{-13,2}},1.8);
    d.poly(s.light,{{-12,-6},{-9,-11},{-5,-13},{0,-14},{-5,-9},{-9,3},{-8,8},{-12,1}});
    d.shape(s.accent,{{3,-15.7},{9,-14},{13,-10},{15,-5},{15,4},{10,13},{5,15.7},
        {4,8},{3,0},{1,-5}},.8);
    d.poly(0xffb063,{{3,-13},{8,-13},{12,-10},{9,-9},{8,-3},{11,0},{9,10},
        {6,14},{5,4},{6,-4},{2,-8}});
    d.poly(0xc14b0f,{{13,-8},{14,0},{12,7},{10,10},{11,0}});
    d.poly(Outline,{{3,-.4},{7,-4},{15,-6},{13,-1},{10,2},{6,2}});
    d.poly(0xfffffb,{{6,.3},{9,-2.2},{13,-3.1},{10,.4},{7.5,1}});
    d.poly(0xffd092,{{4,-3},{7,-6},{12,-6.5},{8,-5}});
    d.stroke(Outline,1.1,{{6.5,7.2},{6.8,12}});
    d.stroke(Outline,1.1,{{8.9,6.5},{9,10.8}});
    d.stroke(s.silver,.7,{{-12,-7},{-9,-12},{-4,-15},{1,-16}});
}

void hair(Ink d,const Style& s,int sweep,bool falling) {
    bool blonde=s.id==Terra;
    Color main=blonde?0xe3be75:0x0c091a, shade=blonde?0x99724e:0x030412;
    double n=std::clamp(double(-sweep)*.8,0.,52.);
    double h=falling?20:blonde?51:65;
    d.shape(main,{{-13,-5},{-9,-14},{3,-16},{11,-11},{15,-4},
        {14-n*.12,19},{13-n*.26,h-4},{4-n*.50,h-10},{4-n*.7,h+1},
        {-4-n*.6,h-3},{-3-n,h+5},{-19-n,h-2},{-17-n*.65,h-17},{-22-n,h-6},
        {-18-n*.63,16},{-15-n*.21,8}},1.45);
    d.poly(shade,{{-11,-1},{7,-2},{11-n*.12,26},{11-n*.26,h-8},
        {0-n*.53,h-17},{-5-n*.95,h+2},{-11-n,h-4},{-5-n*.7,h-22},
        {-16-n*.66,h-10},{-9-n*.32,14}});
    d.poly(blonde?0xffecae:0x463483,{{-14,4},{-13-n*.43,h*.54},{-17-n*.8,h-6},
        {-18-n*.48,h*.52},{-17-n*.35,14}});
    if (!blonde) d.poly(0x65529c,{{-15-n*.5,20},{-10-n*.41,16},{-12-n*.42,22},
        {-7-n*.48,20},{-15-n*.58,26}});
}

void face(Ink d,const Style& s) {
    bool terra=s.id==Terra;
    Color skin=terra?0xffd6b1:0xe78f52, shade=terra?0xd88657:0xaa4b2c;
    Color hairColor=terra?0xffe4a1:0x100e20, glint=terra?0xfff6c8:0x503983;
    d.shape(skin,{{-11,-4},{-8,-12},{2,-15},{11,-10},{14,-3},{13,6},
        {7,14},{3,15},{-6,10},{-10,4}},1.25);
    d.poly(shade,{{-10,-5},{-4,-8},{10,-8},{10,-5},{-5,-3},{-4,7},
        {3,13},{8,12},{3,14.4},{-7,9}});
    d.shape(skin,{{-8,0},{-12,-1},{-13,2},{-10,7},{-8,6}},.85);
    d.poly(shade,{{6,4},{8,6},{5,6.4}});
    for (int i=0;i<2;++i) {
        auto e=d.local(i?Point{10,1}:Point{-.2,1},{0,1},1,i?-.64:1.);
        e.poly(0xfffefb,{{-5,-1},{.5,-.5},{4,1},{2,3.4},{-1,4},{-4,2.4}});
        e.oval(Outline,{.3,1.25},2.55,2.65);
        e.oval(terra?0x398ac6:0x6b47af,{.7,1.35},2.1,2);
        e.oval(Outline,{.8,.8},1.23,1.4);
        e.dot(0xffffff,{-.2,.55},.69);
        e.poly(Outline,{{-6.5,-3.6},{.5,-1.5},{4.8,1},{-.6,.15},{-4.3,-.05},
            {-2.4,2.7},{-5.3,.1},{-6.9,-.3},{-5.5,-1}});
        e.stroke(Outline,.75,{{-3.6,2.6},{-1.1,4},{1.1,4},{3,3}});
        e.taper(Outline,{-5.1,-4.1},{4.2,-.8},.38,1.05);
    }
    d.stroke(0x562b32,.95,{{2,10},{5.7,9.1},{8,9.5}});
    d.shape(hairColor,{{-14,8},{-15,-3},{-11,-13},{-6,-17},{3,-18},{11,-15},{15,-9},
        {15,4},{13,-5},{10,-9},{6,-7},{4,-5},{1,-8},{-4,-7},{-7,0},{-8,8},
        {-11,15},{-11,3}},1.05);
    if (terra) {
        d.poly(0xe8ba6a,{{-15,-3},{-10,-13},{-6,-15},{-9,-7},{-10,5},{-12,11},{-12,-3}});
        d.poly(glint,{{-11,-6},{-7,-13},{0,-16},{9,-14},{4,-13},{-3,-11}});
        d.shape(hairColor,{{1,-9},{-6,-1},{-7,9},{-12,23},{-10,7},{-9,-4},{-4,-12}},.65);
        d.poly(glint,{{-8,-2},{-4,-9},{-6,-2},{-8,4}});
    } else {
        d.poly(glint,{{-13,-6},{-10,-12},{-4,-14},{-8,-10},{-4,-11},{-9,-7}});
        d.poly(glint,{{1,-13},{8,-14},{12,-10},{8,-11},{7,-10}});
        d.poly(0x080512,{{1,-12},{5,-5},{9,-11},{6,-5},{4,-3},{-4,-9}});
        d.shape(0x141029,{{-11,-5},{-8,-2},{-7,4},{-9,11},{-13,14},{-11,7}},.7);
        d.poly(0x7050a2,{{-11,5},{-8,3},{-9,7},{-11,8}});
    }
}

void head(Ink d,const Style& s) {
    switch (s.id) {
        case RedX: maskX(d,s); break;
        case Slade: maskSlade(d,s); break;
        default: face(d,s); break;
    }
}

void cape(Ink d,const Style& s,const Pose& p) {
    Point a=p.chest,h=p.hip;
    double k=p.sweep;
    if (h.y>0) {
        d.shape(s.shade,{{-63,12},{-57,3},{-18,-2},{4,7},{31,10},{8,13},{-26,12}});
        return;
    }
    double floor=std::min(-7.,h.y+72+k*.20);
    double edge=h.x-25+k;
    d.shape(s.shade,{{a.x+6,a.y-5},{a.x-11,a.y-5},{h.x-18+k*.6,h.y-8},
      {edge,h.y+19},{edge-3,floor},{edge+5,floor-14},{edge+13,floor-7},{edge+23,floor-13},
      {h.x+4,floor-5},{h.x+14,floor-15},{h.x+20,floor},{h.x+15,h.y+7}},1.4);
    d.poly(s.light,{{a.x-6,a.y+5},{edge+9,h.y+20},{edge+4,floor-17},{edge+13,floor-9},
      {edge+22,floor-15},{h.x+5,floor-7},{h.x+14,floor-20},{h.x+10,h.y}});
    d.poly(0x475564,{{a.x-6,a.y+8},{edge+20,floor-18},{h.x+1,floor-12},{h.x,h.y}});
    d.stroke(0x66738c,.8,{{a.x-11,a.y-4},{h.x-18+k*.6,h.y-8},{edge,h.y+19},{edge-2,floor-3}});
}

void limb(Ink d,Point a,Point b,double start,double end,Color color,Color light) {
    d.taper(Outline,a,b,start+1.2,end+1.15);
    d.dot(Outline,b,end+1.15);
    d.dot(Outline,a,start+1.2);
    d.taper(color,a,b,start,end);
    d.dot(color,a,start);
    d.dot(color,b,end);
    auto e=(b-a).unit().side();
    d.poly(light,{a+e*(start*.96),mix(a,b,.6)+e*end,b+e*(end*.93),
                    mix(a,b,.50)+e*(end*.60),a+e*(start*.42)});
}

void bootX(Ink d,const Style& s,Point heel,double tilt,bool far) {
    auto a=d.tilt(heel,tilt);
    a.shape(s.shadow,{{-5,-5},{4,-5},{7,-1},{15,1},{18,5},{17,7},{6,8.5},{-6,6},{-6,0}},1.3);
    a.shape(far?s.shade:s.base,{{-4,-6},{4,-7},{7,-1},{14,1},{16.8,4.5},{6,6},{-5,4}},.7);
    a.poly(s.light,{{4,-4},{8,.3},{15,2.3},{16,3.8},{9,2.5}});
    a.stroke(s.silver,.75,{{0,6},{8,7},{16,6}});
}
void leg(Ink d,const Style& s,Point hip,Chain joint,double angle,bool far) {
    auto [k,a]=joint;
    limb(d,hip,k,7.5,4.7,far?s.shade:s.base,s.light);
    limb(d,k,a,5.2,4.3,far?s.shade:s.base,s.light);
    Ink shin=d.local(k,a-k);
    double l=(a-k).length();
    shin.poly(far?s.base:s.shade,{{-4,0},{0,5},{2,l-4},{-4,l-1},{-5,7}});
    shin.stroke(0x60667b,.85,{{4,2},{4,l-6},{5,l-3}});
    bootX(d,s,a,angle,far);
}

void bodyX(Ink d,const Style& s,const Pose& p) {
    Point axis=p.hip-p.chest;
    double l=axis.length();
    auto a=d.local(p.chest,axis);
    a.shape(s.base,{{-16,-5},{-6,-11},{5,-11},{16,-5},{12,9},{8,l-5},
        {11,l+4},{4,l+10},{-7,l+9},{-11,l+3},{-9,l-4},{-14,10}},1.5);
    a.poly(s.shade,{{-13,0},{-8,9},{6,8},{3,14},{6,l},{-8,l+5},{-9,l-7}});
    a.stroke(s.light,1,{{-16,-4},{-5,-10},{1,-6},{15,-2}});
    a.stroke(0x566074,.8,{{-15,-3},{-3,0},{4,-7},{14,-5}});
    a.stroke(s.light,.8,{{-10,6},{-6,10},{-3,10}});
    a.stroke(s.light,.9,{{10,6},{6,10},{2,10}});
    cross(a.tilt({1,2},-5,.9),s.accent);
    a.shape(s.metal,{{-12,l-5},{1,l-3},{11,l-5},{11,l+1},{2,l+4},{-12,l+1}},1.1);
    a.poly(s.silver,{{-11,l-4.4},{3,l-2.6},{10,l-4},{10,l-3},{3,l-1.7},{-11,l-3}});
    for (int i : {-7,-2,4,8}) a.stroke(s.shadow,.85,{{double(i),l-3.6},{i+.2,l+1.55}});
}

void armX(Ink d,const Style& s,Point shoulder,Chain joint,bool far) {
    auto [e,h]=joint;
    limb(d,shoulder,e,6.4,3.8,far?s.shade:s.base,s.light);
    auto a=d.local(e,h-e);
    double l=(h-e).length();
    a.shape(far?s.shadow:s.metal,{{-4,-2},{1,0},{4.8,-1.5},{5.5,5.4},{3.6,l-1},
        {-3.6,l+1},{-6,5}},1.15);
    a.poly(far?s.metal:s.silver,{{1,2},{3.8,1},{4.2,5},{2.5,l-3},{1,l-4}});
    a.stroke(s.shadow,.8,{{-5,5},{-1,6},{1,5},{4.7,5}});
    a.shape(far?s.metal:s.silver,{{-4,l-2},{-4.8,l+1},{-2.6,l+5},{3,l+5},{5,l+1},{3,l-3}},1);
    a.stroke(s.shadow,.75,{{-3,l+.5},{-2,l+1.7},{3,l+1.7}});
    cross(a.tilt({-.3,l-7},8,.38),0xef1f40,.74);
}

void platedLeg(Ink d,const Style& s,Point hip,Chain joint,double angle,bool far) {
    auto [k,a]=joint;
    bool big=s.id==Slade, rock=s.id==Terra;
    double thigh=big?9.:6.5, ankle=big?5.9:4.3;
    Color dark=far?s.shadow:s.metal, light=far?s.metal:s.silver;
    Color upper=rock?(far?0xe5a379:0xffd7aa):big?s.base:dark;
    Color lower=big?s.base:rock?(far?0xb47255:0xf0b985):s.shade;
    limb(d,hip,k,thigh,ankle,upper,rock?0xffe2bc:big?s.light:light);
    if (!big) {
        Point hem=mix(hip,k,rock?.36:.25);
        limb(d,hip,hem,thigh+.5,thigh-.2,rock?s.accent:s.shade,rock?0xffef76:s.light);
    }
    limb(d,k,a,ankle+.4,ankle-.2,lower,rock?0xffd6a5:s.light);
    Ink shin=d.local(k,a-k);
    double l=(a-k).length(), w=ankle+1;
    if (rock || big) {
        double top=big?5:l*.45;
        shin.shape(dark,{{-w,top-2},{w,top-3},{w+.3,top+3},{w-1,l+1},{-w+1,l+1},{-w-.7,top+4}});
        shin.poly(light,{{-w+.4,top},{-2,top},{.3,l-1},{-w+2,l}});
        for (int n=0;n<3;++n) {
            double y=top+3+(l-top-3)*n/3;
            shin.stroke(Outline,.8,{{-w+.6,y},{1,y+.7},{w-.5,y-1.1}});
            if (rock) shin.box(s.shadow,-w,y-2.7,w*2,2.6);
        }
    }
    if (big) {
        shin.oval(Outline,{0,0},6.5,9);
        shin.oval(dark,{0,0},5.3,7.5);
        shin.oval(light,{1,1},3.1,5.5);
    }
    if (!big && !rock) {
        shin.shape(dark,{{-6,-5},{6,-5},{5,1},{0,3},{-5,1}});
        shin.poly(light,{{-5,-4},{2,-4},{2,1},{-4,0}});
    }
    double toe=big?20:rock?18:15;
    auto foot=d.tilt(a,angle);
    foot.shape(dark,{{-ankle-1,-3},{ankle-1,-4},{ankle+2,-1},{toe,1},{toe+2,6},{toe,8},{-6,7}},1.25);
    foot.poly(light,{{-ankle,-2},{0,-3},{3,.6},{toe-1,2},{toe,4},{-4,4}});
    foot.stroke(Outline,1.2,{{-6,6},{4,7},{toe+1,6.3}});
    foot.stroke(s.shadow,.8,{{ankle+3,-.2},{ankle+6,4.4}});
    if (!big && !rock) foot.poly(s.base,{{-5,-9},{4,-10},{8,0},{16,2},{8,2},{-4,1}});
}

void shoulderPlate(Ink a,const Style& s,bool far) {
    a.shape(far?s.shadow:s.metal,{{-10,-6},{-4,-11},{5,-11},{11,-5},{10,6},
        {3,10},{-8,9},{-11,3}},1.5);
    a.poly(far?s.metal:s.silver,{{-8,-5},{-4,-9},{4,-10},{8,-6},{3,-7},{-.5,1},{2,8},{-6,6}});
    for (Point q:{Point{6,-5},Point{5,5}}) {
        a.dot(Outline,q,1.9); a.dot(s.shadow,q,1.1);
    }
}
void platedBody(Ink d,const Style& s,const Pose& p) {
    Point v=p.hip-p.chest;
    bool big=s.id==Slade,rock=s.id==Terra;
    double l=v.length(), w=big?20.5:12;
    auto a=d.local(p.chest,v);
    a.shape(s.base,{{-w,-3},{-6,-10},{6,-10},{w,-4},{w-3,10},{w*.65,l*.62},
        {w*.77,l-2},{9,l+5},{2,l+9},{-9,l+6},{-w*.8,l-3},{-w*.7,l*.66},{-w,7}},1.6);
    a.poly(s.light,{{-w+2,2},{-w*.62,9},{0,12},{w*.74,7},{w*.68,10},{2,15},
         {-w*.58,11},{-w*.62,l*.7},{-w*.79,9}});
    if (big) {
        a.shape(s.metal,{{-22,-3},{-14,-7},{-9,-14},{7,-14},{13,-8},{22,-3},{7,4},{-7,4}},1.35);
        a.poly(s.silver,{{-15,-6},{-9,-13},{7,-13},{11,-8},{3,-5},{-6,-5}});
        a.stroke(s.shadow,1.1,{{-17,-4},{-6,0},{7,0},{16,-5}});
        a.shape(s.shadow,{{-17,-7},{-12,-9},{-5,6},{15,l-4},{12,l+1},{-9,9}},1.15);
        a.stroke(s.metal,1.6,{{-15,-6},{-7,7},{13,l-1}});
        a.shape(0x48535e,{{-17,l-6},{-2,l-3},{16,l-5},{16,l+3},{1,l+6},{-17,l+2}});
        for (int i:{-16,-9,6,13}) {
            double x=i;
            a.shape(s.metal,{{x,l-6},{x+5,l-6},{x+6,l+4},{x-1,l+5}},.95);
        }
        a.shape(s.silver,{{-4,l-3},{4,l-3},{4,l+3},{-4,l+3}});
        a.box(s.shadow,-2.7,l-2,5.4,3.6);
    } else if (rock) {
        a.shape(0xffc795,{{-8,l*.59},{2,l*.62},{8,l*.56},{9,l-1},
                 {0,l+3},{-10,l-1}},.9);
        a.poly(0xffddac,{{-5,l*.66},{8,l*.62},{8,l-2},{-4,l}});
        a.shape(s.accent,{{-10,l-2},{9,l-2},{11,l+6},{1,l+10},{-10,l+7}});
        a.shape(s.metal,{{-11,l-4},{2,l-2},{12,l-4},{11,l+1},{1,l+3},{-11,l+1}});
        a.dot(Outline,{1,l-.5},4.2); a.dot(s.silver,{1,l-.5},3.1);a.dot(s.shadow,{1,l-.5},1.75);
        a.dot(s.accent,{1,4},7.1);a.dot(Outline,{1,4},5.9);
        a.box(s.accent,-2.6,1,7.2,1.9);a.box(s.accent,.1,2.7,2.1,5.2);
    } else {
        a.shape(s.metal,{{-13,-4},{-7,-10},{6,-10},{14,-4},{8,0},{1,1},{-8,0}});
        a.stroke(s.silver,1.8,{{-10,-5},{1,-3},{10,-5}});
        a.shape(s.metal,{{-8,l*.5},{8,l*.5},{9,l+1},{0,l+4},{-10,l}});
        for (int n=1;n<4;++n) {
            double y=l*.47+l*.125*n;
            a.stroke(s.shadow,.9,{{-8,y},{0,y+1},{8,y}});
        }
        for (double y:{-4.,l-1}) {
            a.dot(Outline,{2,y},4.9); a.dot(s.silver,{2,y},3.9);
            a.dot(s.shadow,{2,y},3.25); a.dot(y<0?0x241049:s.silver,{2,y},2.5);
            a.dot(0xfff8ff,{1,y-1},1);
        }
    }
}

void platedArm(Ink d,const Style& s,Point shoulder,Chain joint,bool far) {
    auto [e,h]=joint;
    bool big=s.id==Slade,rock=s.id==Terra;
    double w=big?6.4:4.1, l=(h-e).length();
    Color metal=far?s.shadow:s.metal, light=far?s.metal:s.silver;
    limb(d,shoulder,e,big?8:4.8,w-.4,rock||big?s.base:metal,rock||big?s.light:light);
    auto a=d.local(e,h-e);
    a.shape(metal,{{-w-2,1},{0,-1},{w+2,-1},{w+1,6},{w,l},{-w,l}},1.1);
    a.poly(light,{{-w,2},{0,1},{1,l-2},{-w+1,l-1}});
    if (big || !rock) {
        for(int i=1;i<4;++i) {
            double y=i*l*.25;
            a.stroke(s.shadow,.78,{{-w-.4,y},{1,y+.7},{w,y-.4}});
        }
    } else {
        a.shape(s.shadow,{{-w-2,-1},{-1,-3},{w+2,-1},{w+2,5},{-w-2,6}});
        a.stroke(s.silver,1,{{-w,1},{w+1,0}});
    }
    if (big) shoulderPlate(d.local(shoulder,e-shoulder),s,far);
    if (!big && !rock) d.dot(s.metal,shoulder,4.6);
    a.shape(big?s.base:metal,{{-w,l-1},{-w-1,l+3},{-w*.6,l+6},{w-1,l+6},
        {w+1,l+1},{w,l-2}},.9);
    a.stroke(big?s.light:s.shadow,1,{{-w,l+1},{-1,l+3},{w-1,l+2}});
    a.stroke(big?s.light:s.shadow,.7,{{0,l+3},{1,l+6}});
    if (!big && !rock) {
        a.dot(s.shadow,{0,l-3},3.4); a.dot(s.accent,{0,l-3},2.6); a.dot(0xf5deff,{-1,l-4},.75);
    }
}

void illustrate(Ink d,const Style& s,const Pose& p) {
    Point axis=(p.hip-p.chest).unit(), across=axis.side();
    bool x=s.id==RedX,big=s.id==Slade;
    double w=big?17:10;
    Ink faceAt=d.tilt(p.head,p.lean,big?1.04:x?.95:.94);
    if (x) cape(d,s,p);
    if (!x && !big) hair(faceAt,s,p.sweep,p.head.y>-40);
    auto drawLeg=x?leg:platedLeg;
    auto drawArm=x?armX:platedArm;
    drawLeg(d,s,p.hip+across*(big?7:4),p.backLeg,p.backToe,true);
    drawArm(d,s,p.chest+across*w,p.backArm,true);
    drawLeg(d,s,p.hip-across*(big?7:5),p.leg,p.toe,false);
    if (x || big) limb(d,p.chest-axis*7,p.head,6.5,6,s.shade,s.light);
    else limb(d,p.chest-axis*6,p.head,4,4,s.id==Terra?0xf8bb8a:0xe68548,0xffcf94);
    if (x) bodyX(d,s,p); else platedBody(d,s,p);
    head(faceAt,s);
    drawArm(d,s,p.chest-across*w,p.arm,false);
}

Color sample(const Color* p, int stride, int size) {
    int count=0,r=0,g=0,b=0;
    for (int y=0;y<size;++y) for (int x=0;x<size;++x) {
        Color c=p[y*stride+x];
        if (!(c>>24)) continue;
        ++count; r+=(c>>16)&255; g+=(c>>8)&255; b+=c&255;
    }
    if (!count) return 0;
    return (Color((255*count+size*size/2)/(size*size))<<24)
         | Color((r/count)<<16)|Color((g/count)<<8)|Color(b/count);
}

std::shared_ptr<MemberData> renderPose(const MemberData& base,const Style& s,const Pose& p) {
    constexpr int left=172,top=260,stride=4*336,rows=4*328;
    std::vector<Color> image(size_t(stride)*rows);
    Ink d(image.data(),stride,rows,4,{4*left,4*top});
    illustrate(d,s,p);
    int x0=stride,x1=-1,y0=rows,y1=-1;
    for(int y=0;y<rows;++y) {
        const Color* row=image.data()+size_t(y)*stride;
        int x=0;
        while (x<stride && !row[x]) ++x;
        if (x==stride) continue;
        x0=std::min(x0,x); y0=std::min(y0,y); y1=y;
        x=stride-1;
        while (x>0 && !row[x]) --x;
        x1=std::max(x1,x);
    }
    if (x1<x0) return nullptr;
    x0=std::max(x0/4-1,0); y0=std::max(y0/4-1,0);
    int w=std::min(x1/4+2,stride/4)-x0, h=std::min(y1/4+2,rows/4)-y0;
    auto m=std::make_shared<MemberData>();
    m->castLib=-s.id; m->number=base.number; m->type=MemberType::Bitmap;
    m->bitmap=std::make_shared<BitmapData>();
    auto& b=*m->bitmap;
    m->width=b.width=w; m->height=b.height=h;
    m->regX=b.regX=left-x0; m->regY=b.regY=top-y0;
    b.bitDepth=32;
    auto texture=std::make_shared<HdTexture>();
    texture->width=w*2; texture->height=h*2; texture->explicitAlpha=true;
    b.pixels.resize(w*h);
    texture->pixels.resize(w*h*4);
    for (int y=0;y<2*h;++y) for (int x=0;x<2*w;++x) {
        const Color* ptr=image.data()+(4*y0+2*y)*stride+4*x0+2*x;
        texture->pixels[y*2*w+x]=sample(ptr,stride,2);
        if ((x|y)&1) continue;
        Color c=sample(ptr,stride,4);
        b.pixels[(y/2)*w+x/2]=(c>>24)>=112?c|0xff000000u:0xffffffffu;
    }
    b.texture=texture;
    return m;
}

std::shared_ptr<MemberData> alternatePalette(const MemberData& source,int id) {
    auto member=std::make_shared<MemberData>(source);
    auto& b=member->bitmap;
    b=std::make_shared<BitmapData>(*source.bitmap);
    b->version+=100+id;
    member->borrowedPixels=false;
    auto shade=[&](Color& px) {
        Color rgb=px&0xffffff;
        if (!(px>>24) || rgb==b->keyColorRGB || rgb==0 || rgb==0xffffff) return;
        int r=(rgb>>16)&255,g=(rgb>>8)&255,blue=rgb&255;
        int hi=std::max({r,g,blue}),lo=std::min({r,g,blue});
        if (hi<30) return;
        Color color=rgb;
        if (id<=OriginalCount) {
            // Rotate vivid costume colors. Keep skin tones, black outlines
            // and the transparent key. Tint neutral steel for stone mirrors.
            if (r>g+20 && g>blue+12 && hi>154 && id!=8) return;
            if (hi-lo>34) color=Color((blue<<16)|(r<<8)|g);
            else color=tint(rgb,0x6cb7e6,id==9?95:57);
        } else {
            const Color ink=id==Blackfire?0x9f49ff:id==Terra?0xda9d36:id==Slade?0xfb7b20:0xdd183e;
            color=tint(Outline,ink,hi);
            if (lo>110) color=tint(color,0xfffdf5,lo-62);
        }
        px=(px&0xff000000u)|color;
    };
    for (auto& px:b->pixels) shade(px);
    if (b->texture) {
        auto texture=std::make_shared<HdTexture>(*b->texture);
        for (auto& px:texture->pixels) shade(px);
        b->texture=texture;
    }
    return member;
}
} // namespace

std::shared_ptr<MemberData> Wardrobe::winner(int id,int seat,bool cpu) {
    // Project only the name above the movie's animated WINS letters.
    // Align the banner to the sprite's center anchor at (300, 200).
    auto& m=cache_[{id,bool(seat),-100,int(cpu)}];
    if (m) return m;
    m=std::make_shared<MemberData>();
    m->castLib=-100;
    m->number=id+seat*FighterCount;
    m->type=MemberType::Bitmap;
    m->bitmap=std::make_shared<BitmapData>();
    auto& b=*m->bitmap;
    m->width=b.width=304;
    m->height=b.height=32;
    m->regX=b.regX=152;
    m->regY=b.regY=38;
    b.bitDepth=32;
    b.pixels.assign(b.width*b.height,0xffffffffu);
    ui::Canvas pen{b.pixels,b.width,b.height,1};
    const auto accent=seat?0xffff5369u:ui::mint;
    for (int y=0;y<b.height;++y) {
        int x=(31-y)/3;
        pen.box(x,y,294,1,ui::navy);
        pen.box(x+2,y,62,1,accent);
        pen.box(x+66,y,3,1,accent);
        if (y>=29) pen.box(x+69,y,225,1,accent);
    }
    bool bot=cpu && seat;
    pen.text(bot?13:22,5,bot?"CPU":seat?"P2":"P1",ui::navy,3);
    std::string_view name=roster[id].name;
    pen.text(186-9*int(name.size()),5,name,ui::ice,3);
    return m;
}

std::shared_ptr<MemberData> Wardrobe::effect(const SpriteChannel& ch,int guest) {
    const auto& m=*ch.member;
    if (!m.bitmap || m.bitmap->bitDepth==1) return {};
    Key n=m.lowerName;
    bool match=(guest==Terra && (n.starts_with("jinx_newfist") || n.starts_with("fx_jinx_"))) ||
               (guest==Blackfire && n.starts_with("fx_starfire_")) ||
               (guest==RedX && (n.starts_with("robin_disc_") || n.starts_with("robin_bomb_") ||
                                  n.starts_with("fx_robin_"))) ||
               (guest==Slade && n.starts_with("fx_cyborg_"));
    if (!match) return {};
    auto& entry=cache_[{guest,false,m.castLib,m.number}];
    if (!entry) entry=alternatePalette(m,guest);
    return entry;
}

std::shared_ptr<MemberData> Wardrobe::costume(const SpriteChannel& ch,int id,bool alt) {
    if (!ch.member || !ch.member->bitmap || (!alt && id<RedX) || id>Slade) return {};
    const auto& m=*ch.member;
    auto key=std::tuple{id,alt,m.castLib,m.number};
    if (auto it=cache_.find(key);it!=cache_.end()) return it->second;
    if (id<=OriginalCount) return cache_[key]=alternatePalette(m,id);
    Key name=m.lowerName;
    auto sep=name.find('_');
    if (sep==Key::npos) return {};
    Key pose=name.substr(sep+1);
    return cache_[key]=renderPose(m,style(id,alt),id==RedX?xPose(pose):
                    id==Blackfire?starPose(pose):id==Terra?stonePose(pose):sladePose(pose));
}

void portrait(Ink canvas,int id,bool alt,Point center,double zoom) {
    auto d=canvas.local(center,{0,1},zoom);
    auto s=style(id,alt);
    if (id==Terra || id==Blackfire) hair(d,s,0,false);
    head(d,s);
}
} // namespace bb::versus
