#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <vector>

namespace bb::ui {
// Small, original 5 by 7 capitals shared by the three front ends.
inline constexpr unsigned char font[][7]={
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{15,16,16,16,16,16,15},
    {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
    {15,16,16,19,17,17,15},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
    {7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17},{17,25,21,21,19,17,17},{14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14},{25,25,2,4,8,19,19},{0,0,0,31,0,0,0},
    {0,0,0,0,0,12,12},{1,2,2,4,8,8,16},{4,4,4,4,4,0,4},
    {2,4,8,16,8,4,2},{8,4,2,1,2,4,8},{0,0,4,0,4,0,0}
};
inline constexpr uint32_t navy=0xff091626, ice=0xffeefbfc, mint=0xff4ce8dc,
                   steel=0xff194763, honey=0xffffce45;
struct Canvas {
    std::vector<uint32_t>& image;
    int width,height,scale;
    void box(int x,int y,int w,int h,uint32_t c) {
        int x0=std::max(0,x), x1=std::min(width,x+w);
        if (x0>=x1) return;
        for (int i=std::max(y,0)*scale;i<std::min(y+h,height)*scale;++i)
            std::fill_n(&image[(i*width+x0)*scale],(x1-x0)*scale,c);
    }
    void text(int x,int y,std::string_view label,uint32_t c,int zoom=2) {
        constexpr std::string_view glyphs="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789%-./!<>:";
        static_assert(glyphs.size()==std::size(font));
        for (unsigned char ch:label) {
            auto i=glyphs.find(char(std::toupper(ch)));
            if (i!=std::string_view::npos) {
                for (int r=0;r<7;++r)
                    for (int j=0;j<5;++j)
                        if (font[i][r] & (16>>j)) box(x+j*zoom,y+r*zoom,zoom,zoom,c);
            }
            x+=zoom*6;
        }
    }
};

} // namespace bb::ui
