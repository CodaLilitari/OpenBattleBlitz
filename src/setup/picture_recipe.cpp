#include "recipe.hpp"
#include "../third_party/stb_image_write.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace bb::setup {
namespace {

struct Stroke { double x, y, u, v; };

// Clockwise from the top, then the centre bar. These are original geometric
// glyphs. Identity, layout, aspect ratio and digit values come from the cast.
constexpr std::string_view segments[] = {
    "abcdef", "bc", "abdeg", "abcdg", "bcfg", "acdfg", "acdefg", "abc", "abcdefg", "abcdfg"
};

Bytes glyph(int digit, int width, int height, int scale, bool score) {
    const double radius = score ? 0.82 : 1.70;
    const double l = score ? 1.54 : 2.9, r = width-l;
    const double t = score ? 1.6 : 3.1, b = height-t, m = height/2.0;
    const Stroke bars[] = {{l,t,r,t}, {r,t,r,m}, {r,m,r,b}, {l,b,r,b},
                           {l,m,l,b}, {l,t,l,m}, {l,m,r,m}};
    std::vector<Stroke> strokes;
    if (digit == 1) {
        double x = width * 0.57;
        strokes = {{x,t,x,b}, {l,t+radius*1.6,x,t}, {l,b,r,b}};
    } else {
        for (char c : segments[digit]) strokes.push_back(bars[c-'a']);
    }
    auto coverage = [&](double x, double y) {
        int result = 0;
        for (const auto& s : strokes) {
            double u = x-s.x, v = y-s.y, dx = s.u-s.x, dy = s.v-s.y;
            double along = std::clamp((u*dx + v*dy) / std::max(1.e-6, dx*dx + dy*dy), 0.0, 1.0);
            double a = std::abs(u-along*dx), d = std::abs(v-along*dy);
            if (std::max(a,d) <= radius && a+d <= radius*1.28) return 2;
            if (!score && std::max(a,d) <= radius+1.10 && a+d <= (radius+1.10)*1.28) result = 1;
        }
        return result;
    };
    const int w = width * scale, h = height * scale;
    Bytes rgba;
    rgba.reserve(w*h*4);
    for (int iy = 0; iy < h; ++iy) {
        double pos = double(iy)/(h-1);
        using Color = std::array<double,3>;
        const Color base = score ? Color{std::nearbyint(217-48*pos), std::nearbyint(247-35*pos),
                                         std::nearbyint(88-68*pos)} : Color{19,25,3};
        const Color border{211,235,59};
        for (int ix = 0; ix < w; ++ix) {
            int ink = 0, outline = 0;
            for (int sy = 0; sy < 4; ++sy)
                for (int sx = 0; sx < 4; ++sx) {
                    int weight = coverage((ix+(sx+.5)/4)/scale, (iy+(sy+.5)/4)/scale);
                    ink += weight == 2;
                    outline += weight == 1;
                }
            for (int c = 0; c < 3; ++c) {
                double channel = outline ? (base[c]*ink + border[c]*outline)/(ink+outline) : base[c];
                rgba.push_back(uint8_t(std::nearbyint(channel)));
            }
            rgba.push_back(uint8_t(std::nearbyint(255.0*(ink+outline)/16)));
        }
    }
    Bytes png;
    auto append = [](void* ctx, void* data, int count) {
        auto& out = *static_cast<Bytes*>(ctx);
        auto start = static_cast<const uint8_t*>(data);
        out.insert(out.end(), start, start + count);
    };
    if (!stbi_write_png_to_func(append, &png, w, h, 4, rgba.data(), w*4))
        throw std::runtime_error("Could not encode scoreboard texture");
    return png;
}

} // namespace

void buildDigits(const GameData& game, const fs::path& output, int scale) {
    if (!game.referenceData || scale < 2 || scale > 4)
        throw std::runtime_error("Expected verified originals and 2x, 3x or 4x scale");
    std::string manifest = "OBB-TEXTURES-1 " + game.contentSha1 + " " + std::to_string(scale) + "\n";
    for (int i = 0; i < 20; ++i) {
        bool score = i < 10;
        int id = score ? (i == 0 ? 10 : i) : (105+i);
        auto m = game.findMember(id, 3);
        std::string_view prefix = score ? "hud_score_number_" : "hud_clock_num_";
        if (!m || m->castLib != 3 || !m->bitmap || !m->name.starts_with(prefix) ||
            m->name.size() != prefix.size()+1 || m->name.back() < '0' || m->name.back() > '9')
            throw std::runtime_error("Unexpected original scoreboard entry " + std::to_string(id));
        auto& image = *m->bitmap;
        auto png = glyph(m->name.back()-'0', image.width, image.height, scale, score);
        writeFile(output / ("3-" + std::to_string(id) + ".png"), png);
        manifest += "3 " + std::to_string(id) + "\n";
    }
    writeText(output / "textures.txt", manifest);
}

} // namespace bb::setup
