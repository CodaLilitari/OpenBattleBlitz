#pragma once

#include "../extract/director_loader.hpp"
#include "pixel_font.hpp"
#include <memory>

namespace bb::ui {

// There is no installable typeface in the movie. The source ZIP contains
// painted captions. Cut complete letters out of them, then resample the
// coverage for the needed size. Nothing is written to the installation.
inline std::shared_ptr<const narrow::Book> movieType(const GameData& game) {
    auto result=std::make_shared<narrow::Book>();
    for (int zoom=1;zoom<=3;++zoom) for(int scale:{1,2})
        result->pages[narrow::Book::page(zoom,scale)]=narrow::bank(zoom,scale).cover;

    struct Piece { char letter; int x,w; };
    auto from=[&](int lib,const char* name,int width,int height,int top,int cap,int ground,
                  std::initializer_list<Piece> pieces, int peak=189) {
        auto m=game.findMemberByName(name,lib);
        if(!m || !m->bitmap) return;
        const auto& b=*m->bitmap;
        if(b.width!=width || b.height!=height || top<0 || top+cap>height ||
           b.pixels.size()<size_t(width)*height) return;
        // Green gives the strongest contrast in these olive palettes.
        // The captions have different backing colours and transparent keys.
        for(auto [ch,x0,len]:pieces) {
            auto index=narrow::alphabet.find(ch);
            if(index==std::string_view::npos || x0<0 || x0+len>width) continue;
            auto sample=[&](int x,int y) {
                uint32_t c=b.pixels[(y+top)*width+x0+x];
                if (!(c>>24) || (c&0xffffffu)==b.keyColorRGB) return 0;
                return std::clamp(int(c>>8&255)-ground,0,peak-ground);
            };
            // Check for ink and clear space so a placeholder bitmap
            // can't produce blocks or empty letters.
            int filled=0;
            for(int y=0;y<cap;++y) for(int x=0;x<len;++x)
                filled+=sample(x,y)>(peak-ground)/2;
            if(filled<cap || filled>=len*cap*9/10) continue;
            for(int zoom=1;zoom<=3;++zoom) for(int scale:{1,2}) {
                auto& page=result->pages[narrow::Book::page(zoom,scale)];
                const auto& form=narrow::bank(zoom,scale);
                const int w=form.pitch,h=form.height;
                auto* dst=page.data()+index*w*h;
                // The small W needs its central gap to survive resampling.
                const auto* stencil=form.cover.data()+index*w*h;
                // A square area filter preserves the counter in a five
                // pixel O, while keeping the original cut of S and R.
                for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
                    int sum=0;
                    for(int iy=0;iy<4;++iy) for(int ix=0;ix<4;++ix)
                        sum+=sample(((8*x+2*ix+1)*len)/(8*w),((8*y+2*iy+1)*cap)/(8*h));
                    int coverage=(sum+(peak-ground)/2)/(peak-ground);
                    if(ch=='W') coverage=(coverage+stencil[y*w+x]+1)/2;
                    dst[y*w+x]=static_cast<unsigned char>(coverage);
                }
            }
        }
    };
    from(10,"cov_start",61,23,1,20,0,{{'S',1,9},{'T',13,9},{'A',24,10},{'R',38,10}});
    from(10,"intro_diff_beg_ro",156,33,6,19,49,{{'B',33,9},{'G',57,9},{'N',78,9}});
    from(10,"intro_diff_interm_ro",210,33,6,19,49,{{'E',69,8},{'M',93,11},{'D',120,9}});
    from(10,"intro_diff_expert_ro",155,33,6,19,49,{{'X',54,9},{'P',67,9}});
    from(4,"button_fight_000",122,30,5,20,0,{{'F',31,8},{'I',41,9},{'H',68,9}});
    from(4,"select_villains.off",205,31,7,16,0,{{'Y',57,9},{'V',107,8},{'L',126,7}});
    from(4,"select_heroes.off",205,31,7,16,0,{{'O',148,8}});
    from(12,"back_button",158,36,13,13,0,{{'C',45,6},{'K',54,7},{'U',124,6}});
    from(12,"tt_ending_txt_beastboy",443,40,14,11,0,{{'W',66,8}});
    from(12,"endtext",483,68,14,11,0,{{'J',10,5},{'Z',60,5}},204);
    for (int i=0;i<10;++i) {
        auto label=std::string("hud_score_number_")+char('0'+i);
        from(3,label.c_str(),8,17,1,15,0,{{char('0'+i),0,8}},164);
    }
    return result;
}
} // namespace bb::ui
