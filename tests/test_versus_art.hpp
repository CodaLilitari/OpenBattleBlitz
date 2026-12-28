#pragma once
#include "platform/versus_fight.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <string>
#include <vector>

namespace bb::versus::art_test {

// Check the final keyed bitmap and the separately sampled HD alpha.
// A detached arm can occupy only a handful of pixels in the throw poses.
inline bool connected(const BitmapData& b, int scale) {
    const int w=b.width*scale, h=b.height*scale;
    const auto& pixels=scale==1?b.pixels:b.texture->pixels;
    if (w<1 || h<1 || pixels.size()!=size_t(w)*h) return false;
    std::vector<uint8_t> ink(pixels.size());
    int first=-1, count=0;
    for (int i=0;i<w*h;++i) {
        if (scale==1 ? (pixels[i]&0xffffffu)==b.keyColorRGB : (pixels[i]>>24)<50) continue;
        if (i%w==0 || i%w==w-1 || i<w || i>=(h-1)*w) return false;
        ink[i]=1;
        first=i;
        ++count;
    }
    if (count<100) return false;
    std::vector<int> stack{first};
    ink[first]=0;
    while (!stack.empty()) {
        int i=stack.back();
        stack.pop_back();
        --count;
        // The clear outer border above keeps all eight neighbours in range.
        for (int j=i-w;j<=i+w;j+=w) for (int k=j-1;k<=j+1;++k) {
            if (!ink[k]) continue;
            stack.push_back(k);
            ink[k]=0;
        }
    }
    return !count;
}

inline bool textures(const MemberData& m) {
    if (!m.bitmap || !m.bitmap->texture) return false;
    const auto& b=*m.bitmap;
    const auto& hd=*b.texture;
    return m.width==b.width && m.height==b.height && m.regX==b.regX && m.regY==b.regY &&
           b.pixels.size()==size_t(m.width)*m.height && hd.explicitAlpha &&
           hd.width==2*b.width && hd.height==2*b.height && hd.pixels.size()==4*b.pixels.size();
}

// Count each source move independently of the wardrobe's pose dispatcher.
// A few attacks live in cast 24. Both of Cyborg's banks need to work.
inline bool check(const GameData& game) {
    Wardrobe w;
    constexpr std::array<const char*,4> rigs{"robin","starfire","jinx","cyborg"};
    constexpr std::array<int,4> expected{41,23,34,52};
    int total=0, masks=0;
    std::array<int,4> height{};
    for (int id=RedX;id<=Slade;++id) {
        int slot=id-RedX;
        auto label=std::string(rigs[slot]);
        int moves=0, stills=0, alts=0;
        for (const auto& lib:game.castLibs) for (const auto& [number,m]:lib.members) {
            if (!m || !m->bitmap) continue;
            const auto& name=m->lowerName;
            bool still=name=="figure_still_"+label;
            if (!still && !name.starts_with(label+"_")) continue;
            SpriteChannel ch;
            ch.member=m;
            if (!still && name.ends_with('d') && name.size()>3 && name[name.size()-4]=='_') {
                if (w.costume(ch,id,false)) return false;
                ++masks;
                continue;
            }
            if (!still) {
                if (name.size()<3 || name[name.size()-3]!='_' ||
                    name.find_first_not_of("0123456789",name.size()-2)!=std::string::npos) continue;
                if (name.starts_with("robin_disc_") || name.starts_with("robin_bomb_") ||
                    name.starts_with("jinx_newfist_")) {
                    if (w.costume(ch,id,false) || !w.effect(ch,id)) return false;
                    continue;
                }
                ++moves;
                alts+=name.find("_alt_")!=std::string::npos;
            } else ++stills;
            const auto pixels=m->bitmap->pixels;
            const auto regX=m->regX, regY=m->regY;
            auto one=w.costume(ch,id,false), two=w.costume(ch,id,true);
            if (!one || !two || one==two || one==m || one!=w.costume(ch,id,false) ||
                !textures(*one) || !textures(*two) || one->bitmap->pixels==two->bitmap->pixels ||
                one->bitmap->texture->pixels==two->bitmap->texture->pixels ||
                m->bitmap->pixels!=pixels || m->regX!=regX || m->regY!=regY || ch.member!=m) {
                std::cerr<<"Missing, aliased or changed art for "<<name<<"\n";
                return false;
            }
            for (auto variant:{one,two}) for (int scale:{1,2}) {
                if (!connected(*variant->bitmap,scale)) {
                    std::cerr<<"Disconnected, clipped or empty art for "<<name<<" at "<<scale
                             <<"x, alternate "<<(variant==two)<<"\n";
                    return false;
                }
            }
            if (name==label+"_stand_01") height[slot]=one->height;
        }
        if (moves!=expected[slot] || stills!=1 || alts!=(id==Slade?26:0)) {
            std::cerr<<label<<" has "<<moves<<" poses, "<<stills<<" picker figures and "
                     <<alts<<" alternate moves\n";
            return false;
        }
        auto face=w.closeup(id,false), mirror=w.closeup(id,true);
        if (!face || !mirror || !textures(*face) || !textures(*mirror) ||
            face->width!=100 || face->height!=52 || face->bitmap->pixels==mirror->bitmap->pixels ||
            face->bitmap->texture->pixels==mirror->bitmap->texture->pixels) return false;
        total+=moves;
        std::cout<<roster[id].name<<" poses "<<moves<<", stance height "<<height[slot]<<"\n";
    }
    auto robin=game.findMemberByName("robin_stand_01");
    auto cyborg=game.findMemberByName("cyborg_stand_01");
    if (!masks || !robin || !cyborg || !height[0] || !height[1] || !height[2] ||
        height[3]*4<robin->height*5 || height[3]<=cyborg->height ||
        height[3]<=*std::max_element(height.begin(),height.end()-1)) return false;
    std::cout<<total<<" poses, 4 standing figures and 4 portraits, both palettes and sizes. "
             <<masks<<" damage masks excluded.\n";
    return true;
}

} // namespace bb::versus::art_test
