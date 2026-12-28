#pragma once

#include "versus_art.hpp"
#include <string_view>

namespace bb::versus::cels {

// Coordinates in the installed bitmap, before Director's registration,
// flips or camera pan. Mask and artwork members are never interchangeable.
using Key = std::string_view;
struct Pigment {
    int r,g,b,luma;
    explicit Pigment(Color c):r((c>>16)&255),g((c>>8)&255),b(c&255),
        luma((r*77+g*150+b*29)>>8) {}
};

struct Fit {
    double x=1,y=1;
    // Extra room for a new silhouette relative to the original raster.
    double dx=0,dy=0;
};

struct Cel {
    static constexpr int SS=4;
    static constexpr int margin=64;
    const BitmapData& source;
    const Fit fit;
    int width,height,rx,ry;
    std::vector<Color> pixels;
    Ink draw;
    explicit Cel(const MemberData& base, Fit placement):
        source(*base.bitmap),fit(placement),
        width(int(std::ceil(source.width*fit.x))+2*margin),
        height(int(std::ceil(source.height*fit.y))+2*margin),
        rx(margin+int(std::round(base.regX*fit.x-fit.dx))),
        ry(margin+int(std::round(base.regY*fit.y-fit.dy))),
        pixels(size_t(width)*height*SS*SS),
        draw(Ink(pixels.data(),width*SS,height*SS,SS).stretch({margin,margin},fit.x,fit.y)) {}

    // Paint through a copy of the original cel. The callback assigns new
    // materials in source space, keeping the ink, pose and contact silhouette.
    template<class Paint>
    void stencil(Paint material) {
        const auto& b=source;
        const int pitch=b.width+2;
        std::vector<Color> paint(size_t(pitch)*(b.height+2));
        for (int y=0;y<b.height;++y) for (int x=0;x<b.width;++x) {
            Color src=b.pixels[y*b.width+x];
            if (!(src>>24) || (src&0xffffffu)==b.keyColorRGB) continue;
            Color c=material(Pigment(src),x,y);
            if (c) paint[(y+1)*pitch+x+1]=0xff000000u|c;
        }
        transfer(paint.data()+pitch+1,pitch);
    }
    void transfer(const Color* first,int pitch);

    std::shared_ptr<MemberData> finish(int id,int number) const;
};

inline bool usable(const BitmapData& b) {
    return b.width>0 && b.width<=512 && b.height>0 && b.height<=512 &&
           b.bitDepth>1 && b.pixels.size()>=size_t(b.width)*b.height;
}

inline int index(Key name) {
    auto pos=name.rfind('_');
    if (pos==Key::npos) return 1;
    int frame=0;
    for(char c:name.substr(pos+1)) {
        if (c<'0'||c>'9') break;
        frame=std::min(99,frame*10+c-'0');
    }
    return std::max(1,frame);
}

} // namespace bb::versus::cels
