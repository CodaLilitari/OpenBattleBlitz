#include "lingo_value.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace bb {

int LPropList::findIndex(const LVal& key) const {
    for (size_t i = 0; i < entries.size(); ++i) {
        if (lingoEquals(entries[i].key, key)) return static_cast<int>(i);
    }
    return -1;
}

int LPropList::findIndexByName(const std::string& lowerName) const {
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& k = entries[i].key;
        if (k.kind == LVal::Kind::Symbol && k.sLower == lowerName) return static_cast<int>(i);
        if (k.kind == LVal::Kind::String && asciiLower(k.s) == lowerName) return static_cast<int>(i);
    }
    return -1;
}

LVal LPropList::get(const LVal& key) const {
    int idx = findIndex(key);
    return idx >= 0 ? entries[idx].value : LVal::makeVoid();
}

LVal LPropList::getByName(const std::string& lowerName) const {
    int idx = findIndexByName(lowerName);
    return idx >= 0 ? entries[idx].value : LVal::makeVoid();
}

void LPropList::set(const LVal& key, const LVal& val) {
    int idx = findIndex(key);
    if (idx >= 0) {
        entries[idx].value = val;
    } else {
        entries.push_back({key, val});
    }
}

void LPropList::setByName(const std::string& name, bool isSymbol, const LVal& val) {
    int idx = findIndexByName(asciiLower(name));
    if (idx >= 0) {
        entries[idx].value = val;
    } else {
        entries.push_back({isSymbol ? LVal::makeSymbol(name) : LVal::makeString(name), val});
    }
}

void LPropList::addProp(const LVal& key, const LVal& val) {
    entries.push_back({key, val});
}

std::shared_ptr<LImage> LImage::duplicate() const {
    auto copy = std::make_shared<LImage>(width, height);
    const uint32_t* src = pixelData();
    if (src) copy->pixels.assign(src, src + size_t(width) * height);
    return copy;
}

void LImage::copyPixels(const LImage& src, const LRect& dstRect, const LRect& srcRect) {
    int dw = dstRect.width(), dh = dstRect.height();
    int sw = srcRect.width(), sh = srcRect.height();
    if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return;

    int x0 = std::max(0, dstRect.left);
    int y0 = std::max(0, dstRect.top);
    int x1 = std::min(width, dstRect.right);
    int y1 = std::min(height, dstRect.bottom);
    if (x1 <= x0 || y1 <= y0) return;

    uint32_t* dstPx = pixelData();
    const uint32_t* srcPx = src.pixelData();
    if (!dstPx || !srcPx) return;

    for (int y = y0; y < y1; ++y) {
        int sy = srcRect.top + ((y - dstRect.top) * sh) / dh;
        if (sy < 0 || sy >= src.height) continue;
        for (int x = x0; x < x1; ++x) {
            int sx = srcRect.left + ((x - dstRect.left) * sw) / dw;
            if (sx < 0 || sx >= src.width) continue;
            dstPx[size_t(y) * width + x] = srcPx[size_t(sy) * src.width + sx];
        }
    }
    ++version;
    if (backingBitmap) {
        backingBitmap->matteMask.clear();
        ++backingBitmap->version;
    }
}

void LImage::fill(const LRect& r, uint32_t argb) {
    int x0 = std::max(0, r.left);
    int y0 = std::max(0, r.top);
    int x1 = std::min(width, r.right);
    int y1 = std::min(height, r.bottom);
    uint32_t* dstPx = pixelData();
    if (!dstPx) return;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            dstPx[size_t(y) * width + x] = argb | 0xFF000000u;
        }
    }
    ++version;
    if (backingBitmap) {
        backingBitmap->matteMask.clear();
        ++backingBitmap->version;
    }
}

void ScriptInstance::setPropOwn(const std::string& lowerName, const LVal& val) {
    props[lowerName] = val;
}

bool ScriptInstance::hasPropOwn(const std::string& lowerName) const {
    return props.find(lowerName) != props.end();
}

std::shared_ptr<ScriptInstance> ScriptInstance::getAncestor() const {
    auto it = props.find("ancestor");
    if (it != props.end() && it->second.kind == LVal::Kind::Instance) {
        return it->second.inst;
    }
    return nullptr;
}

LVal* ScriptInstance::findPropPtr(const std::string& lowerName) {
    auto it = props.find(lowerName);
    if (it != props.end()) return &it->second;
    auto anc = getAncestor();
    if (anc && anc.get() != this) return anc->findPropPtr(lowerName);
    return nullptr;
}

const LVal* ScriptInstance::findPropPtr(const std::string& lowerName) const {
    auto it = props.find(lowerName);
    if (it != props.end()) return &it->second;
    auto anc = getAncestor();
    if (anc && anc.get() != this) return anc->findPropPtr(lowerName);
    return nullptr;
}

int32_t LVal::toInt() const {
    switch (kind) {
        case Kind::Int: return i;
        case Kind::Float: return lingoInteger(f);
        case Kind::Void: return 0;
        case Kind::String: return static_cast<int32_t>(std::strtol(s.c_str(), nullptr, 10));
        default: return 0;
    }
}

double LVal::toFloat() const {
    switch (kind) {
        case Kind::Float: return f;
        case Kind::Int: return static_cast<double>(i);
        case Kind::Void: return 0.0;
        case Kind::String: return std::strtod(s.c_str(), nullptr);
        default: return 0.0;
    }
}

bool LVal::toBool() const {
    switch (kind) {
        case Kind::Void: return false;
        case Kind::Int: return i != 0;
        case Kind::Float: return f != 0.0;
        case Kind::String: return !s.empty();
        default: return true;
    }
}

std::string LVal::toString() const {
    char buf[128];
    switch (kind) {
        case Kind::Void: return "<Void>";
        case Kind::Int:
            std::snprintf(buf, sizeof(buf), "%d", i);
            return buf;
        case Kind::Float:
            std::snprintf(buf, sizeof(buf), "%.4f", f);
            return buf;
        case Kind::String: return s;
        case Kind::Symbol: return s;
        case Kind::Point:
            if (!pt) return "point(0, 0)";
            std::snprintf(buf, sizeof(buf), "point(%.6g, %.6g)", pt->locH, pt->locV);
            return buf;
        case Kind::Rect:
            if (!rc) return "rect(0, 0, 0, 0)";
            std::snprintf(buf, sizeof(buf), "rect(%d, %d, %d, %d)", rc->left, rc->top, rc->right, rc->bottom);
            return buf;
        case Kind::MemberRef:
            if (!mem) return "(member 0 of castLib 0)";
            std::snprintf(buf, sizeof(buf), "(member %d of castLib %d)", mem->number, mem->castLib);
            return buf;
        case Kind::SpriteRef:
            std::snprintf(buf, sizeof(buf), "(sprite %d)", i);
            return buf;
        default: return "";
    }
}

// =========================================================================
// Lingo operators
// =========================================================================
LVal lingoAdd(const LVal& a, const LVal& b) {
    if (a.kind == LVal::Kind::Point && b.kind == LVal::Kind::Point && a.pt && b.pt) {
        return LVal::makePoint(a.pt->locH + b.pt->locH, a.pt->locV + b.pt->locV,
                               a.pt->hIsFloat || b.pt->hIsFloat, a.pt->vIsFloat || b.pt->vIsFloat);
    }
    if (a.kind == LVal::Kind::Rect && b.kind == LVal::Kind::Rect && a.rc && b.rc) {
        return LVal::makeRect(a.rc->left + b.rc->left, a.rc->top + b.rc->top,
                              a.rc->right + b.rc->right, a.rc->bottom + b.rc->bottom);
    }
    if (a.kind == LVal::Kind::Point && b.isNumber() && a.pt) {
        double v = b.toFloat();
        bool fl = b.isFloat();
        return LVal::makePoint(a.pt->locH + v, a.pt->locV + v, a.pt->hIsFloat || fl, a.pt->vIsFloat || fl);
    }
    if (a.kind == LVal::Kind::Rect && b.isNumber() && a.rc) {
        int32_t v = b.toInt();
        return LVal::makeRect(a.rc->left + v, a.rc->top + v, a.rc->right + v, a.rc->bottom + v);
    }
    if (a.kind == LVal::Kind::Float || b.kind == LVal::Kind::Float) {
        return LVal::makeFloat(a.toFloat() + b.toFloat());
    }
    return LVal::makeInt(a.toInt() + b.toInt());
}

LVal lingoSub(const LVal& a, const LVal& b) {
    if (a.kind == LVal::Kind::Point && b.kind == LVal::Kind::Point && a.pt && b.pt) {
        return LVal::makePoint(a.pt->locH - b.pt->locH, a.pt->locV - b.pt->locV,
                               a.pt->hIsFloat || b.pt->hIsFloat, a.pt->vIsFloat || b.pt->vIsFloat);
    }
    if (a.kind == LVal::Kind::Rect && b.kind == LVal::Kind::Rect && a.rc && b.rc) {
        return LVal::makeRect(a.rc->left - b.rc->left, a.rc->top - b.rc->top,
                              a.rc->right - b.rc->right, a.rc->bottom - b.rc->bottom);
    }
    if (a.kind == LVal::Kind::Point && b.isNumber() && a.pt) {
        double v = b.toFloat();
        bool fl = b.isFloat();
        return LVal::makePoint(a.pt->locH - v, a.pt->locV - v, a.pt->hIsFloat || fl, a.pt->vIsFloat || fl);
    }
    if (a.kind == LVal::Kind::Float || b.kind == LVal::Kind::Float) {
        return LVal::makeFloat(a.toFloat() - b.toFloat());
    }
    return LVal::makeInt(a.toInt() - b.toInt());
}

LVal lingoMul(const LVal& a, const LVal& b) {
    if (a.kind == LVal::Kind::Point && b.isNumber() && a.pt) {
        double v = b.toFloat();
        bool fl = b.isFloat();
        return LVal::makePoint(a.pt->locH * v, a.pt->locV * v, a.pt->hIsFloat || fl, a.pt->vIsFloat || fl);
    }
    if (b.kind == LVal::Kind::Point && a.isNumber() && b.pt) {
        double v = a.toFloat();
        bool fl = a.isFloat();
        return LVal::makePoint(b.pt->locH * v, b.pt->locV * v, b.pt->hIsFloat || fl, b.pt->vIsFloat || fl);
    }
    if (a.kind == LVal::Kind::Point && b.kind == LVal::Kind::Point && a.pt && b.pt) {
        return LVal::makePoint(a.pt->locH * b.pt->locH, a.pt->locV * b.pt->locV,
                               a.pt->hIsFloat || b.pt->hIsFloat, a.pt->vIsFloat || b.pt->vIsFloat);
    }
    if (a.kind == LVal::Kind::Rect && b.isNumber() && a.rc) {
        double v = b.toFloat();
        return LVal::makeRect(a.rc->left * v, a.rc->top * v, a.rc->right * v, a.rc->bottom * v);
    }
    if (b.kind == LVal::Kind::Rect && a.isNumber() && b.rc) {
        double v = a.toFloat();
        return LVal::makeRect(b.rc->left * v, b.rc->top * v, b.rc->right * v, b.rc->bottom * v);
    }
    if (a.kind == LVal::Kind::Float || b.kind == LVal::Kind::Float) {
        return LVal::makeFloat(a.toFloat() * b.toFloat());
    }
    return LVal::makeInt(static_cast<int32_t>(int64_t(a.toInt()) * int64_t(b.toInt())));
}

LVal lingoDiv(const LVal& a, const LVal& b) {
    if (a.kind == LVal::Kind::Point && b.isNumber() && a.pt) {
        if (b.isFloat()) {
            double d = b.toFloat();
            if (d == 0.0) return LVal::makePoint(0.0, 0.0, true, true);
            return LVal::makePoint(a.pt->locH / d, a.pt->locV / d, true, true);
        } else {
            int32_t di = b.toInt();
            if (di == 0) return LVal::makePoint(0.0, 0.0);
            double h = a.pt->hIsFloat ? (a.pt->locH / double(di)) : double(int32_t(a.pt->locH) / di);
            double v = a.pt->vIsFloat ? (a.pt->locV / double(di)) : double(int32_t(a.pt->locV) / di);
            return LVal::makePoint(h, v, a.pt->hIsFloat, a.pt->vIsFloat);
        }
    }
    if (a.kind == LVal::Kind::Rect && b.isNumber() && a.rc) {
        double d = b.toFloat();
        if (d == 0.0) return LVal::makeRect(0, 0, 0, 0);
        if (b.isFloat()) {
            return LVal::makeRect(a.rc->left / d, a.rc->top / d, a.rc->right / d, a.rc->bottom / d);
        }
        int32_t di = b.toInt();
        return LVal::makeRect(a.rc->left / di, a.rc->top / di, a.rc->right / di, a.rc->bottom / di);
    }
    if (a.kind == LVal::Kind::Float || b.kind == LVal::Kind::Float) {
        double d = b.toFloat();
        return LVal::makeFloat(d == 0.0 ? 0.0 : (a.toFloat() / d));
    }
    int32_t di = b.toInt();
    return LVal::makeInt(di == 0 ? 0 : (a.toInt() / di));
}

LVal lingoMod(const LVal& a, const LVal& b) {
    int32_t di = b.toInt();
    return LVal::makeInt(di == 0 ? 0 : (a.toInt() % di));
}

LVal lingoNeg(const LVal& a) {
    if (a.kind == LVal::Kind::Point && a.pt) {
        return LVal::makePoint(-a.pt->locH, -a.pt->locV, a.pt->hIsFloat, a.pt->vIsFloat);
    }
    if (a.kind == LVal::Kind::Rect && a.rc) {
        return LVal::makeRect(-a.rc->left, -a.rc->top, -a.rc->right, -a.rc->bottom);
    }
    if (a.kind == LVal::Kind::Float) return LVal::makeFloat(-a.f);
    return LVal::makeInt(-a.toInt());
}

bool lingoEquals(const LVal& a, const LVal& b) {
    if (a.kind == LVal::Kind::Void && b.kind == LVal::Kind::Void) return true;
    if ((a.kind == LVal::Kind::Void && b.isNumber()) || (b.kind == LVal::Kind::Void && a.isNumber())) {
        return a.toFloat() == b.toFloat();
    }
    if (a.isNumber() && b.isNumber()) {
        return a.toFloat() == b.toFloat();
    }
    if (a.kind == LVal::Kind::String && b.kind == LVal::Kind::String) {
        return asciiLower(a.s) == asciiLower(b.s);
    }
    if (a.kind == LVal::Kind::Symbol && b.kind == LVal::Kind::Symbol) {
        return a.sLower == b.sLower;
    }
    if (a.kind == LVal::Kind::Point && b.kind == LVal::Kind::Point && a.pt && b.pt) {
        return a.pt->locH == b.pt->locH && a.pt->locV == b.pt->locV;
    }
    if (a.kind == LVal::Kind::Rect && b.kind == LVal::Kind::Rect && a.rc && b.rc) {
        return a.rc->left == b.rc->left && a.rc->top == b.rc->top &&
               a.rc->right == b.rc->right && a.rc->bottom == b.rc->bottom;
    }
    if (a.kind == LVal::Kind::Instance && b.kind == LVal::Kind::Instance) {
        return a.inst.get() == b.inst.get();
    }
    if (a.kind == LVal::Kind::MemberRef && b.kind == LVal::Kind::MemberRef) {
        if (!a.mem && !b.mem) return true;
        if (!a.mem || !b.mem) return false;
        return a.mem->castLib == b.mem->castLib && a.mem->number == b.mem->number;
    }
    if (a.kind == LVal::Kind::SpriteRef && b.kind == LVal::Kind::SpriteRef) {
        return a.i == b.i;
    }
    if (a.kind == LVal::Kind::ScriptRef && b.kind == LVal::Kind::ScriptRef) {
        return a.i == b.i;
    }
    if (a.kind == LVal::Kind::CastLibRef && b.kind == LVal::Kind::CastLibRef) {
        return a.i == b.i;
    }
    if (a.kind == LVal::Kind::Color && b.kind == LVal::Kind::Color) {
        return a.i == b.i;
    }
    if (a.kind == LVal::Kind::List && b.kind == LVal::Kind::List && a.list && b.list) {
        if (a.list->items.size() != b.list->items.size()) return false;
        for (size_t i = 0; i < a.list->items.size(); ++i) {
            if (!lingoEquals(a.list->items[i], b.list->items[i])) return false;
        }
        return true;
    }
    return false;
}

int lingoCompare(const LVal& a, const LVal& b) {
    if (a.kind == LVal::Kind::String && b.kind == LVal::Kind::String) {
        std::string la = asciiLower(a.s), lb = asciiLower(b.s);
        return la < lb ? -1 : (la > lb ? 1 : 0);
    }
    if (a.kind == LVal::Kind::Symbol && b.kind == LVal::Kind::Symbol) {
        return a.sLower < b.sLower ? -1 : (a.sLower > b.sLower ? 1 : 0);
    }
    double fa = a.toFloat(), fb = b.toFloat();
    return fa < fb ? -1 : (fa > fb ? 1 : 0);
}

// Lingo point relations require BOTH coordinates to satisfy the operator.
// Crossed coordinates can be incomparable. A three-way comparison (or the
// ordering used to sort lists) cannot express these predicates.
bool lingoLess(const LVal& a, const LVal& b) {
    if (a.pt && b.pt)
        return a.pt->locH < b.pt->locH && a.pt->locV < b.pt->locV;
    return lingoCompare(a, b) < 0;
}

bool lingoLessEqual(const LVal& a, const LVal& b) {
    if (a.pt && b.pt)
        return a.pt->locH <= b.pt->locH && a.pt->locV <= b.pt->locV;
    return lingoCompare(a, b) <= 0;
}

LVal lingoJoinStr(const LVal& a, const LVal& b) {
    std::string sa = (a.kind == LVal::Kind::Void) ? "" : a.toString();
    std::string sb = (b.kind == LVal::Kind::Void) ? "" : b.toString();
    return LVal::makeString(sa + sb);
}

LVal lingoJoinPadStr(const LVal& a, const LVal& b) {
    std::string sa = (a.kind == LVal::Kind::Void) ? "" : a.toString();
    std::string sb = (b.kind == LVal::Kind::Void) ? "" : b.toString();
    return LVal::makeString(sa + " " + sb);
}

bool lingoContainsStr(const LVal& haystack, const LVal& needle) {
    std::string h = asciiLower(haystack.toString());
    std::string n = asciiLower(needle.toString());
    return h.find(n) != std::string::npos;
}

bool lingoStartsStr(const LVal& haystack, const LVal& needle) {
    std::string h = asciiLower(haystack.toString());
    std::string n = asciiLower(needle.toString());
    return h.size() >= n.size() && h.compare(0, n.size(), n) == 0;
}

LVal initValToLVal(const InitVal& iv) {
    switch (iv.kind) {
        case InitVal::Kind::Null: return LVal::makeVoid();
        case InitVal::Kind::Int: return LVal::makeInt(iv.i);
        case InitVal::Kind::Float: return LVal::makeFloat(iv.f);
        case InitVal::Kind::String: return LVal::makeString(iv.s);
        case InitVal::Kind::Symbol: return LVal::makeSymbol(iv.s);
        case InitVal::Kind::List: {
            LVal out = LVal::makeList();
            for (const auto& e : iv.list) out.list->items.push_back(initValToLVal(e));
            return out;
        }
        case InitVal::Kind::PropList: {
            LVal out = LVal::makePropList();
            for (const auto& [k, v] : iv.propList) out.plist->setByName(k, true, initValToLVal(v));
            return out;
        }
    }
    return LVal::makeVoid();
}

} // namespace bb
