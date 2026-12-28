#include "art.hpp"
#include "../platform/pixel_font.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace bb::setup::ui {
namespace {

Color gradient(Color a, Color b, int i, int n) {
    Color result = 0;
    for (int shift : {0, 8, 16}) {
        auto x = (a >> shift) & 255, y = (b >> shift) & 255;
        result |= ((x * (n-i) + y * i) / n) << shift;
    }
    return result;
}

// Before import there is no movie to sample. Use the player's compact
// display alphabet for the chrome, leaving instructions and paths in
// native text. The same bounds and accessible labels drive both backends.
void caption(Canvas& c, Box box, std::string_view text, Color ink, Color bg,
             int height=19, bool center=true, int tracking=3) {
    namespace face = bb::ui::narrow;
    static const face::Alphabet small(7,15), normal(9,19), titleFace(10,22);
    const auto& font = height==15 ? small : height==22 ? titleFace : normal;
    const int advance = font.pitch+tracking;
    auto trim = [&](char ch) {
        if (ch==' ') return advance/2;
        return ch=='I' || ch=='i' || ch=='.' ? 4 : 0;
    };
    int width = -tracking;
    for (char ch : text) width += advance-trim(ch);
    int left = box.x+(center ? (box.w-width)/2 : 0);
    const int top = box.y+(box.h-font.height)/2;
    std::array<Color,17> shades{};
    for (int i=1; i<=16; ++i) shades[i]=gradient(bg,ink,i,16);
    for (char ch : text) {
        int inset=trim(ch)/2;
        auto index=face::alphabet.find(ch>='a' && ch<='z' ? char(ch-'a'+'A') : ch);
        if (index!=std::string_view::npos) for (int y=0; y<font.height; ++y) {
            auto row=&font.cover[(index*font.height+y)*font.pitch];
            for (int x=0,next; x<font.pitch; x=next) {
                next=x+1;
                while (next<font.pitch && row[next]==row[x]) ++next;
                if (row[x]) c.rect(left+x-inset,top+y,next-x,1,shades[row[x]]);
            }
        }
        left+=advance-trim(ch);
    }
}

void star(Canvas& c, int x, int y, int r) {
    c.poly(white, {{x,y-r},{x+2,y-2},{x+r,y},{x+2,y+2},{x,y+r},{x-2,y+2},{x-r,y},{x-2,y-2}});
}

// Hand-lettered angular title, in a 32 x 48 design grid. The same geometry
// is used on both platforms and no game fonts or images are needed.
void title(Canvas& c, int dx, int dy, Color light, Color yellow) {
    int x = 37+dx;
    Color ink = light;
    auto draw = [&](std::initializer_list<Point> path, bool counter = false) {
        std::array<Point, 24> points{};
        size_t n = 0;
        for (auto p : path)
            points[n++] = {x+p.x+(48-p.y)/4, 56+dy+(p.y*5)/4};
        c.polygon(counter ? 0x101638 : ink, std::span(points).first(n));
    };
    for (char ch : std::string_view("BATTLE BLITZ")) {
        switch (ch) {
        case ' ':
            ink = yellow;
            x += 16;
            continue;
        case 'B':
            draw({{0,0},{26,0},{33,7},{33,19},{28,23},{34,28},{34,41},{27,48},{0,48}});
            draw({{11,9},{22,9},{22,19},{11,19}}, true);
            draw({{11,28},{23,28},{23,39},{11,39}}, true);
            break;
        case 'A':
            draw({{0,48},{0,8},{8,0},{28,0},{35,7},{35,48},{23,48},{23,33},{12,33},{12,48}});
            draw({{12,10},{23,10},{23,23},{12,23}}, true);
            break;
        case 'T':
            draw({{0,0},{35,0},{35,11},{24,11},{24,48},{11,48},{11,11},{0,11}});
            break;
        case 'L':
            draw({{0,0},{13,0},{13,37},{32,37},{32,48},{0,48}});
            x -= 3;
            break;
        case 'E':
            draw({{0,0},{33,0},{33,10},{12,10},{12,19},{29,19},{29,29},{12,29},{12,38},{33,38},{33,48},{0,48}});
            break;
        case 'I':
            draw({{0,0},{13,0},{13,48},{0,48}});
            x -= 22;
            break;
        case 'Z':
            draw({{0,0},{36,0},{36,10},{15,38},{36,38},{36,48},{0,48},{0,38},{21,10},{0,10}});
            break;
        }
        x += 40;
    }
}

void skyline(Canvas& c) {
    for (int y = 0; y < 160; ++y)
        c.rect(0,y,width,1,gradient(0x131941,0x43306c,y,160));
    c.poly(0x3a2968, {{440,135},{525,0},{604,0}});
    c.poly(0x50347b, {{451,141},{676,0},{789,0}});
    c.poly(0x68488d, {{475,136},{800,12},{800,52}});
    for (int y = 0; y < 154; y += 9) {
        for (int x = (y%2)*4; x < 520; x += 9) {
            int d = 1+(x+y/2)%510/145;
            c.oval(x,y,d,d,0x533e83);
        }
    }
    c.oval(551,12,206,206,0xff8965);
    c.oval(558,19,192,192,0xffc251);
    for (int i = 0; i < 10; ++i)
        c.rect(550,65+i*10,207,1+i/3,0xe96a62);

    // Layers of rooftops, aerials and lit windows.
    for (int layer = 0; layer < 2; ++layer) {
        int x = 442, i = 0;
        while (x < width) {
            int w = (layer ? 27 : 15)+(i*37%18);
            int y = (layer ? 94 : 55)+((i+5*layer)*53%43);
            Color tower = layer ? 0x101b38 : 0x593669;
            if (x > 747 || (layer && i == 2)) y -= 37;
            c.rect(x,y,w,160-y,tower);
            c.rect(x+3,y-5,w/2,6,tower);
            if (i%3 == 0) {
                c.rect(x+6,y-20,2,17,tower);
                c.rect(x+6,y-22,2,2,0xffaf8d);
            }
            for (int j = 4; j < w-4; j += 7)
                for (int k = y+6; k < 150; k += 9)
                    if ((j*3+k+i)%5 < 2)
                        c.rect(x+j,k,3,4,layer ? 0x55a7bc : 0xd77c87);
            x += w+2;
            ++i;
        }
    }
    c.poly(0x141738, {{608,0},{700,0},{658,54},{701,44},{566,161},{609,89},{567,102}});
    c.poly(0x149bbc, {{616,0},{691,0},{642,63},{688,52},{572,157},{619,80},{579,94}});
    c.poly(mint, {{627,0},{691,0},{642,63},{688,52},{572,157},{629,75},{587,87}});
    c.poly(white, {{672,0},{691,0},{642,63},{629,66}});
    star(c,513,37,9);
    star(c,492,50,4);
    star(c,725,40,7);
    c.poly(night, {{0,154},{800,135},{800,225},{0,225}});
    c.poly(mint, {{0,152},{514,139},{491,145},{0,156}});
    c.poly(gold, {{545,139},{800,132},{800,136},{530,144}});

    for (int i = 0; i < 3; ++i)
        c.poly(0x6e559a, {{0,65+i*17},{49,69+i*17},{0,70+i*17}});
    title(c,4,7,0x080d21,0x080d21);
    title(c,2,4,0x34789b,0xe66042);
    title(c,0,0,white,gold);
    c.poly(mint, {{58,22},{149,22},{142,48},{51,48}});
    caption(c,{54,22,92,26},"OPEN",night,mint,19,true,8);
    for (int i = 0; i < 3; ++i) {
        int x = 156+i*11;
        c.poly(mint, {{x,22},{x+6,22},{x-1,48},{x-7,48}});
    }
}

void section(Canvas& c, int y, const char* number, const std::string& heading) {
    c.poly(0x194357, {{39,y},{72,y},{67,y+24},{34,y+24}});
    caption(c,{35,y,36,24},number,mint,0x194357,15);
    caption(c,{83,y-3,200,30},heading,white,night,22,false);
}

void screenIcon(Canvas& c, int x, int y, Color color) {
    c.rect(x,y,36,26,color);
    c.rect(x+3,y+3,30,20,night);
    c.rect(x+16,y+26,4,4,color);
    c.rect(x+9,y+30,18,3,color);
    c.poly(color, {{x+17,y+5},{x+25,y+5},{x+19,y+12},{x+24,y+12},
                   {x+13,y+21},{x+16,y+14},{x+11,y+14}});
}

void soundIcon(Canvas& c, int x, int y, Color color) {
    int i = 0;
    for (int h : {10,22,34,18,28,12}) {
        c.rect(x+i*6,y+17-h/2,4,h,color);
        ++i;
    }
}

void border(Canvas& c, Box b, Color color) {
    c.rect(b.x,b.y,b.w,2,color);
    c.rect(b.x,b.y+b.h-2,b.w,2,color);
    c.rect(b.x,b.y,2,b.h,color);
    c.rect(b.x+b.w-2,b.y,2,b.h,color);
}

} // namespace

std::string label(Control id, const State& state) {
    if (id == Play) return state.progress ? "Working..." : state.installed ? "Save and play" : labels[id];
    if (id == Picture || id == Sound) {
        bool enabled = (id == Picture ? state.options.picture : state.options.sound);
        return std::string(labels[id]) + (enabled ? " on" : " off");
    }
    return labels[id];
}

void backdrop(Canvas& c, const State& state, bool focused) {
    c.rect(0,0,width,height,night);
    skyline(c);
    section(c,179,"01","Original game");
    c.text({282,178,484,26},"Choose a ZIP or DCR movie, or drop the game folder here.",15,muted);
    c.rect(34,220,582,48,field);
    border(c,{34,220,582,48},focused ? mint : 0x445a79);
    section(c,293,"02","Enhancements");
    c.text({282,292,484,26},"Switch both off for the original picture and sound.",15,muted);

    if (state.progress < 0) {
        c.text({155,474,356,52},"Cancelling setup...",16,muted,true,true);
    } else if (state.progress) {
        c.rect(34,438,732,6,0x263751);
        c.rect(34,438,732*state.progress/100,6,mint);
        std::string status = state.progress < 12 ? "Verifying originals" :
            state.progress < 23 ? "Installing the game" : state.progress < 30 ? "Drawing the scoreboard" :
            state.progress < 93 ? "Building HD sound" : "Checking the installation";
        c.text({155,474,356,52},status+"  "+std::to_string(state.progress)+"%",16,mint,true,true);
    } else {
        if (!state.error.empty()) c.text({34,424,732,35},state.error,15,0xff9f95,true);
        else c.rect(34,446,732,1,0x2a3951);
        c.text({151,474,354,52},state.installed ? "Saved locally on this device." :
               "Your original files stay untouched.",15,muted,false,true);
    }
}

void button(Canvas& c, Control id, const State& state, bool hot, bool focused, bool down) {
    auto box = bounds[id];
    auto [x,y,w,h] = box;
    bool busy = state.progress != 0;
    c.rect(x,y,w,h,night);
    if (id == Picture || id == Sound) {
        bool picture = id == Picture, on = picture ? state.options.picture : state.options.sound;
        Color accent = picture ? mint : 0xc5a5ff;
        Color background = picture ? 0x11353f : 0x292446;
        Color bg = (on || down) ? background : hot ? 0x223551 : 0x17253e;
        c.rect(x,y,w,h,bg);
        border(c,box,(on || hot) ? accent : 0x2d4262);
        if (picture) screenIcon(c,x+19,y+25,accent);
        else soundIcon(c,x+19,y+25,accent);
        caption(c,{x+70,y+14,w-138,27},labels[id],white,bg,19,false);
        c.text({x+70,y+42,w-80,27},picture ? "Ink 2x + 20 scoreboard digits" :
               "135 sounds at 44.1 kHz",15,muted);
        int a = x+w-63, b = y+17;
        Color track = on ? accent : 0x465978;
        c.oval(a,b,22,22,track);
        c.rect(a+11,b,20,22,track);
        c.oval(a+20,b,22,22,track);
        c.oval(a+3+(on ? 20 : 0),b+3,16,16,on ? night : white);
    } else if (id == Play) {
        Color bg = busy ? 0x7f849a : down ? 0xffab37 : hot ? 0xffe982 : gold;
        c.poly(bg,{{x+10,y},{x+w,y},{x+w-10,y+h},{x,y+h}});
        caption(c,{x+12,y,w-54,h},label(id,state),night,bg,22, true,2);
        c.poly(night,{{x+w-43,y+17},{x+w-29,y+26},{x+w-43,y+35}});
    } else {
        bool browse = id == Browse;
        Color bg = hot || down ? 0x2c4961 : browse ? 0x1a354b : night;
        c.rect(x,y,w,h,bg);
        border(c,box,browse ? mint : 0x405372);
        caption(c,box,labels[id],browse ? mint : white,bg);
    }
    if (focused && (!busy || id == Cancel)) border(c,{x+4,y+4,w-8,h-8},id == Play ? night : white);
}

} // namespace bb::setup::ui
