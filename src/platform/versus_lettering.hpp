#pragma once
#include "versus_fight.hpp"
#include <string_view>

namespace bb::versus::lettering {

inline const char* shortName(int id) {
    if(id==5) return "beast";
    if(id==9) return "cinder";
    return roster[id].script;
}

// The installed name-and-moves titles are finished paintings. The top line
// uses a common 12 px cap height but has a different origin in each member.
// Extract in slanted columns so a neighbour's serif never tags along.
struct Letter { char ch; int source,x,length; };
constexpr Letter letters[]{
    {'R',1,11,22}, {'E',9,90,18}, {'D',9,66,22}, {'X',6,66,23},
    {'B',1,59,22}, {'L',9,155,19},{'A',8,36,25}, {'C',9,7,22},
    {'K',9,222,24},{'F',4,95,18}, {'I',1,83,9},  {'T',8,146,20},
    {'S',10,147,21}
};
constexpr int capY[]{0,3,3,3,5,5,5,5,5,4,4};
constexpr int height=18;
constexpr int stride=264;
inline void paint(std::vector<Color>& out,const GameData& game,int id) {
    const auto source=[&](int n) {
        auto m=game.findMemberByName(std::string("name_and_moves_")+shortName(n),4);
        return m?m->bitmap:nullptr;
    };
    out.assign(stride*height,0);
    int current=9;
    bool missing=false;
    auto line=[&](int n,int start,int length,bool whole) {
        auto src=source(n);
        if (!src || src->height<capY[n]+14 || src->width<1 || src->width>stride ||
            (!whole && src->width<start+length) ||
            src->pixels.size()<size_t(src->width)*src->height) {
            missing=true;
            return;
        }
        for (int y=-1;y<=12;++y) {
            int shift=(y+1)/2;
            for (int x=0;x<(whole?src->width:length);++x) {
                int col=whole?x:x+start-shift, dx=whole?x:x+current-shift;
                if (col<0||col>=src->width||dx<0||dx>=stride) continue;
                Color c=src->pixels[(y+capY[n])*src->width+col];
                // The face is pale yellow with a dark olive stroke.
                int light=(c>>16)&255;
                if (!(c>>24) || (c&0xffffff)==src->keyColorRGB || light<54) continue;
                out[(y+3)*stride+dx]=std::min(255,(light-54)*255/188);
            }
        }
        current+=length+2;
    };
    if(id<=OriginalCount) line(id,0,0,true);
    else {
        for(char c:std::string_view(roster[id].name)) {
            if (c==' ') current+=12;
            for (auto letter:letters) if(c==letter.ch)
                line(letter.source,letter.x,letter.length,false);
        }
    }
    int low=stride,high=-1;
    for(int j=0;j<height;++j) for (int x=0;x<stride;++x) {
        if(!out[j*stride+x]) continue;
        low=std::min(low,x); high=std::max(high,x);
    }
    if (missing || high<low) { out.assign(1,0); return; }
    int w=high-low+7;
    std::vector<Color> plate(w*height);
    for (int y=0;y<height;++y) for(int x=0;x<w;++x) {
        int sx=x+low-3;
        int cover=sx>=0 && sx<stride?out[y*stride+sx]:0;
        int edge=0;
        for(int j=-2;j<=2;++j) for(int k=-2;k<=2;++k) {
            if (sx+k<0||sx+k>=stride||y+j<0||y+j>=height||j*j+k*k>6) continue;
            edge=std::max(edge,int(out[(y+j)*stride+sx+k]));
        }
        if(edge>0) plate[y*w+x]=Color(std::min(255,edge*2))<<24|Color(cover);
    }
    out.swap(plate);
}


// The separate victory graphics have a larger cap height and black edge.
// In a mirror match the actor label still needs its P1 / P2 prefix.
constexpr int resultHeight=20;
inline std::vector<Color> victor(const GameData& game,int id) {
    auto src=[&](int n) {
        auto m=game.findMemberByName(std::string("txt_win_")+roster[n].script,6);
        if(!m || !m->bitmap) return std::shared_ptr<BitmapData>{};
        auto b=m->bitmap;
        if(b->height!=resultHeight || b->width<1 || b->width>400 ||
           b->pixels.size()<size_t(b->height*b->width)) b.reset();
        return b;
    };
    if(id<=OriginalCount) {
        auto b=src(id);
        if(!b) return {};
        return b->pixels;
    }
    constexpr Letter marks[]{
        {'R',1,9,34},  {'E',9,132,28}, {'D',9,96,35}, {'X',6,96,37},
        {'B',1,80,34}, {'L',10,43,29}, {'A',8,51,39}, {'C',9,7,35},
        {'K',9,329,37},{'F',4,139,28}, {'I',1,116,16},{'T',8,209,31},
        {'S',4,8,29}
    };
    auto title=std::string_view(roster[id].name);
    int w=11;
    for(char c:title) {
        if(c==' ') w+=18;
        for(auto mark:marks) if(c==mark.ch) w+=mark.length+1;
    }
    std::vector<Color> word(w*resultHeight,0xffffffffu);
    int pen=10;
    for(char c:title) {
        if(c==' ') pen+=18;
        for(auto mark:marks) {
            if(c!=mark.ch)continue;
            auto b=src(mark.source);
            if(!b) return {};
            for(int y=0;y<resultHeight;++y) {
                int shift=(y+1)/2;
                for(int x=0;x<mark.length;++x) {
                    int sample=mark.x+x-shift;
                    if(sample<0||sample>=b->width) continue;
                    auto color=b->pixels[y*b->width+sample];
                    if((color>>24) && (color&0xffffffu)!=b->keyColorRGB)
                        word[y*w+pen+x-shift]=color;
                }
            }
            pen+=mark.length+1;
        }
    }
    return word;
}
} // namespace bb::versus::lettering
