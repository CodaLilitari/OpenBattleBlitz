#include "stage.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../third_party/stb_image_write.h"

namespace bb {

namespace {

// =========================================================================
// x87 FSIN/FCOS 66-bit pi reduction + Director sprite quad math
// (matches Dirapi FUN_6806dbdd / FUN_6806dc29 + Iml32 Ordinal_1082)
// =========================================================================
constexpr double kAngleK = 0.00017453292519943294;
constexpr double kPiHalf = 1.57079632679489661923;
// pi66/2 = 0x3.243F6A8885A308D3 / 2 split into exact Cody-Waite pieces
constexpr double kPi66Half1 = double(0x3243f6aULL) / 33554432.0;          // (0x3243f6a8885a308d3 >> 40) / 2^25
constexpr double kPi66Half2 = double(0x222168cULL) / 2251799813685248.0;  // ((... >> 14) & 0x3ffffff) / 2^51
constexpr double kPi66Half3 = double(0x08d3ULL) / 36893488147419103232.0; // (... & 0x3fff) / 2^65

void x87SinCos(double x, double& outS, double& outC) {
    double k = std::round(x / kPiHalf);
    double r = x - k * kPi66Half1 - k * kPi66Half2 - k * kPi66Half3;
    double s = std::sin(r);
    double c = std::cos(r);
    int q = (static_cast<int>(k) % 4 + 4) % 4;
    switch (q) {
        case 0: outS = s; outC = c; break;
        case 1: outS = c; outC = -s; break;
        case 2: outS = -s; outC = -c; break;
        default: outS = -c; outC = s; break;
    }
}

void computeQuadCorners(const LRect& r, double cx, double cy, int rot100, int skew100, double out[8]) {
    double a = double(rot100 % 36000) * kAngleK;
    double ab = a + double(skew100 % 36000) * kAngleK;
    double sa, ca, sab, cab;
    x87SinCos(a, sa, ca);
    x87SinCos(ab, sab, cab);
    const double pts[4][2] = {
        {double(r.left), double(r.top)},
        {double(r.right), double(r.top)},
        {double(r.right), double(r.bottom)},
        {double(r.left), double(r.bottom)},
    };
    for (int i = 0; i < 4; ++i) {
        double x = pts[i][0] + (-cx);
        double y = pts[i][1] + (-cy);
        out[i * 2 + 0] = x * ca - y * sab + cx;
        out[i * 2 + 1] = y * cab + x * sa + cy;
    }
}

LRect computeQuadBounds(const LRect& r, double cx, double cy, int rot100, int skew100) {
    double q[8];
    computeQuadCorners(r, cx, cy, rot100, skew100, q);
    double minX = 2147483647.0, minY = 2147483647.0;
    double maxX = -2147483648.0, maxY = -2147483648.0;
    for (int i = 0; i < 8; i += 2) {
        if (q[i] < minX) minX = q[i];
        if (q[i] > maxX) maxX = q[i];
        if (q[i + 1] < minY) minY = q[i + 1];
        if (q[i + 1] > maxY) maxY = q[i + 1];
    }
    auto lo = [](double v) -> int32_t {
        double tr = std::trunc(v);
        int32_t iv = static_cast<int32_t>(tr);
        return (v != tr && iv < 0) ? (iv - 1) : iv;
    };
    auto hi = [](double v) -> int32_t {
        double tr = std::trunc(v);
        int32_t iv = static_cast<int32_t>(tr);
        return (v != tr && iv >= 0) ? (iv + 1) : iv;
    };
    return LRect(lo(minX), lo(minY), hi(maxX), hi(maxY));
}

inline void scoreSpriteSize(const MemberData* m, int stW, int stH, bool stretch, int& outW, int& outH) {
    if (!m) { outW = stW; outH = stH; return; }
    bool intrinsic = (m->type == MemberType::Bitmap || m->type == MemberType::FilmLoop);
    if (intrinsic && !stretch) {
        outW = m->width;
        outH = m->height;
    } else {
        outW = stW ? stW : m->width;
        outH = stH ? stH : m->height;
    }
}

inline uint8_t mixCh(int sv, int dv, int L) {
    return static_cast<uint8_t>(dv + (((sv - dv) * L) >> 8));
}

inline uint32_t blendPixel(uint32_t src, uint32_t dst, int L) {
    uint32_t r = mixCh((src >> 16) & 0xFF, (dst >> 16) & 0xFF, L);
    uint32_t g = mixCh((src >> 8) & 0xFF, (dst >> 8) & 0xFF, L);
    uint32_t b = mixCh(src & 0xFF, dst & 0xFF, L);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

inline uint32_t composePixel(uint32_t src, uint32_t dst, int ink, int blendRaw) {
    if (ink == kInkNotGhost) {
        return 0xFF000000u | ((dst | src) & 0x00FFFFFFu);
    }
    if (ink == kInkDarkest) {
        uint32_t r = std::min((src >> 16) & 0xFFu, (dst >> 16) & 0xFFu);
        uint32_t g = std::min((src >> 8) & 0xFFu, (dst >> 8) & 0xFFu);
        uint32_t b = std::min(src & 0xFFu, dst & 0xFFu);
        uint32_t dark = 0xFF000000u | (r << 16) | (g << 8) | b;
        return blendRaw > 0 ? blendPixel(dark, dst, blendRawToLevel(blendRaw)) : dark;
    }
    if (ink == kInkDarken && blendRaw == 0) {
        uint32_t r = (((src >> 16) & 0xFFu) * ((dst >> 16) & 0xFFu)) / 255u;
        uint32_t g = (((src >> 8) & 0xFFu) * ((dst >> 8) & 0xFFu)) / 255u;
        uint32_t b = ((src & 0xFFu) * (dst & 0xFFu)) / 255u;
        return 0xFF000000u | (r << 16) | (g << 8) | b;
    }
    if (blendRaw > 0) {
        return blendPixel(src, dst, blendRawToLevel(blendRaw));
    }
    return src | 0xFF000000u;
}

// =========================================================================
// Minimal 5x7 ASCII font for Director field/text members ("FPS", "Play Again")
// =========================================================================
const uint8_t* glyph5x7(char ch) {
    static const uint8_t kBlank[7] = {0, 0, 0, 0, 0, 0, 0};
    static const struct { char c; uint8_t rows[7]; } kFont[] = {
        {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
        {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
        {'2', {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}},
        {'3', {0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E}},
        {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
        {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
        {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
        {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
        {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
        {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
        {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}},
        {':', {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}},
        {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
        {'/', {0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10}},
        {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
        {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
        {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
        {'D', {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}},
        {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
        {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
        {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}},
        {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
        {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}},
        {'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
        {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
        {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
        {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
        {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
        {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
        {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
        {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}},
        {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
        {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
        {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
        {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
        {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
        {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}},
        {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
        {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}},
        {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
    };
    char up = (ch >= 'a' && ch <= 'z') ? char(ch - ('a' - 'A')) : ch;
    for (const auto& g : kFont) {
        if (g.c == up) return g.rows;
    }
    return kBlank;
}

// =========================================================================
// Director 16.16 affine texture-mapped quad rasterizer (Iml32 Ordinal_1634)
// =========================================================================
struct QuadSpan {
    int y, x0, x1;
    int32_t u, du, v, dv;
};

struct QuadEdge {
    int dir = 1, count = 0, start = 0, end = 0;
    int32_t u = 0, v = 0, du = 0, dv = 0;
    int x = 0, step = 0, xdir = 1, err = 0, rem = 0, denom = 1;
};

inline int32_t fixMul(int32_t a, int32_t b) {
    return static_cast<int32_t>((int64_t(a) * int64_t(b) + 0x8000ll) >> 16);
}

void buildQuadSpans(const double quad[8], int srcW, int srcH, const IRect& clip, std::vector<QuadSpan>& out) {
    out.clear();
    int32_t X[4], Y[4];
    for (int i = 0; i < 4; ++i) {
        double qx = std::clamp(quad[i * 2 + 0], -32000.0, 32000.0);
        double qy = std::clamp(quad[i * 2 + 1], -32000.0, 32000.0);
        X[i] = static_cast<int32_t>(std::trunc((qx + 0.5) * 65536.0 + 0.5));
        Y[i] = static_cast<int32_t>(std::trunc((qy + 0.5) * 65536.0 + 0.5));
    }
    const int32_t SU[4] = {0, srcW << 16, srcW << 16, 0};
    const int32_t SV[4] = {0, 0, srcH << 16, srcH << 16};

    int top = 0, bottom = 0;
    int32_t minY = 0x7D000000, maxY = -0x7D000000;
    for (int i = 0; i < 4; ++i) {
        if (Y[i] < minY) { minY = Y[i]; top = i; }
        if (Y[i] > maxY) { maxY = Y[i]; bottom = i; }
    }

    auto setup = [&](QuadEdge& e, int start) -> bool {
        if (start == bottom) return false;
        do {
            int next = e.dir + start;
            if (next >= 4) next = 0;
            else if (next < 0) next = 3;
            int n = (Y[next] - Y[start] + 0xFFFF) >> 16;
            e.count = n;
            if (n > 0) {
                e.end = next;
                e.start = start;
                e.u = SU[start];
                e.v = SV[start];
                e.du = (SU[next] - e.u) / n;
                e.dv = (SV[next] - e.v) / n;
                e.x = X[start] >> 16;
                int d = (X[next] - X[start]) >> 16;
                if (d < 0) {
                    e.xdir = -1;
                    d = -d;
                    e.err = 1 - n;
                    e.step = -(d / n);
                } else {
                    e.xdir = 1;
                    e.step = d / n;
                    e.err = 0;
                }
                e.denom = n;
                e.rem = d % n;
                return true;
            }
            start = next;
        } while (start != bottom);
        return false;
    };

    auto step = [&](QuadEdge& e) -> bool {
        --e.count;
        if (e.count == 0) return setup(e, e.end);
        e.u += e.du;
        e.v += e.dv;
        int x0 = e.x;
        e.x = x0 + e.step;
        e.err += e.rem;
        if (e.err > 0) {
            e.x = e.xdir + x0 + e.step;
            e.err -= e.denom;
        }
        return true;
    };

    QuadEdge A; A.dir = 1;
    QuadEdge B; B.dir = -1;
    int row = minY >> 16;
    if (!setup(A, top) || !setup(B, top)) return;
    while (row < clip.top) {
        ++row;
        if (!step(A) || !step(B)) return;
    }
    for (int rows = clip.bottom - row; rows > 0; --rows) {
        const QuadEdge& Le = (A.x < B.x) ? A : B;
        const QuadEdge& Re = (A.x < B.x) ? B : A;
        int xl = Le.x, xr = Re.x;
        if (xr != xl && clip.left < xr && xl < clip.right) {
            int32_t u = Le.u, v = Le.v;
            int w = xr - xl;
            int32_t du = (Re.u - u) / w;
            int32_t dv = (Re.v - v) / w;
            bool v23 = (Le.start == 2 || Le.start == 3);
            int32_t hv = (v23 && dv == 0) ? Le.dv : dv;
            if (v23 && hv == 0) v -= 0x8000;
            else v += hv / 2;
            bool u12 = (Le.start == 1 || Le.start == 2);
            int32_t hu = (u12 && du == 0) ? Le.du : du;
            if (u12 && hu == 0) u -= 0x8000;
            else u += hu / 2;
            if (xl < clip.left) {
                u += fixMul(du, (clip.left - xl) << 16);
                v += fixMul(dv, (clip.left - xl) << 16);
                xl = clip.left;
            }
            if (clip.right < xr) xr = clip.right;
            if (u >= 0 && v >= 0 && u < SU[2] && v < SV[2]) {
                out.push_back({row, xl, xr, u, du, v, dv});
            }
        }
        ++row;
        if (!step(A) || !step(B)) return;
    }
}

} // namespace

// =========================================================================
// SpriteChannel
// =========================================================================
LRect SpriteChannel::drawRect() const {
    if (!member) return LRect(locH, locV, locH + width, locV + height);
    double sx = member->width ? double(width) / double(member->width) : 1.0;
    double sy = member->height ? double(height) / double(member->height) : 1.0;
    double left = flipH ? (double(locH) - double(member->width - member->regX) * sx)
                        : (double(locH) - double(member->regX) * sx);
    double top = flipV ? (double(locV) - double(member->height - member->regY) * sy)
                       : (double(locV) - double(member->regY) * sy);
    int32_t il = static_cast<int32_t>(std::floor(left + 0.5));
    int32_t it = static_cast<int32_t>(std::floor(top + 0.5));
    return LRect(il, it, il + width, it + height);
}

LRect SpriteChannel::baseRect() const {
    if (!member) return LRect(locH, locV, locH + width, locV + height);
    double sx = member->width ? double(width) / double(member->width) : 1.0;
    double sy = member->height ? double(height) / double(member->height) : 1.0;
    int32_t left = static_cast<int32_t>(std::floor(double(locH) - double(member->regX) * sx + 0.5));
    int32_t top = static_cast<int32_t>(std::floor(double(locV) - double(member->regY) * sy + 0.5));
    return LRect(left, top, left + width, top + height);
}

bool SpriteChannel::getTransform(int& rot100, int& skew100) const {
    if (!member || member->type != MemberType::Bitmap) return false;
    rot100 = static_cast<int>(std::llround(rotation * 100.0));
    skew100 = 0;
    if (flipH) { rot100 += 18000; skew100 += 18000; }
    if (flipV) { skew100 += 18000; }
    return (rot100 % 36000 != 0) || (skew100 % 36000 != 0);
}

bool SpriteChannel::getQuad(double out[8]) const {
    if (width == 0 || height == 0) return false;
    int rot100 = 0, skew100 = 0;
    if (!getTransform(rot100, skew100)) return false;
    computeQuadCorners(baseRect(), double(locH), double(locV), rot100, skew100, out);
    return true;
}

LRect SpriteChannel::computeRect() const {
    if (width == 0) return LRect(locH, locV, locH, locV);
    LRect base = baseRect();
    if (height == 0) return base;
    int rot100 = 0, skew100 = 0;
    if (getTransform(rot100, skew100)) {
        return computeQuadBounds(base, double(locH), double(locV), rot100, skew100);
    }
    return base;
}

LRect SpriteChannel::getRect() const {
    if (hasRectCache && rectCache.width() != 0 && rectCache.height() != 0) return rectCache;
    return computeRect();
}

void SpriteChannel::refreshRect() {
    rectCache = computeRect();
    hasRectCache = true;
}

// =========================================================================
// Stage
// =========================================================================
Stage::Stage(const GameData* game) {
    reset(game);
}

void Stage::reset(const GameData* game) {
    costume_ = {};
    game_ = game;
    width_ = game ? game->score.stageWidth : 600;
    height_ = game ? game->score.stageHeight : 400;
    bgColor_ = game ? game->score.stageBgColor : 0xFF000000u;
    firstRender_ = true;
    fb_.assign(size_t(width_) * height_, bgColor_);
    scale_ = game ? game->textureScale : 1;
    artwork_.assign(scale_ > 1 ? fb_.size()*scale_*scale_ : 0, bgColor_);
    covered_.assign(scale_ > 1 ? fb_.size() : 0, 0);
    drawnState_.clear();
    loopStates_.clear();
    updList_.clear();
    lastRegion_.clear();
    immediateDepth_ = 0;
    stagePalette_.clear();
    drawnPalette_.clear();
    for (int i = 0; i <= kChannelCount; ++i) {
        channels_[i] = SpriteChannel{};
        channels_[i].spriteNum = i;
        channels_[i].locZ = i;
    }
}

void Stage::setBgColor(uint32_t argb) {
    bgColor_ = argb | 0xFF000000u;
    invalidateStage();
}

SpriteChannel& Stage::sprite(int n) {
    if (n < 0 || n > kChannelCount) return channels_[0];
    return channels_[n];
}

const SpriteChannel& Stage::sprite(int n) const {
    if (n < 0 || n > kChannelCount) return channels_[0];
    return channels_[n];
}

void Stage::setMember(int ch, std::shared_ptr<MemberData> m) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("member");
    bool changed = (s.member != m);
    s.member = std::move(m);
    if (changed) {
        s.loopFrame = 1;
        s.loopShown = false;
    }
    if (!s.stretched || s.width == 0 || s.height == 0) {
        s.width = s.member ? s.member->width : 0;
        s.height = s.member ? s.member->height : 0;
        s.stretched = false;
    }
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setLoc(int ch, double h, double v) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("loc");
    s.locH = lingoInteger(h);
    if (immediateDepth_ > 0) syncChannel(ch);
    s.locV = lingoInteger(v);
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setLocH(int ch, double h) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("loc");
    s.locH = lingoInteger(h);
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setLocV(int ch, double v) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("loc");
    s.locV = lingoInteger(v);
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setWidth(int ch, double w) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("size");
    s.width = lingoInteger(w);
    int mw = s.member ? s.member->width : 0;
    int mh = s.member ? s.member->height : 0;
    s.stretched = (s.width != mw || s.height != mh);
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setHeight(int ch, double h) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("size");
    s.height = lingoInteger(h);
    int mw = s.member ? s.member->width : 0;
    int mh = s.member ? s.member->height : 0;
    s.stretched = (s.width != mw || s.height != mh);
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setRect(int ch, const LRect& r) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) {
        s.overridden.insert("size");
        s.overridden.insert("loc");
    }
    s.width = r.width();
    s.height = r.height();
    s.stretched = true;
    int mw = s.member ? s.member->width : 0;
    int mh = s.member ? s.member->height : 0;
    int rx = s.member ? s.member->regX : 0;
    int ry = s.member ? s.member->regY : 0;
    double sx = mw ? double(s.width) / double(mw) : 1.0;
    double sy = mh ? double(s.height) / double(mh) : 1.0;
    s.locH = lingoInteger(double(r.left) + double(rx) * sx);
    s.locV = lingoInteger(double(r.top) + double(ry) * sy);
    s.refreshRect();
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setInk(int ch, int ink) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("ink");
    s.ink = ink;
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setBlend(int ch, int pct) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("blend");
    s.blend = pct;
    s.blendRaw = blendPctToRaw(pct);
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setVisible(int ch, bool vis) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("visible");
    bool changed = (s.visible != vis);
    s.visible = vis;
    if (immediateDepth_ > 0) syncChannel(ch);
    if (changed) {
        auto it = drawnState_.find(ch);
        if (it != drawnState_.end() && s.isPresent()) {
            addUpdateRect({it->second.rect.left, it->second.rect.top,
                           it->second.rect.right, it->second.rect.bottom}, 0);
        }
    }
}

void Stage::setFlipH(int ch, bool f) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("flip");
    s.flipH = f;
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setFlipV(int ch, bool f) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("flip");
    s.flipV = f;
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setLocZ(int ch, int z) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("locZ");
    s.locZ = z;
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setRotation(int ch, double rot) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.scoreActive) s.overridden.insert("rotation");
    s.rotation = rot;
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setForeColor(int ch, uint32_t argb) {
    if (ch <= 0 || ch > kChannelCount) return;
    channels_[ch].foreColor = argb | 0xFF000000u;
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setBackColor(int ch, uint32_t argb) {
    if (ch <= 0 || ch > kChannelCount) return;
    channels_[ch].backColor = argb | 0xFF000000u;
    if (immediateDepth_ > 0) syncChannel(ch);
}

void Stage::setPuppet(int ch, bool p) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.puppet && !p) {
        s.overridden.clear();
        s.released = true;
    }
    s.puppet = p;
}

void Stage::tellGo(int ch, int frame) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    s.loopFrame = std::max(1, frame);
    s.loopShown = true;
    syncFilmLoop(ch);
}

void Stage::applyScore(int ch, const SpriteState& st, bool newSpan) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.puppet) return;
    s.released = false;
    s.scoreActive = false;
    if (newSpan) {
        s.overridden.clear();
        s.locZ = s.spriteNum;
    }
    auto m = (game_ && st.member > 0) ? game_->findMember(st.member, st.castLib) : nullptr;
    if (!s.overridden.count("member")) {
        if (s.member != m) {
            s.loopFrame = 1;
            s.loopShown = false;
        }
        s.member = m;
    }
    if (!s.overridden.count("loc")) {
        s.locH = st.locH;
        s.locV = st.locV;
    }
    if (!s.overridden.count("size")) {
        int w = 0, h = 0;
        scoreSpriteSize(s.member.get(), st.width, st.height, st.stretch, w, h);
        s.width = w;
        s.height = h;
        int mw = s.member ? s.member->width : 0;
        int mh = s.member ? s.member->height : 0;
        s.stretched = (w != mw || h != mh);
    }
    if (!s.overridden.count("ink")) s.ink = st.ink;
    if (!s.overridden.count("blend")) {
        s.blend = st.blend;
        s.blendRaw = st.blendRaw;
    }
    if (!s.overridden.count("flip")) {
        s.flipH = st.flipH;
        s.flipV = st.flipV;
    }
    if (!s.overridden.count("rotation")) s.rotation = st.rotation;
    s.foreColor = st.foreColor;
    s.backColor = st.backColor;
    s.scoreActive = true;
}

void Stage::applyScoreDelta(int ch, const SpriteState& prev, const SpriteState& cur) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    if (s.puppet) return;
    bool memChanged = (prev.castLib != cur.castLib || prev.member != cur.member);
    if (memChanged) {
        auto m = (game_ && cur.member > 0) ? game_->findMember(cur.member, cur.castLib) : nullptr;
        if (s.member != m) { s.loopFrame = 1; s.loopShown = false; }
        s.member = m;
    }
    if (prev.locH != cur.locH || prev.locV != cur.locV) {
        s.locH = cur.locH;
        s.locV = cur.locV;
    }
    if (memChanged || prev.width != cur.width || prev.height != cur.height || prev.stretch != cur.stretch) {
        int w = 0, h = 0;
        scoreSpriteSize(s.member.get(), cur.width, cur.height, cur.stretch, w, h);
        s.width = w;
        s.height = h;
        int mw = s.member ? s.member->width : 0;
        int mh = s.member ? s.member->height : 0;
        s.stretched = (w != mw || h != mh);
    }
    if (prev.ink != cur.ink) s.ink = cur.ink;
    if (prev.blend != cur.blend || prev.blendRaw != cur.blendRaw) {
        s.blend = cur.blend;
        s.blendRaw = cur.blendRaw;
    }
    if (prev.flipH != cur.flipH || prev.flipV != cur.flipV) {
        s.flipH = cur.flipH;
        s.flipV = cur.flipV;
    }
    if (prev.rotation != cur.rotation) s.rotation = cur.rotation;
    if (prev.foreColor != cur.foreColor || prev.backColor != cur.backColor) {
        s.foreColor = cur.foreColor;
        s.backColor = cur.backColor;
    }
    s.overridden.clear();
}

void Stage::clearScore(int ch) {
    if (ch <= 0 || ch > kChannelCount) return;
    auto& s = channels_[ch];
    s.released = false;
    s.scoreActive = false;
    s.overridden.clear();
    s.member.reset();
    s.width = 0;
    s.height = 0;
    s.locZ = s.spriteNum;
    s.rotation = 0.0;
    s.foreColor = 0xFF000000u;
    s.backColor = 0xFFFFFFFFu;
}

void Stage::advanceFilmLoops() {
    for (int ch = 1; ch <= kChannelCount; ++ch) {
        auto& s = channels_[ch];
        if (!s.isPresent() || !s.visible || !s.member || !s.member->filmLoop) continue;
        if (!s.loopShown) {
            s.loopShown = true;
            continue;
        }
        const auto& fl = *s.member->filmLoop;
        if (s.loopFrame < fl.frameCount) ++s.loopFrame;
        else if (fl.loops) s.loopFrame = 1;
    }
}

void Stage::refreshAllRects() {
    for (int ch = 1; ch <= kChannelCount; ++ch) {
        if (channels_[ch].member) channels_[ch].refreshRect();
    }
}

// =========================================================================
// Update region (dirty rects with Director slop-20 merge)
// =========================================================================
void Stage::addUpdateRect(const IRect& r, int slop) {
    if (r.empty()) return;
    IRect c{
        std::max(0, r.left),
        std::max(0, r.top),
        std::min(width_, r.right),
        std::min(height_, r.bottom),
    };
    if (c.empty()) return;
    int L = c.left - slop, T = c.top - slop, R = c.right + slop, B = c.bottom + slop;
    int hit = -1;
    for (size_t i = 0; i < updList_.size(); ++i) {
        auto& p = updList_[i];
        if (p.left < R && L < p.right && p.top < B && T < p.bottom) {
            if (hit < 0) {
                p.left = std::min(p.left, c.left);
                p.top = std::min(p.top, c.top);
                p.right = std::max(p.right, c.right);
                p.bottom = std::max(p.bottom, c.bottom);
                hit = static_cast<int>(i);
            } else {
                auto& d = updList_[size_t(hit)];
                d.left = std::min(d.left, p.left);
                d.top = std::min(d.top, p.top);
                d.right = std::max(d.right, p.right);
                d.bottom = std::max(d.bottom, p.bottom);
                updList_.erase(updList_.begin() + ptrdiff_t(i));
                // Intentional: match Director's loop index advance skipping shifted slot
            }
        }
    }
    if (hit < 0) updList_.push_back(c);
}

std::string Stage::channelKey(const SpriteChannel& s, const LRect& r) const {
    char buf[256];
    uint32_t bv = (s.member && s.member->bitmap) ? s.member->bitmap->version : 0;
    std::snprintf(buf, sizeof(buf), "%d:%d:%u:%u|%d,%d,%d,%d|%dx%d|%d|%d|%d|%d%d|%.4g|%d|%08x|%08x",
                  s.member ? s.member->castLib : 0,
                  s.member ? s.member->number : 0,
                  s.member ? s.member->version : 0u,
                  bv,
                  r.left, r.top, r.right, r.bottom,
                  s.width, s.height, s.ink, s.blendRaw, s.blend,
                  s.flipH ? 1 : 0, s.flipV ? 1 : 0, s.rotation, s.locZ,
                  s.foreColor, s.backColor);
    std::string k(buf);
    if (s.member && (s.member->type == MemberType::Field || s.member->type == MemberType::Text ||
                     s.member->type == MemberType::Button)) {
        k.push_back('|');
        k += s.member->textData.text;
    }
    return k;
}

std::unordered_map<int, Stage::LoopSub> Stage::loopSubs(const MemberData& m, int f, int ox, int oy) const {
    std::unordered_map<int, LoopSub> out;
    if (!m.filmLoop || !game_) return out;
    const auto& fl = *m.filmLoop;
    int fc = std::max(1, fl.frameCount);
    int frame = ((std::max(1, f) - 1) % fc) + 1;
    std::vector<const SpriteSpan*> spans;
    spans.reserve(fl.sprites.size());
    for (const auto& sp : fl.sprites) spans.push_back(&sp);
    std::sort(spans.begin(), spans.end(), [](const SpriteSpan* a, const SpriteSpan* b) {
        return a->channel < b->channel;
    });

    for (const SpriteSpan* sp : spans) {
        if (out.count(sp->channel)) continue;
        const SpriteState* st = nullptr;
        for (const auto& x : sp->states) {
            if (frame >= x.from && frame <= x.to) { st = &x; break; }
        }
        if (!st || st->member == 0) continue;
        auto sub = game_->findMember(st->member, st->castLib);
        if (!sub || sub->type == MemberType::Empty) continue;
        int w = 0, h = 0;
        scoreSpriteSize(sub.get(), st->width, st->height, st->stretch, w, h);
        LRect r;
        if (w == 0) {
            r = LRect(st->locH, st->locV, st->locH, st->locV);
        } else {
            double sx = sub->width ? double(w) / double(sub->width) : 1.0;
            double sy = sub->height ? double(h) / double(sub->height) : 1.0;
            int32_t left = static_cast<int32_t>(std::floor(double(st->locH) - double(sub->regX) * sx + 0.5));
            int32_t top = static_cast<int32_t>(std::floor(double(st->locV) - double(sub->regY) * sy + 0.5));
            r = LRect(left, top, left + w, top + h);
            int rot = static_cast<int>(std::llround(st->rotation * 100.0));
            int skew = 0;
            if (st->flipH) { rot += 18000; skew += 18000; }
            if (st->flipV) { skew += 18000; }
            if (sub->type == MemberType::Bitmap && h != 0 && ((rot % 36000) != 0 || (skew % 36000) != 0)) {
                r = computeQuadBounds(r, double(st->locH), double(st->locV), rot, skew);
            }
        }
        char kbuf[160];
        std::snprintf(kbuf, sizeof(kbuf), "%d:%d|%d,%d|%dx%d:%d|%d|%d|%d%d|%.4g|%08x|%08x",
                      st->castLib, st->member, st->locH, st->locV,
                      st->stretch ? st->width : 0, st->stretch ? st->height : 0, st->stretch ? 1 : 0,
                      st->ink, st->blendRaw, st->flipH ? 1 : 0, st->flipV ? 1 : 0,
                      st->rotation, st->foreColor, st->backColor);
        out[sp->channel] = {std::string(kbuf), {r.left + ox, r.top + oy, r.right + ox, r.bottom + oy}};
    }
    return out;
}

void Stage::syncLoopChannel(const SpriteChannel& s, const LRect& r) {
    const auto& fl = *s.member->filmLoop;
    int ox = r.left - fl.rectLeft;
    int oy = r.top - fl.rectTop;
    auto it = loopStates_.find(s.spriteNum);
    if (it == loopStates_.end() || it->second.member != s.member) {
        auto local = loopSubs(*s.member, s.loopFrame, 0, 0);
        for (const auto& [ch, sub] : local) addUpdateRect(sub.rect, 20);
        auto stg = loopSubs(*s.member, s.loopFrame, ox, oy);
        if (ox != 0 || oy != 0) {
            for (const auto& [ch, sub] : local) {
                addUpdateRect(sub.rect, 0);
                auto sit = stg.find(ch);
                if (sit != stg.end()) addUpdateRect(sit->second.rect, 0);
            }
        }
        for (const auto& [ch, sub] : stg) addUpdateRect(sub.rect, 0);
        loopStates_[s.spriteNum] = {s.member, ox, oy, s.loopFrame, std::move(stg)};
        return;
    }
    auto& ls = it->second;
    if (ox == ls.ox && oy == ls.oy) return;
    auto stg = loopSubs(*s.member, ls.frame, ox, oy);
    if (ox != 0 || oy != 0 || ls.ox != 0 || ls.oy != 0) {
        for (const auto& [ch, sub] : ls.subs) {
            addUpdateRect(sub.rect, 0);
            auto sit = stg.find(ch);
            if (sit != stg.end()) addUpdateRect(sit->second.rect, 0);
        }
    }
    for (const auto& [ch, sub] : stg) addUpdateRect(sub.rect, 0);
    ls.ox = ox;
    ls.oy = oy;
    ls.subs = std::move(stg);
}

void Stage::syncChannel(int ch) {
    if (ch <= 0 || ch > kChannelCount) return;
    syncChannel(ch,channels_[ch]);
}

void Stage::syncChannel(int ch, const SpriteChannel& s) {
    auto pit = drawnState_.find(ch);
    if (!s.isPresent()) {
        if (pit != drawnState_.end()) {
            addUpdateRect({pit->second.rect.left, pit->second.rect.top,
                           pit->second.rect.right, pit->second.rect.bottom}, 0);
            drawnState_.erase(pit);
        }
        loopStates_.erase(ch);
        return;
    }
    LRect r = s.computeRect();
    std::string key = channelKey(s, r);
    if (pit != drawnState_.end() && pit->second.key == key && pit->second.visible == s.visible) return;
    if (pit != drawnState_.end()) {
        IRect pr{pit->second.rect.left, pit->second.rect.top, pit->second.rect.right, pit->second.rect.bottom};
        addUpdateRect(pr, 0);
        if (pit->second.visible && !s.visible) addUpdateRect(pr, 0);
    }
    if (s.member && s.member->filmLoop) {
        syncLoopChannel(s, r);
    } else {
        loopStates_.erase(ch);
        addUpdateRect({r.left, r.top, r.right, r.bottom}, 20);
    }
    drawnState_[ch] = {std::move(key), r, s.visible};
}

void Stage::syncAllChannels() {
    for (int ch = 1; ch <= kChannelCount; ++ch) syncChannel(ch);
}

void Stage::syncFilmLoop(int ch) {
    auto it = loopStates_.find(ch);
    if (it == loopStates_.end()) return;
    const auto& s = channels_[ch];
    auto& ls = it->second;
    if (s.member != ls.member || !s.isPresent()) {
        loopStates_.erase(it);
        return;
    }
    if (s.loopFrame == ls.frame) return;
    auto next = loopSubs(*ls.member, s.loopFrame, ls.ox, ls.oy);
    std::vector<int> chans;
    for (const auto& [k, _] : ls.subs) chans.push_back(k);
    for (const auto& [k, _] : next) if (!ls.subs.count(k)) chans.push_back(k);
    std::sort(chans.begin(), chans.end());
    for (int c : chans) {
        auto oit = ls.subs.find(c);
        auto nit = next.find(c);
        if (oit != ls.subs.end() && nit != next.end() && oit->second.key == nit->second.key) continue;
        if (oit != ls.subs.end()) addUpdateRect(oit->second.rect, 0);
        if (nit != next.end()) addUpdateRect(nit->second.rect, 20);
    }
    ls.frame = s.loopFrame;
    ls.subs = std::move(next);
}

void Stage::syncFilmLoops() {
    for (int ch = 1; ch <= kChannelCount; ++ch) syncFilmLoop(ch);
}

void Stage::setStagePalette(const std::string& key) {
    stagePalette_ = key;
}

void Stage::invalidateStage() {
    addUpdateRect({0, 0, width_, height_}, 0);
}

// =========================================================================
// Hit testing
// =========================================================================
bool Stage::spriteHit(const SpriteChannel& s, int x, int y) const {
    if (!s.visible || !s.isPresent() || !s.member) return false;
    LRect r = s.drawRect();
    if (x < r.left || x >= r.right || y < r.top || y >= r.bottom) return false;
    if (s.member->type == MemberType::Bitmap && s.member->bitmap &&
        (s.ink == kInkMatte || s.ink == kInkBgTransparent)) {
        const auto& bmp = *s.member->bitmap;
        int dw = r.width(), dh = r.height();
        if (dw <= 0 || dh <= 0 || bmp.width <= 0 || bmp.height <= 0) return false;
        int sx = ((x - r.left) * bmp.width) / dw;
        int sy = ((y - r.top) * bmp.height) / dh;
        if (s.flipH) sx = bmp.width - 1 - sx;
        if (s.flipV) sy = bmp.height - 1 - sy;
        if (sx < 0 || sx >= bmp.width || sy < 0 || sy >= bmp.height) return false;
        size_t idx = size_t(sy) * bmp.width + sx;
        if (s.ink == kInkBgTransparent) {
            return (bmp.pixels[idx] & 0x00FFFFFFu) != (bmp.keyColorRGB & 0x00FFFFFFu);
        } else {
            const auto& mask = bmp.getMatteMask();
            return idx < mask.size() && mask[idx] != 0;
        }
    }
    return true;
}

int Stage::spriteAt(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return 0;
    std::vector<const SpriteChannel*> order;
    for (int ch = 1; ch <= kChannelCount; ++ch) {
        const auto& s = channels_[ch];
        if (s.visible && s.isPresent()) order.push_back(&s);
    }
    std::sort(order.begin(), order.end(), [](const SpriteChannel* a, const SpriteChannel* b) {
        if (a->locZ != b->locZ) return a->locZ > b->locZ;
        return a->spriteNum > b->spriteNum;
    });
    for (const SpriteChannel* s : order) {
        if (spriteHit(*s, x, y)) return s->spriteNum;
    }
    return 0;
}

// =========================================================================
// Software 32-bit BGRA Director 8 Renderer
// =========================================================================
// Unreplaced layers retain the native coverage and ink calculation. Apply
// their color to each display pixel so blends still see detail underneath.
void Stage::paintBlock(int x, int y, uint32_t src, int ink, int blendRaw) {
    if (!covered_[size_t(y)*width_ + x]) return;
    const int stride = width_ * scale_;
    uint32_t* row = artwork_.data() + size_t(y) * scale_ * stride + x*scale_;
    const bool copy = !blendRaw && ink != kInkNotGhost && ink != kInkDarken && ink != kInkDarkest;
    for (int dy = 0; dy < scale_; ++dy) {
        if (copy) std::fill_n(row, scale_, src | 0xff000000u);
        else for (int i = 0; i < scale_; ++i) row[i] = composePixel(src, row[i], ink, blendRaw);
        if (dy + 1 < scale_) row += stride;
    }
}

void Stage::drawArtwork(const BitmapData& bmp, const LRect& dst, const double* quad,
                        int ink, int blendRaw, const IRect& clip, uint32_t foreColor) {
    const auto& tex = *bmp.texture;
    // Promote only pixels touched by pack members. Start from the complete
    // lower layers, even where the replacement will be fully transparent.
    IRect bounds{dst.left, dst.top, dst.right, dst.bottom};
    if (quad) {
        double loX=quad[0], hiX=loX, loY=quad[1], hiY=loY;
        for (int i=2; i<8; i+=2) {
            loX=std::min(loX,quad[i]); hiX=std::max(hiX,quad[i]);
            loY=std::min(loY,quad[i+1]); hiY=std::max(hiY,quad[i+1]);
        }
        bounds = {int(std::clamp(loX-2,-32000.0,32000.0)), int(std::clamp(loY-2,-32000.0,32000.0)),
                  int(std::clamp(hiX+2,-32000.0,32000.0)), int(std::clamp(hiY+2,-32000.0,32000.0))};
    }
    for (int y=std::max(clip.top,bounds.top); y<std::min(clip.bottom,bounds.bottom); ++y) {
        for (int x=std::max(clip.left,bounds.left); x<std::min(clip.right,bounds.right); ++x) {
            const size_t i=size_t(y)*width_+x;
            if (!covered_[i]) {
                covered_[i]=1;
                paintBlock(x,y,fb_[i],kInkCopy,0);
            }
        }
    }
    const int stride = width_ * scale_;
    const bool masked = !tex.explicitAlpha && (ink == kInkMatte || ink == kInkNotGhost ||
                                               (ink == kInkDarken && blendRaw > 0));
    const bool keyed = !tex.explicitAlpha && ink == kInkBgTransparent;
    const auto* matte = masked ? &bmp.getMatteMask() : nullptr;
    auto paint = [&](uint32_t& dstPx, int u, int v) {
        uint32_t px = tex.pixels[size_t(v)*tex.width + u];
        const int a = int(px >> 24);
        if (!a) return;
        if (keyed || matte) {
            const size_t index = size_t(v/scale_) * bmp.width + (u/scale_);
            if (matte && !(*matte)[index]) return;
            if (keyed && (bmp.pixels[index] & 0xffffffu) == (bmp.keyColorRGB & 0xffffffu)) return;
        }
        if (bmp.bitDepth == 1 && !(px & 0xffffffu)) px = foreColor;
        uint32_t mixed = composePixel(px | 0xff000000u, dstPx, ink, blendRaw);
        dstPx = a == 255 ? mixed : blendPixel(mixed, dstPx, a + (a >> 7));
    };
    if (quad) {
        double corners[8];
        for (int i=0; i<8; ++i) corners[i]=std::clamp(quad[i]*scale_, -16000.0, 16000.0);
        const IRect area{clip.left*scale_, clip.top*scale_, clip.right*scale_, clip.bottom*scale_};
        std::vector<QuadSpan> spans;
        buildQuadSpans(corners, tex.width, tex.height, area, spans);
        for (const auto& span : spans) {
            int32_t u=span.u, v=span.v;
            auto* row=artwork_.data()+size_t(span.y)*stride;
            for (int x=span.x0; x<span.x1; ++x, u+=span.du, v+=span.dv)
                if (u>=0 && v>=0 && (u>>16)<tex.width && (v>>16)<tex.height)
                    paint(row[x],u>>16,v>>16);
        }
        return;
    }

    const int left = std::max(dst.left, clip.left), right = std::min(dst.right, clip.right);
    const int top = std::max(dst.top, clip.top), bottom = std::min(dst.bottom, clip.bottom);
    if (left >= right || top >= bottom) return;
    const int w = (right-left)*scale_, h = (bottom-top)*scale_;
    const int64_t sx = int64_t(left-dst.left)*scale_, sy = int64_t(top-dst.top)*scale_;
    // Avoid rounding at dirty-rectangle boundaries by sampling in sprite coordinates.
    const bool direct = dst.width()==bmp.width && dst.height()==bmp.height;
    std::vector<int> cols;
    if (!direct) {
        cols.resize(w);
        for (int x=0; x<w; ++x) cols[x] = int((sx+x)*bmp.width/dst.width());
    }
    for (int y=0; y<h; ++y) {
        auto* row = artwork_.data()+size_t(top*scale_+y)*stride+left*scale_;
        const int v = direct ? int(sy+y) : int((sy+y)*bmp.height/dst.height());
        for (int x=0; x<w; ++x) paint(row[x],direct ? int(sx+x) : cols[x],v);
    }
}

void Stage::drawBitmapDirect(const BitmapData& bmp, int dstX, int dstY, int ink, int blendRaw,
                             const IRect& clip, uint32_t foreColor) {
    int x0 = std::max(clip.left, dstX);
    int y0 = std::max(clip.top, dstY);
    int x1 = std::min(clip.right, dstX + bmp.width);
    int y1 = std::min(clip.bottom, dstY + bmp.height);
    if (x1 <= x0 || y1 <= y0) return;

    const bool keyed = (ink == kInkBgTransparent);
    const bool masked = (ink == kInkMatte || ink == kInkNotGhost || (ink == kInkDarken && blendRaw > 0));
    const uint32_t keyRGB = bmp.keyColorRGB & 0x00FFFFFFu;
    const std::vector<uint8_t>* matte = masked ? &bmp.getMatteMask() : nullptr;
    const bool tint1Bit = (bmp.bitDepth == 1 && foreColor != 0xFF000000u);
    const bool mirror = scale_ > 1 && !bmp.texture;
    if (scale_ > 1 && bmp.texture)
        drawArtwork(bmp, LRect(dstX,dstY,dstX+bmp.width,dstY+bmp.height), nullptr,
                    ink, blendRaw, clip, foreColor);

    for (int y = y0; y < y1; ++y) {
        int sy = y - dstY;
        const uint32_t* srow = bmp.pixels.data() + size_t(sy) * bmp.width;
        const uint8_t* mrow = matte ? (matte->data() + size_t(sy) * bmp.width) : nullptr;
        uint32_t* drow = fb_.data() + size_t(y) * width_;
        for (int x = x0; x < x1; ++x) {
            int sx = x - dstX;
            if (mrow && !mrow[sx]) continue;
            uint32_t px = srow[sx];
            if (keyed && (px & 0x00FFFFFFu) == keyRGB) continue;
            if (tint1Bit && (px & 0x00FFFFFFu) == 0u) px = foreColor;
            if (mirror) paintBlock(x,y,px,ink,blendRaw);
            drow[x] = composePixel(px, drow[x], ink, blendRaw);
        }
    }
}

void Stage::drawBitmapStretched(const BitmapData& bmp, const LRect& dst, int ink, int blendRaw,
                                const IRect& clip) {
    int dw = dst.width(), dh = dst.height();
    int sw = bmp.width, sh = bmp.height;
    if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return;

    IRect c{
        std::max(dst.left, clip.left),
        std::max(dst.top, clip.top),
        std::min(dst.right, clip.right),
        std::min(dst.bottom, clip.bottom),
    };
    if (c.empty()) return;

    int l = c.left > dst.left ? ((c.left - dst.left) * sw) / dw : 0;
    int r = dst.right > c.right ? ((dst.right - c.right) * sw) / dw : 0;
    int t = c.top > dst.top ? ((c.top - dst.top) * sh) / dh : 0;
    int b = dst.bottom > c.bottom ? ((dst.bottom - c.bottom) * sh) / dh : 0;
    IRect sc{l, t, sw - r, sh - b};
    if (sc.empty()) return;

    const bool mirror = scale_ > 1 && !bmp.texture;
    if (scale_ > 1 && bmp.texture) drawArtwork(bmp,dst,nullptr,ink,blendRaw,clip);
    int scw = sc.right - sc.left, dcw = c.right - c.left;
    bool hScale = (scw != dcw);
    bool vScale = ((sc.bottom - sc.top) != (c.bottom - c.top));

    int cap = dcw + 1;
    if (hScale && dw > sw) {
        int ratio = ((sw * 65536 - 1 + dw) / dw) & 0xFFFF;
        if (ratio > 0) cap = (std::min(scw, dcw) * 65536) / ratio + 3;
    }

    bool blendOn = blendRaw > 0;
    bool keyed = (ink == kInkBgTransparent);
    bool masked = (ink == kInkMatte || ink == kInkNotGhost || (ink == kInkDarken && blendOn));
    bool keyOrMask = keyed || masked || ink == kInkDarkest;
    bool hShrink = dw < sw, vShrink = dh < sh;
    bool local18 = (vShrink && keyOrMask) || !hShrink;

    enum class HMode { None, MinIdx, Avg };
    HMode hMode = HMode::None;
    if (hScale && hShrink) {
        if (bmp.bitDepth > 0 && bmp.bitDepth <= 8) {
            hMode = (bmp.bitDepth == 8 && !local18 && dcw < scw) ? HMode::Avg : HMode::MinIdx;
        } else {
            hMode = local18 ? HMode::None : HMode::Avg;
        }
    }
    bool vAvg = vScale && vShrink && !keyOrMask;

    const std::vector<uint8_t>* matte = masked ? &bmp.getMatteMask() : nullptr;
    const uint32_t keyRGB = bmp.keyColorRGB & 0x00FFFFFFu;
    const bool hasFidx = !bmp.fileIndices.empty();

    std::vector<int> xAt(dcw), xEnd(dcw);
    for (int i = 0; i < dcw; ++i) {
        int d = (c.left + i) - dst.left;
        if (hScale) {
            xAt[i] = std::min(sw - 1, (d * sw) / dw);
            xEnd[i] = std::max(xAt[i] + 1, std::min(sw, ((d + 1) * sw) / dw));
        } else {
            xAt[i] = std::clamp(sc.left + i, 0, sw - 1);
            xEnd[i] = xAt[i] + 1;
        }
    }

    auto hRowPx = [&](int row, int i) -> uint32_t {
        size_t base = size_t(row) * sw;
        int a = xAt[i];
        if (hMode == HMode::None) return bmp.pixels[base + a];
        int e = xEnd[i];
        if (hMode == HMode::MinIdx && hasFidx) {
            int best = a;
            uint8_t bi = bmp.fileIndices[base + a];
            for (int s = a + 1; s < e; ++s) {
                if (bmp.fileIndices[base + s] > bi) { bi = bmp.fileIndices[base + s]; best = s; }
            }
            return bmp.pixels[base + best];
        }
        int n = e - a;
        if (n <= 1) return bmp.pixels[base + a];
        uint32_t cr = 0, cg = 0, cb = 0;
        for (int s = a; s < e; ++s) {
            uint32_t px = bmp.pixels[base + s];
            cr += (px >> 16) & 0xFFu;
            cg += (px >> 8) & 0xFFu;
            cb += px & 0xFFu;
        }
        if (n == 2) return 0xFF000000u | ((cr >> 1) << 16) | ((cg >> 1) << 8) | (cb >> 1);
        return 0xFF000000u | ((cr / n) << 16) | ((cg / n) << 8) | (cb / n);
    };

    std::vector<uint32_t> origRow;
    bool aliasing = (cap < dcw && ink != kInkDarkest && (ink != kInkDarken || blendOn));
    if (aliasing) origRow.resize(size_t(dcw));

    for (int y = c.top; y < c.bottom; ++y) {
        int dy = y - dst.top;
        int r0, r1;
        if (vScale) {
            r0 = std::min(sh - 1, (dy * sh) / dh);
            r1 = vAvg ? std::max(r0 + 1, std::min(sh, ((dy + 1) * sh) / dh)) : (r0 + 1);
        } else {
            r0 = std::clamp(sc.top + (y - c.top), 0, sh - 1);
            r1 = r0 + 1;
        }
        uint32_t* drow = fb_.data() + size_t(y) * width_ + c.left;
        if (aliasing) std::memcpy(origRow.data(), drow, size_t(dcw) * sizeof(uint32_t));

        for (int i = 0; i < dcw; ++i) {
            uint32_t sv = 0;
            bool vis = true;
            if (r1 - r0 == 1) {
                sv = hRowPx(r0, i);
            } else {
                uint32_t cr = 0, cg = 0, cb = 0;
                int n = r1 - r0;
                for (int r = r0; r < r1; ++r) {
                    uint32_t q = hRowPx(r, i);
                    cr += (q >> 16) & 0xFFu;
                    cg += (q >> 8) & 0xFFu;
                    cb += q & 0xFFu;
                }
                if (n == 2) sv = 0xFF000000u | ((cr >> 1) << 16) | ((cg >> 1) << 8) | (cb >> 1);
                else sv = 0xFF000000u | ((cr / n) << 16) | ((cg / n) << 8) | (cb / n);
            }
            if (matte && !(*matte)[size_t(r0) * sw + xAt[i]]) vis = false;
            if (keyed && (sv & 0x00FFFFFFu) == keyRGB) vis = false;

            if (aliasing && i >= cap) {
                sv = blendOn ? drow[i - cap] : origRow[size_t(i - cap)];
                if (keyed) vis = ((sv & 0x00FFFFFFu) != keyRGB);
            }
            if (!vis) continue;
            if (mirror) paintBlock(c.left+i,y,sv,ink,blendRaw);
            drow[i] = composePixel(sv, drow[i], ink, blendRaw);
        }
    }
}

void Stage::drawBitmapQuad(const BitmapData& bmp, const double quad[8], int ink, int blendRaw,
                           const IRect& clip) {
    std::vector<QuadSpan> spans;
    const bool mirror = scale_ > 1 && !bmp.texture;
    if (scale_ > 1 && bmp.texture) drawArtwork(bmp,{},quad,ink,blendRaw,clip);
    buildQuadSpans(quad, bmp.width, bmp.height, clip, spans);
    if (spans.empty()) return;

    const bool keyed = (ink == kInkBgTransparent);
    const bool masked = (ink == kInkMatte || ink == kInkNotGhost || (ink == kInkDarken && blendRaw > 0));
    const std::vector<uint8_t>* matte = masked ? &bmp.getMatteMask() : nullptr;
    const uint32_t keyRGB = bmp.keyColorRGB & 0x00FFFFFFu;

    for (const auto& sp : spans) {
        if (sp.y < clip.top || sp.y >= clip.bottom) continue;
        uint32_t* drow = fb_.data() + size_t(sp.y) * width_;
        int32_t u = sp.u, v = sp.v;
        for (int x = sp.x0; x < sp.x1; ++x) {
            int sx = u >> 16;
            int sy = v >> 16;
            u += sp.du;
            v += sp.dv;
            if (sx < 0 || sx >= bmp.width || sy < 0 || sy >= bmp.height) continue;
            size_t idx = size_t(sy) * bmp.width + sx;
            if (matte && !(*matte)[idx]) continue;
            uint32_t px = bmp.pixels[idx];
            if (keyed && (px & 0x00FFFFFFu) == keyRGB) continue;
            if (mirror) paintBlock(x,sp.y,px,ink,blendRaw);
            drow[x] = composePixel(px, drow[x], ink, blendRaw);
        }
    }
}

void Stage::drawShape(const MemberData& m, uint32_t color, int x, int y, int w, int h,
                      int blendRaw, const IRect& clip) {
    if (m.shapeData.fillType == 0) return;
    int x0 = std::max(clip.left, x);
    int y0 = std::max(clip.top, y);
    int x1 = std::min(clip.right, x + w);
    int y1 = std::min(clip.bottom, y + h);
    if (x1 <= x0 || y1 <= y0) return;
    int L = blendRawToLevel(blendRaw);
    for (int py = y0; py < y1; ++py) {
        uint32_t* drow = fb_.data() + size_t(py) * width_;
        if (scale_ > 1)
            for (int px=x0; px<x1; ++px) paintBlock(px,py,color,kInkCopy,blendRaw);
        if (blendRaw <= 0) {
            for (int px = x0; px < x1; ++px) drow[px] = color | 0xFF000000u;
        } else {
            for (int px = x0; px < x1; ++px) drow[px] = blendPixel(color, drow[px], L);
        }
    }
}

void Stage::drawText(const MemberData& m, const LRect& r, int blendRaw, const IRect& clip) {
    if (m.textData.text.empty()) return;
    int scale = std::max(1, m.textData.fontSize / 9);
    int charW = 6 * scale;
    int lineH = 9 * scale;
    uint32_t col = m.textData.colorARGB | 0xFF000000u;
    int L = blendRawToLevel(blendRaw);

    // Split lines
    size_t pos = 0;
    int lineIdx = 0;
    while (pos <= m.textData.text.size()) {
        size_t nl = m.textData.text.find('\n', pos);
        std::string line = (nl == std::string::npos) ? m.textData.text.substr(pos)
                                                     : m.textData.text.substr(pos, nl - pos);
        int textW = int(line.size()) * charW;
        int startX = r.left;
        if (m.textData.alignment == "center") startX = r.left + (r.width() - textW) / 2;
        else if (m.textData.alignment == "right") startX = r.right - textW;
        int startY = r.top + lineIdx * lineH;

        for (size_t ci = 0; ci < line.size(); ++ci) {
            const uint8_t* g = glyph5x7(line[ci]);
            int gx = startX + int(ci) * charW;
            for (int gy = 0; gy < 7; ++gy) {
                for (int bit = 0; bit < 5; ++bit) {
                    if ((g[gy] & (0x10 >> bit)) == 0) continue;
                    for (int sy = 0; sy < scale; ++sy) {
                        int py = startY + gy * scale + sy;
                        if (py < clip.top || py >= clip.bottom || py < r.top || py >= r.bottom) continue;
                        for (int sx = 0; sx < scale; ++sx) {
                            int px = gx + bit * scale + sx;
                            if (px < clip.left || px >= clip.right || px < r.left || px >= r.right) continue;
                            uint32_t& dst = fb_[size_t(py) * width_ + px];
                            if (scale_ > 1) paintBlock(px,py,col,kInkCopy,blendRaw);
                            dst = (blendRaw > 0) ? blendPixel(col, dst, L) : col;
                        }
                    }
                }
            }
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
        ++lineIdx;
    }
}

void Stage::drawFilmLoop(const SpriteChannel& s, const IRect& clip) {
    if (!game_ || !s.member || !s.member->filmLoop) return;
    const auto& fl = *s.member->filmLoop;
    int fc = std::max(1, fl.frameCount);
    int frame = ((std::max(1, s.loopFrame) - 1) % fc) + 1;
    LRect r = s.drawRect();
    int ox = r.left - fl.rectLeft;
    int oy = r.top - fl.rectTop;

    std::vector<const SpriteSpan*> spans;
    spans.reserve(fl.sprites.size());
    for (const auto& sp : fl.sprites) spans.push_back(&sp);
    std::sort(spans.begin(), spans.end(), [](const SpriteSpan* a, const SpriteSpan* b) {
        return a->channel < b->channel;
    });

    for (const SpriteSpan* sp : spans) {
        for (const auto& st : sp->states) {
            if (frame < st.from || frame > st.to) continue;
            auto sub = game_->findMember(st.member, st.castLib);
            if (!sub || sub->type == MemberType::Empty) continue;
            int w = 0, h = 0;
            scoreSpriteSize(sub.get(), st.width, st.height, st.stretch, w, h);
            if (w <= 0 || h <= 0) continue;

            if (sub->type == MemberType::Shape) {
                int x = ox + st.locH - sub->regX;
                int y = oy + st.locV - sub->regY;
                drawShape(*sub, st.foreColor, x, y, w, h, st.blendRaw, clip);
                continue;
            }
            if (sub->type != MemberType::Bitmap || !sub->bitmap) continue;
            const auto& bmp = *sub->bitmap;
            int raw = (bmp.bitDepth == 1 && st.ink == kInkBgTransparent) ? 0 : st.blendRaw;
            if (raw >= 255) continue;

            double sx = sub->width ? double(w) / double(sub->width) : 1.0;
            double sy = sub->height ? double(h) / double(sub->height) : 1.0;
            int x0 = ox + static_cast<int>(std::floor(double(st.locH) - (st.flipH ? double(sub->width - sub->regX) : double(sub->regX)) * sx + 0.5));
            int y0 = oy + static_cast<int>(std::floor(double(st.locV) - (st.flipV ? double(sub->height - sub->regY) : double(sub->regY)) * sy + 0.5));

            if (st.flipH || st.flipV || st.rotation != 0.0) {
                int bl = ox + static_cast<int>(std::floor(double(st.locH) - double(sub->regX) * sx + 0.5));
                int bt = oy + static_cast<int>(std::floor(double(st.locV) - double(sub->regY) * sy + 0.5));
                int rot100 = static_cast<int>(std::llround(st.rotation * 100.0));
                int skew100 = 0;
                if (st.flipH) { rot100 += 18000; skew100 += 18000; }
                if (st.flipV) { skew100 += 18000; }
                double quad[8];
                computeQuadCorners(LRect(bl, bt, bl + w, bt + h), double(ox + st.locH), double(oy + st.locV), rot100, skew100, quad);
                drawBitmapQuad(bmp, quad, st.ink, raw, clip);
            } else if (w != bmp.width || h != bmp.height) {
                drawBitmapStretched(bmp, LRect(x0, y0, x0 + w, y0 + h), st.ink, raw, clip);
            } else {
                drawBitmapDirect(bmp, x0, y0, st.ink, raw, clip, st.foreColor);
            }
        }
    }
}

void Stage::drawSprite(const SpriteChannel& s, const IRect& clip) {
    if (!s.member || s.width <= 0 || s.height <= 0 || s.blend <= 0) return;
    const auto& m = *s.member;
    LRect r = s.drawRect();
    int raw = (m.type == MemberType::Bitmap && m.bitmap && m.bitmap->bitDepth == 1 && s.ink == kInkBgTransparent)
                  ? 0
                  : s.blendRaw;
    if (raw >= 255) return;

    if (m.type == MemberType::Field || m.type == MemberType::Text || m.type == MemberType::Button) {
        drawText(m, r, raw, clip);
        return;
    }
    if (m.type == MemberType::Shape) {
        drawShape(m, s.foreColor, r.left, r.top, s.width, s.height, raw, clip);
        return;
    }
    if (m.type == MemberType::FilmLoop && m.filmLoop) {
        drawFilmLoop(s, clip);
        return;
    }
    if (m.type == MemberType::Bitmap && m.bitmap) {
        const auto& bmp = *m.bitmap;
        double quad[8];
        if (s.getQuad(quad)) {
            drawBitmapQuad(bmp, quad, s.ink, raw, clip);
        } else if (s.width != bmp.width || s.height != bmp.height) {
            drawBitmapStretched(bmp, r, s.ink, raw, clip);
        } else {
            drawBitmapDirect(bmp, r.left, r.top, s.ink, raw, clip, s.foreColor);
        }
    }
}

Stage::Projection Stage::project() const {
    Projection shown;
    auto& dressed = shown.dressed;
    if (costume_) {
        for (int ch=1; ch<=kChannelCount; ++ch) {
            const auto& src = channels_[ch];
            if (!src.visible || !src.isPresent() || !src.member->bitmap) continue;
            auto art = costume_(src);
            if (!art || !art->bitmap) continue;
            auto& dst = dressed.emplace_back(src);
            // A new silhouette uses its own registration and transparency.
            // A palette-only substitution retains the original ink and size.
            if (art->castLib != src.member->castLib || art->number != src.member->number) {
                dst.width = art->width;
                dst.height = art->height;
                dst.ink = kInkBgTransparent;
            }
            dst.member = std::move(art);
            dst.refreshRect();
        }
    }
    for (int ch=1; ch<=kChannelCount; ++ch) shown.at[ch] = &channels_[ch];
    for (const auto& s : dressed) shown.at[s.spriteNum] = &s;
    return shown;
}

std::vector<const SpriteChannel*> Stage::Projection::drawOrder() const {
    std::vector<const SpriteChannel*> order;
    order.reserve(64);
    for (int ch = 1; ch <= kChannelCount; ++ch) {
        const auto& s = *at[ch];
        if (s.visible && s.isPresent()) order.push_back(&s);
    }
    std::sort(order.begin(), order.end(), [](const SpriteChannel* a, const SpriteChannel* b) {
        if (a->locZ != b->locZ) return a->locZ < b->locZ;
        return a->spriteNum < b->spriteNum;
    });
    return order;
}

std::vector<uint8_t> Stage::coverage(int depth, const IRect& wanted, bool hd) const {
    const IRect area{std::clamp(wanted.left, 0, width_), std::clamp(wanted.top, 0, height_),
                     std::clamp(wanted.right, 0, width_), std::clamp(wanted.bottom, 0, height_)};
    if (area.empty()) return {};
    const int zoom = displayScale(hd);
    const int w = (area.right - area.left) * zoom, h = (area.bottom - area.top) * zoom;
    std::vector<uint8_t> result(size_t(w) * h);
    const auto shown = project();
    const auto order = shown.drawOrder();

    // Paint the same sprites over black, then over white. An opaque pixel comes
    // out the same both times and a clear one keeps the whole difference.
    if (!probe_) probe_ = std::make_unique<Stage>();
    auto& probe = *probe_;
    probe.game_ = game_;
    probe.width_ = width_;
    probe.height_ = height_;
    probe.scale_ = hd ? scale_ : 1;
    probe.fb_.resize(fb_.size());
    if (probe.scale_ > 1) {
        probe.artwork_.resize(artwork_.size());
        probe.covered_.resize(covered_.size());
    }
    constexpr uint32_t dark = 0xFF000000u, light = 0xFFFFFFFFu;
    auto opacity = [](uint32_t onDark, uint32_t onLight) {
        int clear = 0;
        for (int shift : {16, 8, 0})
            clear = std::max(clear, int((onLight >> shift) & 255u) - int((onDark >> shift) & 255u));
        return uint8_t(255 - clear);
    };
    const size_t stride = size_t(width_) * zoom;
    std::vector<uint32_t> first(result.size());
    for (uint32_t ground : {dark, light}) {
        for (int y = area.top; y < area.bottom; ++y) {
            const size_t row = size_t(y) * width_;
            std::fill(&probe.fb_[row + area.left], &probe.fb_[row] + area.right, ground);
            if (probe.scale_ > 1)
                std::fill(&probe.covered_[row + area.left], &probe.covered_[row] + area.right, uint8_t(0));
        }
        for (const auto* s : order)
            if (s->locZ >= depth) probe.drawSprite(*s, area);
        for (int y = area.top; y < area.bottom; ++y) for (int x = area.left; x < area.right; ++x) {
            const size_t from = size_t(y) * width_ + x;
            const size_t to = size_t(y - area.top) * zoom * w + size_t(x - area.left) * zoom;
            const bool fine = probe.scale_ > 1 && probe.covered_[from];
            const uint32_t plain = probe.fb_[from];
            if (!fine && ground == light && plain == light && first[to] == dark) continue;
            for (int dy = 0; dy < zoom; ++dy) for (int dx = 0; dx < zoom; ++dx) {
                const uint32_t px = fine ? probe.artwork_[(size_t(y) * zoom + dy) * stride + size_t(x) * zoom + dx] : plain;
                const size_t at = to + size_t(dy) * w + dx;
                if (ground == dark) first[at] = px;
                else result[at] = opacity(first[at], px);
            }
        }
    }
    return result;
}

void Stage::render() {
    refreshAllRects();
    const auto shown = project();
    for (int ch=1; ch<=kChannelCount; ++ch) syncChannel(ch, *shown.at[ch]);
    syncFilmLoops();
    if (stagePalette_ != drawnPalette_) {
        if (!drawnPalette_.empty()) invalidateStage();
        drawnPalette_ = stagePalette_;
    }

    lastRegion_.clear();
    if (firstRender_) {
        firstRender_ = false;
        updList_.clear();
        lastRegion_.push_back({0, 0, width_, height_});
    } else {
        lastRegion_.swap(updList_);
    }
    if (lastRegion_.empty()) return;

    const auto visibleList = shown.drawOrder();
    std::vector<IRect> bounds(visibleList.size());
    for (size_t i = 0; i < visibleList.size(); ++i) {
        LRect q = visibleList[i]->computeRect();
        LRect d = visibleList[i]->drawRect();
        bounds[i] = {std::min(q.left, d.left) - 1, std::min(q.top, d.top) - 1,
                     std::max(q.right, d.right) + 1, std::max(q.bottom, d.bottom) + 1};
    }

    for (const auto& rc : lastRegion_) {
        if (scale_ > 1) {
            for (int y=rc.top; y<rc.bottom; ++y) {
                auto* start = covered_.data() + size_t(y)*width_;
                std::fill(start+rc.left, start+rc.right, 0);
            }
        }
        // Fill stage bg inside rc
        for (int y = rc.top; y < rc.bottom; ++y) {
            uint32_t* row = fb_.data() + size_t(y) * width_;
            std::fill(row + rc.left, row + rc.right, bgColor_);
        }
        for (size_t i = 0; i < visibleList.size(); ++i) {
            const auto& b = bounds[i];
            if (visibleList[i]->rotation == 0.0 &&
                (b.right <= rc.left || b.left >= rc.right || b.bottom <= rc.top || b.top >= rc.bottom)) {
                continue;
            }
            drawSprite(*visibleList[i], rc);
        }
    }
}

namespace {
// A twofold display filter for inked artwork. Smooth just the corners of
// diagonals. Flat fills, single dots and horizontal/vertical strokes stay sharp.
int distanceRgb(uint32_t a, uint32_t b) {
    return std::abs(int(a&255)-int(b&255)) + std::abs(int((a>>8)&255)-int((b>>8)&255)) +
           std::abs(int((a>>16)&255)-int((b>>16)&255));
}

void inkScale2x(const std::vector<uint32_t>& src, int w, int h, const std::vector<uint8_t>& covered,
                std::vector<uint32_t>& out) {
    out.resize(src.size()*4);
    for (int y=0; y<h; ++y) {
        const auto* row = src.data() + size_t(y)*w;
        const auto* top = y ? row-w : row;
        const auto* bottom = y+1<h ? row+w : row;
        auto* upper = out.data() + size_t(y)*4*w;
        auto* lower = upper + 2*w;
        for (int x=0; x<w; ++x) {
            if (!covered.empty() && covered[size_t(y)*w+x]) continue;
            const int l = x ? x-1 : x, r = x+1<w ? x+1 : x;
            const auto c=row[x], u=top[x], d=bottom[x], a=row[l], b=row[r];
            upper[2*x]=upper[2*x+1]=lower[2*x]=lower[2*x+1]=c;
            if (u==d || a==b) continue;
            auto corner = [c](uint32_t v, uint32_t h, uint32_t diagonal,
                              uint32_t alongV, uint32_t alongH) {
                const auto across = v==h ? v : blendPixel(v,h,128);
                if (c==v && c==h) return c;
                const int contrast = std::min(distanceRgb(c,v),distanceRgb(c,h));
                if (contrast < 24 || 2*distanceRgb(v,h)>contrast)
                    return blendPixel(across,c,60);
                // A real continuation on either side distinguishes ink from
                // a lone corner in a rectangular letter or a box.
                const int support = (distanceRgb(c,alongV)*2 < contrast) +
                                    (distanceRgb(c,alongH)*2 < contrast);
                if (!support || (support==1 && distanceRgb(c,diagonal)*2<contrast))
                    return blendPixel(across,c,52);
                return blendPixel(across,c,support==2 ? 174 : 111);
            };
            upper[2*x]   = corner(u,a,top[l],top[r],bottom[l]);
            upper[2*x+1] = corner(u,b,top[r],top[l],bottom[r]);
            lower[2*x]   = corner(d,a,bottom[l],bottom[r],top[l]);
            lower[2*x+1] = corner(d,b,bottom[r],bottom[l],top[r]);
        }
    }
}
} // namespace

const std::vector<uint32_t>& Stage::displayBuffer(bool hd) const {
    if (!hd) return fb_;
    if (scale_ <= 2) {
        inkScale2x(fb_,width_,height_,covered_,artwork_);
    } else {
        // 3x and 4x packs use integer replication between custom sprites.
        const int stride=width_*scale_;
        for (int y=0; y<height_; ++y) {
            for (int x=0; x<width_; ++x) {
                const size_t i=size_t(y)*width_+x;
                if (covered_[i]) continue;
                for (int r=0; r<scale_; ++r)
                    std::fill_n(artwork_.data()+size_t(y*scale_+r)*stride+x*scale_,scale_,fb_[i]);
            }
        }
    }
    return artwork_;
}

bool Stage::savePng(const std::string& path, bool hd) const {
    const auto& pixels = displayBuffer(hd);
    const int w = width_ * displayScale(hd), h = height_ * displayScale(hd);
    // Convert ARGB (0xFFRRGGBB) to RGBA bytes for stbi_write_png
    std::vector<uint8_t> rgba(pixels.size() * 4);
    for (size_t i = 0; i < pixels.size(); ++i) {
        uint32_t c = pixels[i];
        rgba[i * 4 + 0] = uint8_t((c >> 16) & 0xFFu);
        rgba[i * 4 + 1] = uint8_t((c >> 8) & 0xFFu);
        rgba[i * 4 + 2] = uint8_t(c & 0xFFu);
        rgba[i * 4 + 3] = 255;
    }
    return stbi_write_png(path.c_str(), w, h, 4, rgba.data(), w * 4) != 0;
}

} // namespace bb
