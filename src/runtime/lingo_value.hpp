#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../extract/director_loader.hpp"

namespace bb {

inline std::string asciiLower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    }
    return s;
}

// Director Lingo integer(x): round halves away from zero.
inline int32_t lingoInteger(double x) {
    if (std::isnan(x) || std::isinf(x)) return 0;
    return x < 0.0 ? -static_cast<int32_t>(std::floor(-x + 0.5))
                   : static_cast<int32_t>(std::floor(x + 0.5));
}

// Director MX 2004 bit-exact Galois LFSR RNG (Dirapi 0x6800992B + Iml32 Ordinal_1051).
struct DirectorRng {
    uint32_t state = 0;
    uint32_t poly = 0;

    void init() {
        state = 1;
        poly = 0xA3000000u;
    }

    static int32_t hash(int32_t x) {
        uint32_t ux = static_cast<uint32_t>(x);
        int32_t a = static_cast<int32_t>(((ux << 13) ^ ux) - static_cast<uint32_t>(x >> 21));
        uint32_t ua = static_cast<uint32_t>(a);
        uint32_t a2 = ua * ua;
        uint32_t t = a2 * 0x3D73u + 0xC0AE5u;
        uint32_t t2 = t * ua - 0x2DF722F3u;
        int32_t b = static_cast<int32_t>((t2 & 0x7FFFFFFFu) + ua);
        uint32_t ub = static_cast<uint32_t>(b);
        return static_cast<int32_t>(((ub << 13) ^ ub) - static_cast<uint32_t>(b >> 21));
    }

    int32_t core(int32_t n) {
        if (state == 0) init();
        state = (state & 1u) ? ((state >> 1) ^ poly) : (state >> 1);
        int32_t h = hash(static_cast<int32_t>(state * 0x47u));
        if (n > 0) return (h & 0x7FFFFFFF) % n;
        return h;
    }

    void setSeed(int32_t seed) {
        init();
        if (seed != 0) state = static_cast<uint32_t>(seed);
    }

    int32_t getSeed() const {
        return static_cast<int32_t>(state);
    }

    int32_t random1(int32_t n) {
        return core(n) + 1;
    }

    int32_t random2(int32_t a, int32_t b) {
        if (a < b) return core(b - a + 1) + a;
        return core(a) + 1;
    }
};

struct LVal;
struct LList;
struct LPropList;
struct ScriptInstance;

struct LPoint {
    double locH = 0.0;
    double locV = 0.0;
    bool hIsFloat = false;
    bool vIsFloat = false;

    LPoint() = default;
    LPoint(double h, double v, bool hf = false, bool vf = false)
        : locH(h), locV(v), hIsFloat(hf), vIsFloat(vf) {}

    bool isFloat() const { return hIsFloat || vIsFloat; }
};

struct LRect {
    int32_t left = 0, top = 0, right = 0, bottom = 0;

    LRect() = default;
    LRect(double l, double t, double r, double b)
        : left(lingoInteger(l)), top(lingoInteger(t)), right(lingoInteger(r)), bottom(lingoInteger(b)) {}
    LRect(int32_t l, int32_t t, int32_t r, int32_t b)
        : left(l), top(t), right(r), bottom(b) {}

    int32_t width() const { return right - left; }
    int32_t height() const { return bottom - top; }
    bool isZero() const { return left == 0 && top == 0 && right == 0 && bottom == 0; }
};

struct LImage {
    int width = 1;
    int height = 1;
    // 0xAARRGGBB (little-endian BGRA), opaque A=0xFF
    std::vector<uint32_t> pixels;
    uint32_t version = 1;
    // Optional live backing bitmap (for member.image.copyPixels mutating a cast member in place)
    std::shared_ptr<BitmapData> backingBitmap;

    LImage(int w, int h) : width(std::max(1, w)), height(std::max(1, h)), pixels(size_t(width) * height, 0xFFFFFFFFu) {}
    explicit LImage(std::shared_ptr<BitmapData> bmp)
        : width(bmp ? std::max(1, bmp->width) : 1),
          height(bmp ? std::max(1, bmp->height) : 1),
          backingBitmap(std::move(bmp)) {
        if (!backingBitmap) pixels.assign(size_t(width) * height, 0xFFFFFFFFu);
    }

    const uint32_t* pixelData() const { return backingBitmap ? backingBitmap->pixels.data() : pixels.data(); }
    uint32_t* pixelData() { return backingBitmap ? backingBitmap->pixels.data() : pixels.data(); }
    std::shared_ptr<LImage> duplicate() const;
    void copyPixels(const LImage& src, const LRect& dstRect, const LRect& srcRect);
    void fill(const LRect& r, uint32_t argb);
};

struct LVal {
    enum class Kind : uint8_t {
        Void = 0,
        Int,
        Float,
        String,
        Symbol,
        Point,
        Rect,
        List,
        PropList,
        ScriptRef,
        Instance,
        SpriteRef,
        MemberRef,
        CastLibRef,
        SoundRef,
        ImageRef,
        Color,
        StageRef,
        ArgList,      // internal VM stack marker
        PassSentinel, // returned when pass() is executed
    };

    Kind kind = Kind::Void;
    int32_t i = 0;      // Int, ScriptRef, SpriteRef, CastLibRef, SoundRef, Color(0x00RRGGBB), ArgList(expectRet)
    double f = 0.0;     // Float
    std::string s;      // String, Symbol (original casing)
    std::string sLower; // Symbol lowercased

    std::shared_ptr<LPoint> pt;
    std::shared_ptr<LRect> rc;
    std::shared_ptr<LList> list;
    std::shared_ptr<LPropList> plist;
    std::shared_ptr<ScriptInstance> inst;
    std::shared_ptr<MemberData> mem;
    std::shared_ptr<LImage> img;
    std::vector<LVal> argList; // for Kind::ArgList

    static LVal makeVoid() { return LVal{}; }
    static LVal makeInt(int32_t v) { LVal x; x.kind = Kind::Int; x.i = v; return x; }
    static LVal makeBool(bool b) { return makeInt(b ? 1 : 0); }
    static LVal makeFloat(double v) { LVal x; x.kind = Kind::Float; x.f = v; return x; }
    static LVal makeString(std::string v) { LVal x; x.kind = Kind::String; x.s = std::move(v); return x; }
    static LVal makeSymbol(std::string v) {
        LVal x;
        x.kind = Kind::Symbol;
        x.s = std::move(v);
        x.sLower = asciiLower(x.s);
        return x;
    }
    static LVal makePoint(double h, double v, bool hf = false, bool vf = false) {
        LVal x; x.kind = Kind::Point; x.pt = std::make_shared<LPoint>(h, v, hf, vf); return x;
    }
    static LVal makePoint(std::shared_ptr<LPoint> p) { LVal x; x.kind = Kind::Point; x.pt = std::move(p); return x; }
    static LVal makeRect(double l, double t, double r, double b) {
        LVal x; x.kind = Kind::Rect; x.rc = std::make_shared<LRect>(l, t, r, b); return x;
    }
    static LVal makeRect(int32_t l, int32_t t, int32_t r, int32_t b) {
        LVal x; x.kind = Kind::Rect; x.rc = std::make_shared<LRect>(l, t, r, b); return x;
    }
    static LVal makeRect(std::shared_ptr<LRect> r) { LVal x; x.kind = Kind::Rect; x.rc = std::move(r); return x; }
    static LVal makeList();
    static LVal makeList(std::shared_ptr<LList> l) { LVal x; x.kind = Kind::List; x.list = std::move(l); return x; }
    static LVal makePropList();
    static LVal makePropList(std::shared_ptr<LPropList> p) { LVal x; x.kind = Kind::PropList; x.plist = std::move(p); return x; }
    static LVal makeScriptRef(int scriptId) { LVal x; x.kind = Kind::ScriptRef; x.i = scriptId; return x; }
    static LVal makeInstance(std::shared_ptr<ScriptInstance> ins) { LVal x; x.kind = Kind::Instance; x.inst = std::move(ins); return x; }
    static LVal makeSpriteRef(int ch) { LVal x; x.kind = Kind::SpriteRef; x.i = ch; return x; }
    static LVal makeMemberRef(std::shared_ptr<MemberData> m) { LVal x; x.kind = Kind::MemberRef; x.mem = std::move(m); return x; }
    static LVal makeCastLibRef(int num) { LVal x; x.kind = Kind::CastLibRef; x.i = num; return x; }
    static LVal makeSoundRef(int ch) { LVal x; x.kind = Kind::SoundRef; x.i = ch; return x; }
    static LVal makeImageRef(std::shared_ptr<LImage> im) { LVal x; x.kind = Kind::ImageRef; x.img = std::move(im); return x; }
    static LVal makeColor(uint32_t rgb) { LVal x; x.kind = Kind::Color; x.i = static_cast<int32_t>(rgb & 0xFFFFFFu); return x; }
    static LVal makeStageRef() { LVal x; x.kind = Kind::StageRef; return x; }
    static LVal makePass() { LVal x; x.kind = Kind::PassSentinel; return x; }

    bool isVoid() const { return kind == Kind::Void; }
    bool isInt() const { return kind == Kind::Int; }
    bool isFloat() const { return kind == Kind::Float; }
    bool isNumber() const { return kind == Kind::Int || kind == Kind::Float; }

    int32_t toInt() const;
    double toFloat() const;
    bool toBool() const;
    std::string toString() const;
};

struct LList {
    std::vector<LVal> items;
};

struct LPropList {
    // Preserve insertion order for iteration/getAt/getPropAt; keys can be any LVal
    // (symbols, strings, ints, ScriptInstances as in Class_ObjectTable, etc.).
    struct Entry {
        LVal key;
        LVal value;
    };
    std::vector<Entry> entries;

    int findIndex(const LVal& key) const;
    int findIndexByName(const std::string& lowerName) const;
    LVal get(const LVal& key) const;
    LVal getByName(const std::string& lowerName) const;
    void set(const LVal& key, const LVal& val);
    void setByName(const std::string& name, bool isSymbol, const LVal& val);
    void addProp(const LVal& key, const LVal& val);
};

struct ScriptInstance {
    int scriptId = -1;
    // Case-insensitive property storage (key = lowercased property name)
    std::unordered_map<std::string, LVal> props;

    // Convenience for sprite behaviors: spriteNum is stored as property "spritenum"
    void setPropOwn(const std::string& lowerName, const LVal& val);
    bool hasPropOwn(const std::string& lowerName) const;
    LVal* findPropPtr(const std::string& lowerName);
    const LVal* findPropPtr(const std::string& lowerName) const;
    std::shared_ptr<ScriptInstance> getAncestor() const;
};

inline LVal LVal::makeList() {
    LVal x;
    x.kind = Kind::List;
    x.list = std::make_shared<LList>();
    return x;
}

inline LVal LVal::makePropList() {
    LVal x;
    x.kind = Kind::PropList;
    x.plist = std::make_shared<LPropList>();
    return x;
}

// Lingo arithmetic & comparison helpers (Director 8 semantics)
LVal lingoAdd(const LVal& a, const LVal& b);
LVal lingoSub(const LVal& a, const LVal& b);
LVal lingoMul(const LVal& a, const LVal& b);
LVal lingoDiv(const LVal& a, const LVal& b);
LVal lingoMod(const LVal& a, const LVal& b);
LVal lingoNeg(const LVal& a);
bool lingoEquals(const LVal& a, const LVal& b);
int lingoCompare(const LVal& a, const LVal& b);
bool lingoLess(const LVal& a, const LVal& b);
bool lingoLessEqual(const LVal& a, const LVal& b);
LVal lingoJoinStr(const LVal& a, const LVal& b);
LVal lingoJoinPadStr(const LVal& a, const LVal& b);
bool lingoContainsStr(const LVal& haystack, const LVal& needle);
bool lingoStartsStr(const LVal& haystack, const LVal& needle);

// Convert InitVal (from score behavior initializer) to LVal
LVal initValToLVal(const InitVal& iv);

} // namespace bb
