#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../extract/director_loader.hpp"
#include "lingo_value.hpp"

namespace bb {

struct IRect {
    int left = 0, top = 0, right = 0, bottom = 0;
    bool empty() const { return right <= left || bottom <= top; }
};

constexpr int kChannelCount = 150;
constexpr int kInkCopy = 0;
constexpr int kInkNotGhost = 7;
constexpr int kInkMatte = 8;
constexpr int kInkBgTransparent = 36;
constexpr int kInkDarkest = 39;
constexpr int kInkDarken = 41;

inline int blendPctToRaw(int pct) {
    if (pct >= 100) return 0;
    if (pct <= 0) return 255;
    return ((100 - pct) * 255 + 50) / 100;
}

inline int blendRawToLevel(int raw) {
    return ((255 - raw) * 256) / 255;
}

class Stage;

struct SpriteChannel {
    int spriteNum = 0;
    std::shared_ptr<MemberData> member;
    int locH = 0;
    int locV = 0;
    int width = 0;
    int height = 0;
    bool stretched = false;
    int locZ = 0;
    int ink = 0;
    int blend = 100;
    int blendRaw = 0;
    bool visible = true;
    bool flipH = false;
    bool flipV = false;
    double rotation = 0.0;
    uint32_t foreColor = 0xFF000000u;
    uint32_t backColor = 0xFFFFFFFFu;

    bool puppet = false;
    bool released = false;
    bool scoreActive = false;
    std::unordered_set<std::string> overridden;
    // Scripts can append a behavior through sprite(n).scriptInstanceList.
    std::shared_ptr<LList> scriptInstanceList = std::make_shared<LList>();

    int loopFrame = 1;
    bool loopShown = false;

    bool hasRectCache = false;
    LRect rectCache{};

    bool isPresent() const {
        return spriteNum > 0 && member && member->type != MemberType::Empty && (puppet || scoreActive);
    }

    LRect drawRect() const;
    LRect baseRect() const;
    bool getTransform(int& rot100, int& skew100) const;
    bool getQuad(double out[8]) const;
    LRect computeRect() const;
    LRect getRect() const;
    void refreshRect();
};

class Stage {
public:
    explicit Stage(const GameData* game = nullptr);

    void reset(const GameData* game);

    int width() const { return width_; }
    int height() const { return height_; }
    uint32_t bgColor() const { return bgColor_; }
    void setBgColor(uint32_t argb);

    // 32-bit ARGB (0xFFRRGGBB, little-endian BGRA — native Windows DIB format)
    const std::vector<uint32_t>& framebuffer() const { return fb_; }
    const std::vector<IRect>& lastUpdateRegion() const { return lastRegion_; }

    SpriteChannel& sprite(int n);
    const SpriteChannel& sprite(int n) const;

    // Lingo sprite setters (track overrides + immediate sync when in beginSprite/prepareFrame)
    void setMember(int ch, std::shared_ptr<MemberData> m);
    void setLoc(int ch, double h, double v);
    void setLocH(int ch, double h);
    void setLocV(int ch, double v);
    void setWidth(int ch, double w);
    void setHeight(int ch, double h);
    void setRect(int ch, const LRect& r);
    void setInk(int ch, int ink);
    void setBlend(int ch, int pct);
    void setVisible(int ch, bool vis);
    void setFlipH(int ch, bool f);
    void setFlipV(int ch, bool f);
    void setLocZ(int ch, int z);
    void setRotation(int ch, double rot);
    void setForeColor(int ch, uint32_t argb);
    void setBackColor(int ch, uint32_t argb);
    void setPuppet(int ch, bool p);
    void tellGo(int ch, int frame);

    // Score integration
    void applyScore(int ch, const SpriteState& st, bool newSpan);
    void applyScoreDelta(int ch, const SpriteState& prev, const SpriteState& cur);
    void clearScore(int ch);
    void advanceFilmLoops();
    void refreshAllRects();

    // Update region tracking
    void beginImmediateUpdates() { ++immediateDepth_; }
    void endImmediateUpdates() { if (immediateDepth_ > 0) --immediateDepth_; }
    void syncChannel(int ch);
    void syncAllChannels();
    void syncFilmLoops();
    void syncFilmLoop(int ch);
    void setStagePalette(const std::string& key);
    void invalidateStage();

    // Hit testing (Director rollover / click)
    int spriteAt(int x, int y) const;
    bool spriteHit(const SpriteChannel& s, int x, int y) const;

    // Optional drawing substitution. Movie lookups, registration, collision
    // masks and hit testing always see the untouched channel.
    using Costume = std::function<std::shared_ptr<MemberData>(const SpriteChannel&)>;
    void setCostume(Costume fn) { costume_ = std::move(fn); invalidateStage(); }

    // Render all dirty update rects into fb_
    void render();

    // How much of each display pixel in one stage rectangle is painted by the
    // sprites at this depth or above, 0 to 255. Costumes count. Lets display
    // code draw behind a fighter without touching the movie's own picture.
    std::vector<uint8_t> coverage(int depth, const IRect& area, bool hd) const;

    // Helper: write framebuffer to a PNG file
    // Display-only output. Replay hashes, script reads and hits stay in stage pixels.
    int displayScale(bool hd) const { return hd ? (scale_ > 1 ? scale_ : 2) : 1; }
    const std::vector<uint32_t>& displayBuffer(bool hd) const;
    bool savePng(const std::string& path, bool hd = false) const;

private:
    Costume costume_;
    // Every channel as it will be drawn, with costumes applied.
    struct Projection {
        std::vector<SpriteChannel> dressed;
        std::array<const SpriteChannel*, kChannelCount + 1> at{};
        std::vector<const SpriteChannel*> drawOrder() const;
    };
    Projection project() const;
    mutable std::unique_ptr<Stage> probe_;   // scratch surface for coverage()
    void syncChannel(int ch, const SpriteChannel& s);
    struct DrawnState {
        std::string key;
        LRect rect;
        bool visible = true;
    };
    struct LoopSub {
        std::string key;
        IRect rect;
    };
    struct LoopState {
        std::shared_ptr<MemberData> member;
        int ox = 0, oy = 0, frame = 1;
        std::unordered_map<int, LoopSub> subs;
    };

    void addUpdateRect(const IRect& r, int slop);
    std::string channelKey(const SpriteChannel& s, const LRect& r) const;
    std::unordered_map<int, LoopSub> loopSubs(const MemberData& m, int f, int ox, int oy) const;
    void syncLoopChannel(const SpriteChannel& s, const LRect& r);

    void drawSprite(const SpriteChannel& s, const IRect& clip);
    void drawBitmapDirect(const BitmapData& bmp, int dstX, int dstY, int ink, int blendRaw,
                          const IRect& clip, uint32_t foreColor);
    void drawBitmapStretched(const BitmapData& bmp, const LRect& dst, int ink, int blendRaw,
                             const IRect& clip);
    void drawBitmapQuad(const BitmapData& bmp, const double quad[8], int ink, int blendRaw,
                        const IRect& clip);
    void drawFilmLoop(const SpriteChannel& s, const IRect& clip);
    void drawShape(const MemberData& m, uint32_t color, int x, int y, int w, int h, int blendRaw, const IRect& clip);
    void drawText(const MemberData& m, const LRect& r, int blendRaw, const IRect& clip);

    const GameData* game_ = nullptr;
    int width_ = 600;
    int height_ = 400;
    uint32_t bgColor_ = 0xFF000000u;
    bool firstRender_ = true;

    std::array<SpriteChannel, kChannelCount + 1> channels_;
    std::vector<uint32_t> fb_;
    int scale_ = 1;
    mutable std::vector<uint32_t> artwork_;
    std::vector<uint8_t> covered_;

    void paintBlock(int x, int y, uint32_t src, int ink, int blendRaw);
    void drawArtwork(const BitmapData& bmp, const LRect& dst, const double* quad,
                     int ink, int blendRaw, const IRect& clip, uint32_t foreColor = 0xff000000u);
    std::unordered_map<int, DrawnState> drawnState_;
    std::unordered_map<int, LoopState> loopStates_;
    std::vector<IRect> updList_;
    std::vector<IRect> lastRegion_;
    int immediateDepth_ = 0;
    std::string stagePalette_;
    std::string drawnPalette_;
};

} // namespace bb
