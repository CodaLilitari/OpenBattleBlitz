#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace bb::ui {
// Base face for setup, punctuation and missing glyphs. A running player
// substitutes coverage from its own installed menu artwork (movie_type.hpp).
// Fixed advances keep the network keypad and changing labels aligned.
namespace narrow {
constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789%-./!<>:+?()'";
// A 10 by 22 design grid. Square-ended stems, small chamfers and a narrow
// waist keep the counters open when drawn in the movie's 600 by 400 frame.
inline bool inside(char c,double x,double y) {
    const bool l=x<3, r=x>=7, v=l||r, t=y<2.55, b=y>=19.45;
    const bool center=x>=3.45&&x<6.55, mid=y>=9.45&&y<12;
    const double dx=x<5?x:10-x, dy=y<11?y:22-y;
    auto between=[](double z,double a,double b){return z>=a && z<b;};
    auto diag=[&](double a,double b,double w=3.) {
        double d=a+(b-a)*y/22;
        return between(x,d-w*.5,d+w*.5);
    };
    auto corner=[&](double inset=1.45){return dx+dy>=inset;};
    bool ring=(v||t||b)&&corner();
    switch(c) {
        case 'A': return dx>=3.4-y*.154 && (dx<6.-y*.154 || between(y,14.9,17.4));
        case 'B': return l || ((t||mid||b||r) && corner() && x<8.2+std::abs(y-10.7));
        case 'C': return ring && (!r || y<6.6 || y>15.4);
        case 'D': return l || ((t||b||r) && 10-x+dy>=2);
        case 'E': return l || t || b || (mid&&x<8.8);
        case 'F': return l || t || (mid&&x<8.8);
        case 'G': return (ring && (!r || y<6.7 || y>=9.45)) || (mid && x>4.7);
        case 'H': return v||mid;
        case 'I': return center;
        case 'J': return (x>=7.4||y>=19.65||(x<2.6&&y>15.7)) && (y<18||corner());
        case 'K': return l|| (y<13&&diag(8.8,-2.6,3.15)) || (y>=8.5&&diag(1.1,8.65,3.1));
        case 'L': return l||b;
        case 'M': return dx<2.5 || (y<14.2 && (diag(1.6,7.,2.4)||diag(8.4,3.,2.4)));
        case 'N': return dx<2.55 || diag(1.7,8.3,2.65);
        case 'O': return ring;
        case 'P': return l || ((t||r||between(y,10.8,13.35)) && y<13.35 && 10-x+std::min(y,13.35-y)>1.3);
        case 'Q': return ring || (y>15.5 && diag(-7,9,2.6));
        case 'R': return l || ((r||t||mid)&&y<12&&10-x+std::min(y,12-y)>1.25)
                       || (y>=11&&diag(1.9,8.7,3.1));
        case 'S': return (t||b||(v&&(dy<6.1))|| (y>=5 && y<17 && diag(-6.,16.,3.85))) && corner();
        case 'T': return t||center;
        case 'U': return (v||b) && (y<18 || corner());
        case 'V': return dx>=y*.143 && dx<3+y*.143;
        case 'W': return diag(.9,2.,2.) || diag(9.1,8.,2.) ||
                         (y>5 && (diag(6.,2.5,1.95) || diag(4.,7.5,1.95)));
        case 'X': return diag(1.45,8.55,3.05) || diag(8.55,1.45,3.05);
        case 'Y': return y>=12?center:(diag(1.3,8.15)||diag(8.7,1.85));
        case 'Z': return t||b||diag(9.15,.85,3.1);
        case '0': return ring;
        case '1': return center || (x<4 && x>1.1 && between(x+y,4,7));
        case '2': return (t||b||mid||(y<11?r:l)||(l&&y<5.8)) && (y>=18 || corner());
        case '3': return (r||t||b||(mid && x>3)||(l && dy<5.3)) && corner() && x<8.8+std::abs(y-10.6);
        case '4': return r || (l&&y<14) || between(y,11.9,14.5);
        case '5': return (t||b||mid||(y<11?l:r)||(l&&y>=16)) && (y<4||corner());
        case '6': return (t||l||b||mid||(r&&(y<5.6||y>10))) && corner();
        case '7': return t||diag(9.15,2.6,3.15);
        case '8': return (v||t||b||mid) && corner() && dx+std::abs(y-10.7)>1.1;
        case '9': return (r||t||mid||b||(l&&(y<11||y>=16.3))) && corner();
        case '%': return diag(9,1,1.65) || (x<3.9&&between(y,.4,6)) || (x>=6.1&&between(y,16,21.6));
        case '-': return mid&&dx>1;
        case '+': return (mid&&dx>.4)||(center && dy>5.7);
        case '.': return center&&y>=18.3;
        case ':': return center&&(between(y,4,7.7)||between(y,14.3,18));
        case '/': return diag(9,1,2.45);
        case '!': return center&&(y<15.8||y>=18.5);
        case '?': return (y<11 && (t||r||(l&&y<6.7))) || (x>=3.45&&mid) || (center&&(between(y,11,15.8)||y>18));
        case '<': case '>': return dy>=3.2 && between(c=='<'?x:10-x,7.4-dy*.65,10.8-dy*.65);
        case '(': case ')': return between(c=='('?x:10-x,std::max(2.,6.-dy),std::max(5.,9.-dy));
        case '\'': return center && y<6;
        default: return false;
    }
}

struct Alphabet {
    int pitch=0,height=0;
    std::vector<unsigned char> cover;
    Alphabet(int w,int h):pitch(w),height(h),cover(alphabet.size()*w*h) {
        for(size_t i=0;i<alphabet.size();++i)
            for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
                int n=0;
                for(int j=0;j<4;++j) for(int k=0;k<4;++k)
                    n+=inside(alphabet[i],(x+(k+.5)/4)*10/w,(y+(j+.5)/4)*22/h);
                cover[(i*h+y)*w+x]=static_cast<unsigned char>(n);
            }
    }
};
inline const Alphabet& bank(int zoom,int scale) {
    // Six-pixel body copy and twelve-pixel menus have a little extra room
    // at the smallest sizes so I, T, E and F don't lose a stem to sampling.
    static const Alphabet small(5,10), normal(9,19), large(13,28), clock(19,36);
    static const Alphabet small2(10,20), normal2(18,38), large2(26,56), clock2(38,72);
    if (zoom<=1) return scale==1?small:small2;
    if (zoom==2) return scale==1?normal:normal2;
    if (zoom==3) return scale==1?large:large2;
    return scale==1?clock:clock2;
}
struct Book {
    // Glyphs are cached at each final display size, never sent to a peer.
    std::array<std::vector<unsigned char>,6> pages;
    static size_t page(int zoom,int scale) { return size_t((zoom-1)*2+(scale-1)); }
};
} // namespace narrow
inline constexpr uint32_t navy=0xff040503, ice=0xfff6fae0, mint=0xffbace00,
                   steel=0xff354506, honey=0xfffbff67;
struct Canvas {
    std::vector<uint32_t>& image;
    int width,height,scale;
    const narrow::Book* book=nullptr;
    void box(int x,int y,int w,int h,uint32_t c) {
        int x0=std::max(0,x), x1=std::min(width,x+w);
        if (x0>=x1) return;
        for (int i=std::max(y,0)*scale;i<std::min(y+h,height)*scale;++i)
            std::fill_n(&image[(i*width+x0)*scale],(x1-x0)*scale,c);
    }
    void text(int x,int y,std::string_view label,uint32_t c,int zoom=2) {
        const auto& face=narrow::bank(zoom,scale);
        const auto& coverage=book && zoom>0 && zoom<=3 && (scale==1 || scale==2)
            ? book->pages[narrow::Book::page(zoom,scale)] : face.cover;
        const auto* rows=coverage.size()==face.cover.size()?coverage.data():face.cover.data();
        int left=x*scale,top=y*scale+(7*zoom*scale-face.height)/2;
        for (unsigned char ch:label) {
            auto index=narrow::alphabet.find(char(ch>='a'&&ch<='z'?ch-32:ch));
            if (index!=std::string_view::npos) {
                auto glyph=rows+index*face.height*face.pitch;
                for (int dy=std::max(0,-top);dy<face.height && dy+top<height*scale;++dy) {
                    for (int dx=std::max(0,-left);dx<face.pitch && dx+left<width*scale;++dx) {
                        int a=glyph[dy*face.pitch+dx];
                        if (!a) continue;
                        auto& dst=image[(dy+top)*width*scale+dx+left];
                        constexpr uint32_t rb=0xff00ff,g=0xff00;
                        dst=0xff000000u | ((((dst&rb)*(16-a)+(c&rb)*a)>>4)&rb)
                                        | ((((dst&g)*(16-a)+(c&g)*a)>>4)&g);
                    }
                }
            }
            left+=zoom*6*scale;
        }
    }
};
} // namespace bb::ui
