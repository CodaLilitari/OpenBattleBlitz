#include "versus_lettering.hpp"
#include "versus_art.hpp"
#include "versus_fight.hpp"
#include "pixel_font.hpp"
#include "guest_cels.hpp"
#include "slade_cels.hpp"
#include "blackfire_cels.hpp"
#include "red_x_cels.hpp"
#include "terra_cels.hpp"
#include "versus_faces.hpp"
#include <string_view>

namespace bb::versus {
namespace cels {
// The movie supplies a one-pixel contour. At 4x, trim a corner only
// when both neighbours agree and an ink line continues diagonally.
// Transparent subpixels leave the cape / rear limb underneath intact.
void Cel::transfer(const Color* first,int pitch) {
    auto similar=[](Color a,Color b) {
        if (a==b) return true;
        if (!a || !b) return false;
        return std::abs(int(a&255)-int(b&255))+std::abs(int(a>>8&255)-int(b>>8&255))+
               std::abs(int(a>>16&255)-int(b>>16&255))<62;
    };
    for(int y=0,y1=0;y<source.height;++y) {
        int y0=y1;
        y1=int(std::round((y+1)*SS*fit.y));
        for(int x=0,x1=0;x<source.width;++x) {
            int x0=x1;
            x1=int(std::round((x+1)*SS*fit.x));
            auto p=first+y*pitch+x;
            Color c=*p;
            const int stride=width*SS;
            auto* dst=pixels.data()+size_t(margin*SS+y0)*stride+margin*SS+x0;
            if (p[-pitch]==p[pitch] || p[-1]==p[1]) {
                if(c) for (int j=0;j<y1-y0;++j) std::fill_n(dst+j*stride,x1-x0,c);
                continue;
            }
            auto corner=[&](int u,int v) {
                if (similar(c,p[u]) || !similar(p[u],p[v])) return c;
                if (!similar(c,p[u-v]) && !similar(c,p[v-u])) return c;
                return p[u]==p[v]?p[u]:tint(p[u],p[v],128)|0xff000000u;
            };
            Color tips[2][2]{{corner(-1,-pitch),corner(1,-pitch)},
                             {corner(-1,pitch),corner(1,pitch)}};
            int w=x1-x0,h=y1-y0;
            for(int j=0;j<h;++j) for(int i=0;i<w;++i) {
                int d=std::min(j,h-j-1)+std::min(i,w-i-1);
                Color point=d<2?tips[j*2>=h][i*2>=w]:c;
                if (point) dst[j*stride+i]=point;
            }
        }
    }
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

std::shared_ptr<MemberData> Cel::finish(int id,int number) const {
    const auto& image=pixels;
    int stride=SS*width, rows=SS*height;
    int left=rx,top=ry;
    static_assert(SS==4);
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
    m->castLib=-id; m->number=number; m->type=MemberType::Bitmap;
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
        // White belongs to the eye or a metal highlight. Reserve exact
        // white in the 1x path for the transparent key.
        if ((c&0xffffffu)==b.keyColorRGB) c=(c&0xff000000u)|0xfefefe;
        b.pixels[(y/2)*w+x/2]=(c>>24)>=112?c|0xff000000u:0xffffffffu;
    }
    b.texture=texture;
    return m;
}

} // namespace cels

namespace {
using Key = std::string_view;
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

std::shared_ptr<MemberData> Wardrobe::winner(const GameData& game,int id,int seat,bool cpu) {
    if (id<1 || id>FighterCount || seat<0 || seat>1) return {};
    // The movie animates the WINS letters independently, below (300,200).
    // Retain its actual gold title, even when that character is not the
    // one the solo script would have chosen for this arena.
    auto& m=cache_[{id,bool(seat),-100,int(cpu)}];
    if (m) return m;
    bool bot=cpu && seat;
    auto name=lettering::victor(game,id);
    int tag=bot?56:44;
    int w=name.empty()?int(std::string_view(roster[id].name).size())*12:
                         int(name.size()/lettering::resultHeight);
    m=std::make_shared<MemberData>();
    m->castLib=-100;
    m->number=id+seat*FighterCount;
    m->type=MemberType::Bitmap;
    m->bitmap=std::make_shared<BitmapData>();
    auto& b=*m->bitmap;
    m->width=b.width=w+tag;
    m->height=b.height=28;
    m->regX=b.regX=b.width/2;
    m->regY=b.regY=32;
    b.bitDepth=32;
    b.pixels.assign(b.width*b.height,0xffffffffu);
    ui::Canvas pen{b.pixels,b.width,b.height,1};
    auto accent=seat?0xfffd465au:ui::mint;
    for (int y=0;y<b.height;++y) {
        int x=(27-y)/4;
        pen.box(x,y,tag-7,1,ui::navy);
        if(y>=2 && y<26) pen.box(x+2,y,tag-11,1,accent);
    }
    pen.text(11,7,bot?"CPU":seat?"P2":"P1",ui::navy);
    if(!name.empty()) {
        for(int y=0;y<lettering::resultHeight;++y)
            std::copy_n(name.data()+y*w,w,b.pixels.data()+(y+4)*b.width+tag);
    } else pen.text(tag,7,roster[id].name,ui::honey);
    return m;
}

std::shared_ptr<MemberData> Wardrobe::effect(const SpriteChannel& ch,int guest) {
    if (!ch.member || !ch.member->bitmap || ch.member->bitmap->bitDepth<=1) return {};
    const auto& m=*ch.member;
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
    if (!ch.member || !ch.member->bitmap || id<1 || (!alt && id<RedX) || id>FighterCount) return {};
    const auto& m=*ch.member;
    auto key=std::tuple{id,alt,m.castLib,m.number};
    if (auto it=cache_.find(key);it!=cache_.end()) return it->second;
    if (id<=OriginalCount) return cache_[key]=alternatePalette(m,id);
    Key name=m.lowerName;
    if (!cels::usable(*m.bitmap)) return {};
    // Six of the damage masks are eight-bit black rectangles, so
    // bit depth alone cannot tell us which frames to draw.
    const Key rig=id==Slade?"cyborg":id==Blackfire?"starfire":id==RedX?"robin":"jinx";
    Key pose;
    if (name.starts_with("figure_still_")) {
        if (name.substr(Key("figure_still_").size())!=rig) return {};
        pose="still";
    } else {
        if (name.substr(0,name.find('_'))!=rig || name.size()<=rig.size()+3) return {};
        pose=name.substr(rig.size()+1);
        if (pose[pose.size()-3]!='_' || pose.back()<'0' || pose.back()>'9' ||
            pose[pose.size()-2]<'0' || pose[pose.size()-2]>'9' ||
            pose.starts_with("newfist_") || pose.starts_with("disc_") ||
            pose.starts_with("bomb_")) return {};
    }
    if (id==Slade && pose=="still") return cache_[key]=cels::sladeStill(m,alt,id);
    if (id==Slade) return cache_[key]=cels::slade(m,alt,pose,id);
    if (id==Blackfire) return cache_[key]=cels::blackfire(m,alt,pose,id);
    if (id==RedX) return cache_[key]=cels::red(m,alt,pose,id);
    if (id==Terra) return cache_[key]=cels::terra(m,alt,pose,id);
    return {};
}

std::shared_ptr<MemberData> Wardrobe::hideSoloLabel() {
    auto& m=cache_[{0,false,-2,0}];
    if (m) return m;
    m=std::make_shared<MemberData>();
    m->castLib=-90; m->number=1;
    m->type=MemberType::Bitmap;
    m->bitmap=std::make_shared<BitmapData>();
    auto& b=*m->bitmap;
    m->width=b.width=m->height=b.height=1;
    b.bitDepth=32;
    b.pixels={0xffffffffu};
    return m;
}

std::shared_ptr<MemberData> Wardrobe::closeup(int id,bool alt) {
    if (id<RedX || id>Slade) return {};
    auto& m=cache_[{id,alt,-3,0}];
    if (m) return m;
    constexpr int w=100,h=52;
    std::vector<Color> paint(w*h*16);
    Ink d(paint.data(),w*4,h*4,4);
    if (id==RedX) faces::red(d,alt);
    if (id==Blackfire) faces::blackfire(d,alt);
    if (id==Terra) faces::terra(d,alt);
    if (id==Slade) faces::slade(d,alt);
    m=std::make_shared<MemberData>();
    m->castLib=-id;
    m->number=-3;
    m->type=MemberType::Bitmap;
    m->bitmap=std::make_shared<BitmapData>();
    auto& b=*m->bitmap;
    m->width=b.width=w; m->height=b.height=h;
    b.bitDepth=32;
    b.pixels.resize(w*h);
    auto texture=std::make_shared<HdTexture>();
    texture->width=w*2; texture->height=h*2; texture->explicitAlpha=true;
    texture->pixels.resize(w*h*4);
    for(int y=0;y<h*2;++y) for(int x=0;x<w*2;++x) {
        const auto* point=paint.data()+y*w*8+x*2;
        texture->pixels[y*w*2+x]=cels::sample(point,w*4,2);
        if (!((x|y)&1)) b.pixels[y/2*w+x/2]=cels::sample(point,w*4,4);
    }
    b.texture=texture;
    return m;
}
} // namespace bb::versus
