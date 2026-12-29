#include "director_loader.hpp"
#include "rifx.hpp"
#include "zip_reader.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../third_party/dr_mp3.h"
#include "../third_party/stb_image.h"

namespace bb {

namespace {

std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string toUpper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

inline uint16_t leU16(const uint8_t* d, size_t o) {
    return static_cast<uint16_t>(d[o] | (uint16_t(d[o + 1]) << 8));
}
inline uint32_t leU32(const uint8_t* d, size_t o) {
    return uint32_t(d[o]) | (uint32_t(d[o + 1]) << 8) | (uint32_t(d[o + 2]) << 16) | (uint32_t(d[o + 3]) << 24);
}

std::string decodeLatin1(const uint8_t* d, size_t n) {
    return std::string(reinterpret_cast<const char*>(d), n);
}

std::string normalizeLineBreaks(const uint8_t* d, size_t n) {
    std::string out;
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if (d[i] == '\r') {
            if (i + 1 < n && d[i + 1] == '\n') ++i;
            out.push_back('\n');
        } else {
            out.push_back(static_cast<char>(d[i]));
        }
    }
    return out;
}

// =========================================================================
// PE RT_RCDATA reader (for Dirapi.dll built-in palettes)
// =========================================================================
std::map<int, std::vector<uint8_t>> readPeResources(const std::vector<uint8_t>& d, uint32_t wantType) {
    std::map<int, std::vector<uint8_t>> out;
    if (d.size() < 0x40 || d[0] != 0x4D || d[1] != 0x5A) return out;
    // Compare without adding. A damaged offset near 2^32 would wrap past the check.
    const uint32_t pe = leU32(d.data(), 0x3C);
    if (pe > d.size() - 24 || leU32(d.data(), pe) != 0x4550u) return out;
    uint16_t nSec = leU16(d.data(), pe + 6);
    uint16_t optSz = leU16(d.data(), pe + 20);
    int64_t rsrcVa = -1, rsrcRaw = -1;
    for (uint16_t i = 0; i < nSec; ++i) {
        size_t o = pe + 24 + optSz + size_t(i) * 40;
        if (o + 40 > d.size()) break;
        std::string name;
        for (int k = 0; k < 8 && d[o + k]; ++k) name.push_back(static_cast<char>(d[o + k]));
        if (name == ".rsrc") {
            rsrcVa = leU32(d.data(), o + 12);
            rsrcRaw = leU32(d.data(), o + 20);
            break;
        }
    }
    if (rsrcVa < 0 || rsrcRaw < 0) return out;

    struct DirEnt { uint32_t id; bool named; uint32_t ptr; };
    auto readDir = [&](uint32_t off, uint32_t most = 0xFFFFFFFFu) -> std::vector<DirEnt> {
        std::vector<DirEnt> res;
        size_t base = static_cast<size_t>(rsrcRaw) + off;
        if (base + 16 > d.size()) return res;
        uint32_t n = uint32_t(leU16(d.data(), base + 12)) + uint32_t(leU16(d.data(), base + 14));
        for (uint32_t k = 0; k < std::min(n, most); ++k) {
            size_t eo = base + 16 + size_t(k) * 8;
            if (eo + 8 > d.size()) break;
            uint32_t id = leU32(d.data(), eo);
            uint32_t ptr = leU32(d.data(), eo + 4);
            res.push_back({id & 0x7FFFFFFFu, (id & 0x80000000u) != 0, ptr});
        }
        return res;
    };

    auto root = readDir(0);
    uint32_t typeSub = 0;
    bool found = false;
    for (const auto& e : root) {
        if (!e.named && e.id == wantType && (e.ptr & 0x80000000u)) {
            typeSub = e.ptr & 0x7FFFFFFFu;
            found = true;
            break;
        }
    }
    if (!found) return out;

    for (const auto& idEnt : readDir(typeSub)) {
        if (idEnt.named) continue;
        // The tree is type, name, language, then data. Take the first language
        // and go no deeper, since a damaged folder can point back at itself.
        uint32_t ptr = idEnt.ptr;
        if (ptr & 0x80000000u) {
            auto langs = readDir(ptr & 0x7FFFFFFFu, 1);
            if (langs.empty() || (langs[0].ptr & 0x80000000u)) continue;
            ptr = langs[0].ptr;
        }
        size_t dataEnt = static_cast<size_t>(rsrcRaw) + ptr;
        if (dataEnt + 8 > d.size()) continue;
        uint32_t rva = leU32(d.data(), dataEnt);
        uint32_t sz = leU32(d.data(), dataEnt + 4);
        int64_t fo = int64_t(rva) - rsrcVa + rsrcRaw;
        if (fo >= 0 && static_cast<size_t>(fo) + sz <= d.size()) {
            out[static_cast<int>(idEnt.id)] =
                std::vector<uint8_t>(d.begin() + fo, d.begin() + fo + sz);
        }
    }
    return out;
}

// =========================================================================
// Palettes
// =========================================================================
std::vector<uint32_t> systemMacPalette() {
    std::vector<uint32_t> out;
    out.reserve(256);
    for (int i = 0; i < 215; ++i) {
        int r = 5 - (i / 36);
        int g = 5 - ((i / 6) % 6);
        int b = 5 - (i % 6);
        out.push_back((uint32_t(r * 0x33) << 16) | (uint32_t(g * 0x33) << 8) | uint32_t(b * 0x33));
    }
    const uint32_t ramp[10] = {0xEE, 0xDD, 0xBB, 0xAA, 0x88, 0x77, 0x55, 0x44, 0x22, 0x11};
    for (uint32_t v : ramp) out.push_back(v << 16);
    for (uint32_t v : ramp) out.push_back(v << 8);
    for (uint32_t v : ramp) out.push_back(v);
    for (uint32_t v : ramp) out.push_back((v << 16) | (v << 8) | v);
    out.push_back(0);
    return out;
}

std::vector<uint32_t> grayscalePalette() {
    std::vector<uint32_t> out(256);
    for (int i = 0; i < 256; ++i) {
        uint32_t v = static_cast<uint32_t>(255 - i);
        out[i] = (v << 16) | (v << 8) | v;
    }
    return out;
}

bool decodePaletteResource(const std::vector<uint8_t>& d, std::vector<uint32_t>& out) {
    struct Rec { int i; uint8_t r, g, b; };
    std::vector<Rec> recs;
    for (size_t o = 0; o + 4 <= d.size(); o += 4) {
        int idx = d[o + 1];
        if (!recs.empty() && idx <= recs.back().i) break;
        recs.push_back({idx, d[o], d[o + 3], d[o + 2]});
        if (idx == 255) break;
    }
    if (recs.empty() || recs.front().i != 0 || recs.back().i != 255) return false;
    out.assign(256, 0);
    out[0] = (uint32_t(recs[0].r) << 16) | (uint32_t(recs[0].g) << 8) | recs[0].b;
    for (size_t k = 1; k < recs.size(); ++k) {
        const auto& a = recs[k - 1];
        const auto& b = recs[k];
        int n = b.i - a.i;
        for (int j = 1; j <= n; ++j) {
            auto ch = [&](int av, int bv) -> uint32_t {
                return static_cast<uint32_t>(std::lround(double(av) + double(bv - av) * double(j) / double(n)));
            };
            out[a.i + j] = (ch(a.r, b.r) << 16) | (ch(a.g, b.g) << 8) | ch(a.b, b.b);
        }
    }
    return true;
}

std::string builtInPaletteName(int id) {
    switch (id) {
        case -1: return "systemMac";
        case -2: return "rainbow";
        case -3: return "grayscale";
        case -4: return "pastels";
        case -5: return "vivid";
        case -6: return "ntsc";
        case -7: return "metallic";
        case -102: return "systemWin";
        default: return "";
    }
}

int builtInPaletteResId(int id) {
    switch (id) {
        case -1: return 41;
        case -2: return 42;
        case -3: return 43;
        case -4: return 44;
        case -5: return 45;
        case -6: return 46;
        case -7: return 47;
        case -101: return 142;
        case -102: return 141;
        default: return -1;
    }
}

class BuiltInPalettes {
public:
    explicit BuiltInPalettes(const std::map<int, std::vector<uint8_t>>& res)
        : resources_(res), mac_(systemMacPalette()), gray_(grayscalePalette()) {}

    const std::vector<uint32_t>& get(int id) {
        auto it = cache_.find(id);
        if (it != cache_.end()) return it->second;
        int resId = builtInPaletteResId(id);
        if (resId >= 0) {
            auto rit = resources_.find(resId);
            if (rit != resources_.end()) {
                std::vector<uint32_t> pal;
                if (decodePaletteResource(rit->second, pal)) {
                    return cache_[id] = std::move(pal);
                }
            }
        }
        if (id == -3) return cache_[id] = gray_;
        return cache_[id] = mac_;
    }

    const std::vector<uint32_t>& mac() const { return mac_; }

private:
    std::map<int, std::vector<uint8_t>> resources_;
    std::vector<uint32_t> mac_;
    std::vector<uint32_t> gray_;
    std::map<int, std::vector<uint32_t>> cache_;
};

std::vector<uint32_t> readClut(const std::vector<uint8_t>& d) {
    std::vector<uint32_t> out;
    auto c16 = [&](size_t o) -> uint32_t {
        uint32_t v = beU16(d.data(), o);
        return static_cast<uint32_t>(std::lround(double(v) * 255.0 / 65535.0));
    };
    for (size_t o = 0; o + 6 <= d.size(); o += 6) {
        out.push_back((c16(o) << 16) | (c16(o + 2) << 8) | c16(o + 4));
    }
    return out;
}

// =========================================================================
// Cast / KeyTable helpers
// =========================================================================
struct KeyEntry { int section; int owner; std::string tag; };

class KeyTable {
public:
    std::vector<KeyEntry> entries;
    std::unordered_map<int, std::vector<KeyEntry>> byOwner;

    void load(DirectorFile& f) {
        entries.clear();
        byOwner.clear();
        auto ids = f.idsWithTag("KEY*");
        if (ids.empty()) return;
        const auto* d = f.chunk(ids[0]);
        if (!d || d->size() < 12) return;
        ByteReader r(d->data(), d->size(), f.littleEndian);
        (void)r.u16();
        (void)r.u16();
        (void)r.u32();
        uint32_t used = r.u32();
        for (uint32_t i = 0; i < used && r.remaining() >= 12; ++i) {
            KeyEntry e;
            e.section = static_cast<int>(r.u32());
            e.owner = static_cast<int>(r.u32());
            e.tag = r.fourcc();
            entries.push_back(e);
            byOwner[e.owner].push_back(e);
        }
    }

    int ownedFirst(int owner, const std::string& tag) const {
        auto it = byOwner.find(owner);
        if (it == byOwner.end()) return -1;
        for (const auto& e : it->second) {
            if (e.tag == tag) return e.section;
        }
        return -1;
    }

    int ownerOf(int section) const {
        for (const auto& e : entries) {
            if (e.section == section) return e.owner;
        }
        return -1;
    }
};

std::vector<std::pair<const uint8_t*, size_t>> readOffsetList(const uint8_t* d, size_t len, size_t dataOffset) {
    std::vector<std::pair<const uint8_t*, size_t>> items;
    if (dataOffset + 2 > len) return items;
    uint16_t count = beU16(d, dataOffset);
    if (dataOffset + 2 + size_t(count) * 4 + 4 > len) return items;
    std::vector<uint32_t> offs(count);
    for (uint16_t i = 0; i < count; ++i) offs[i] = beU32(d, dataOffset + 2 + size_t(i) * 4);
    uint32_t itemsLen = beU32(d, dataOffset + 2 + size_t(count) * 4);
    size_t base = dataOffset + 2 + size_t(count) * 4 + 4;
    for (uint16_t i = 0; i < count; ++i) {
        uint32_t start = offs[i];
        uint32_t end = (i + 1 < count) ? offs[i + 1] : itemsLen;
        if (end < start) end = start;
        size_t s = std::min(len, base + start);
        size_t e = std::min(len, base + end);
        items.push_back({d + s, e - s});
    }
    return items;
}

std::string readPascalItem(std::pair<const uint8_t*, size_t> item) {
    if (!item.first || item.second == 0) return "";
    size_t n = std::min<size_t>(item.first[0], item.second - 1);
    return decodeLatin1(item.first + 1, n);
}

struct CastListEntry {
    std::string name;
    std::string path;
    int preload = 0;
    int minMember = 0;
    int maxMember = 0;
    int id = 0;
};

const std::vector<uint8_t>* readConfig(DirectorFile& file) {
    auto ids = file.idsWithTag("DRCF");
    if (ids.empty()) ids = file.idsWithTag("VWCF");
    return ids.empty() ? nullptr : file.chunk(ids.front());
}

std::vector<CastListEntry> readCastList(DirectorFile& f) {
    std::vector<CastListEntry> out;
    auto ids = f.idsWithTag("MCsL");
    if (ids.empty()) return out;
    const auto* d = f.chunk(ids[0]);
    if (!d || d->size() < 12) return out;
    uint32_t dataOff = beU32(d->data(), 0);
    uint16_t castCount = beU16(d->data(), 6);
    uint16_t per = beU16(d->data(), 8);
    auto items = readOffsetList(d->data(), d->size(), dataOff);
    for (uint16_t i = 0; i < castCount; ++i) {
        auto getIt = [&](size_t k) -> std::pair<const uint8_t*, size_t> {
            size_t idx = size_t(i) * per + k;
            return idx < items.size() ? items[idx] : std::pair<const uint8_t*, size_t>{nullptr, 0};
        };
        CastListEntry e;
        e.name = readPascalItem(getIt(1));
        e.path = readPascalItem(getIt(2));
        auto pr = getIt(3);
        if (pr.first && pr.second >= 2) e.preload = beU16(pr.first, 0);
        auto idb = getIt(4);
        if (idb.first && idb.second >= 2) e.minMember = beU16(idb.first, 0);
        if (idb.first && idb.second >= 4) e.maxMember = beU16(idb.first, 2);
        if (idb.first && idb.second >= 8) e.id = static_cast<int>(beU32(idb.first, 4));
        out.push_back(std::move(e));
    }
    return out;
}

// =========================================================================
// Bitmap decoding (BITD + PackBits + palette resolution)
// =========================================================================
std::vector<uint8_t> unpackBits(const uint8_t* src, size_t srcLen, size_t outLen) {
    std::vector<uint8_t> out(outLen, 0);
    size_t i = 0, o = 0;
    while (i < srcLen && o < outLen) {
        uint8_t n = src[i++];
        if (n < 128) {
            for (int k = 0; k <= int(n) && o < outLen; ++k) {
                out[o++] = (i < srcLen) ? src[i++] : 0;
            }
        } else if (n > 128) {
            uint8_t v = (i < srcLen) ? src[i++] : 0;
            int count = 257 - int(n);
            for (int k = 0; k < count && o < outLen; ++k) {
                out[o++] = v;
            }
        }
    }
    return out;
}

size_t bitdRowBytes(int width, int depth) {
    if (depth == 32) return size_t(width) * 4;
    if (depth == 16) return size_t(width) * 2;
    if (depth == 8) return size_t(width + (width & 1));
    return size_t(((width * depth + 15) / 16) * 2);
}

// =========================================================================
// Sound decoding (Mac snd resource + MPEG-2 Layer III frame walk)
// =========================================================================
bool extractSoundChunk(const std::vector<uint8_t>& snd, SoundData& out) {
    if (snd.size() < 20) return false;
    uint16_t fmt = beU16(snd.data(), 0);
    size_t p = 0;
    if (fmt == 1) p = 4 + size_t(beU16(snd.data(), 2)) * 6;
    else if (fmt == 2) p = 4;
    else return false;
    if (p + 2 > snd.size()) return false;
    uint16_t nCmds = beU16(snd.data(), p);
    p += 2;
    int64_t hdr = -1;
    for (uint16_t i = 0; i < nCmds && p + 8 <= snd.size(); ++i, p += 8) {
        uint16_t cmd = beU16(snd.data(), p) & 0x7FFFu;
        if (cmd == 0x51 || cmd == 0x50) hdr = beU32(snd.data(), p + 4);
    }
    if (hdr < 0 || static_cast<size_t>(hdr) + 68 > snd.size()) return false;
    size_t h = static_cast<size_t>(hdr);
    if (snd[h + 20] != 0xFF) return false;

    out.sampleRate = static_cast<int>(beU32(snd.data(), h + 8) >> 16);
    out.sampleCount = static_cast<int>(beU32(snd.data(), h + 22));
    size_t dataOff = h + 64;
    out.skipSamples = static_cast<int>(beU32(snd.data(), dataOff));
    size_t mp3Start = dataOff + 4;
    if (mp3Start >= snd.size()) return false;

    // Walk MPEG frames to compute mpegSamples
    static const int kBrV1[4][15] = {
        {},
        {0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448},
        {0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384},
        {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320},
    };
    static const int kBrV2[4][15] = {
        {},
        {0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256},
        {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160},
        {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160},
    };
    static const int kRates[4][3] = {
        {11025, 12000, 8000},
        {0, 0, 0},
        {22050, 24000, 16000},
        {44100, 48000, 32000},
    };

    size_t pos = mp3Start;
    int mpegSamples = 0;
    while (pos + 4 <= snd.size()) {
        uint32_t fh = beU32(snd.data(), pos);
        if ((fh >> 21) != 0x7FFu) break;
        int ver = (fh >> 19) & 3;
        int lb = (fh >> 17) & 3;
        int bri = (fh >> 12) & 15;
        int sri = (fh >> 10) & 3;
        int pad = (fh >> 9) & 1;
        if (ver == 1 || lb == 0 || bri == 0 || bri == 15 || sri == 3) break;
        int layer = 4 - lb;
        int br = (ver == 3 ? kBrV1[layer][bri] : kBrV2[layer][bri]) * 1000;
        int sr = kRates[ver][sri];
        if (br <= 0 || sr <= 0) break;
        int fsz = 0, spf = 0;
        if (layer == 1) { fsz = ((12 * br) / sr + pad) * 4; spf = 384; }
        else if (layer == 2 || ver == 3) { fsz = (144 * br) / sr + pad; spf = 1152; }
        else { fsz = (72 * br) / sr + pad; spf = 576; }
        if (pos + size_t(fsz) > snd.size()) break;
        mpegSamples += spf;
        pos += size_t(fsz);
    }
    out.mpegSamples = mpegSamples;
    out.mp3Bytes.assign(snd.begin() + mp3Start, snd.begin() + pos);
    return !out.mp3Bytes.empty();
}

// =========================================================================
// Text / Field / FontMap / XMED
// =========================================================================
std::map<int, std::string> readFontMap(const std::vector<uint8_t>* d) {
    std::map<int, std::string> out;
    if (!d || d->size() < 8) return out;
    uint32_t mapLen = beU32(d->data(), 0);
    size_t mapStart = 8;
    size_t namesStart = mapStart + mapLen;
    if (mapStart + 28 > d->size()) return out;
    uint32_t count = beU32(d->data(), mapStart + 8);
    for (uint32_t i = 0; i < count; ++i) {
        size_t e = mapStart + 28 + size_t(i) * 8;
        if (e + 8 > namesStart || e + 8 > d->size()) break;
        uint32_t nameOff = beU32(d->data(), e);
        int fontId = beU16(d->data(), e + 6);
        size_t p = namesStart + nameOff;
        if (p + 4 > d->size()) continue;
        uint32_t n = beU32(d->data(), p);
        size_t avail = std::min<size_t>(n, d->size() - (p + 4));
        out[fontId] = decodeLatin1(d->data() + p + 4, avail);
    }
    return out;
}

void decodeFieldMember(const uint8_t* spec, size_t specLen,
                       const std::vector<uint8_t>* stxt,
                       const std::map<int, std::string>& fonts,
                       MemberData& out) {
    if (specLen >= 28) {
        int align = beI16(spec, 4);
        out.textData.alignment = (align == 1) ? "center" : (align == -1) ? "right" : "left";
        out.textData.bgColorARGB = 0xFF000000u | (uint32_t(spec[6]) << 16) | (uint32_t(spec[8]) << 8) | spec[10];
        out.textData.boxTop = beI16(spec, 14);
        out.textData.boxLeft = beI16(spec, 16);
        out.textData.boxBottom = beI16(spec, 18);
        out.textData.boxRight = beI16(spec, 20);
        out.width = out.textData.boxRight - out.textData.boxLeft;
        out.height = out.textData.boxBottom - out.textData.boxTop;
    }
    if (stxt && stxt->size() >= 12) {
        const size_t hdr = beU32(stxt->data(), 0);
        const size_t textLen = beU32(stxt->data(), 4);
        if (hdr <= stxt->size() && textLen <= stxt->size() - hdr) {
            out.textData.text = normalizeLineBreaks(stxt->data() + hdr, textLen);
            size_t p = hdr + textLen;
            if (p + 2 <= stxt->size()) {
                uint16_t runs = beU16(stxt->data(), p);
                p += 2;
                if (runs > 0 && p + 20 <= stxt->size()) {
                    int fontId = beU16(stxt->data(), p + 8);
                    auto fit = fonts.find(fontId);
                    if (fit != fonts.end()) out.textData.font = fit->second;
                    out.textData.fontStyle = (*stxt)[p + 10];
                    out.textData.fontSize = beU16(stxt->data(), p + 12);
                    out.textData.colorARGB = 0xFF000000u |
                        (uint32_t((*stxt)[p + 14]) << 16) |
                        (uint32_t((*stxt)[p + 16]) << 8) |
                        (*stxt)[p + 18];
                }
            }
        }
    }
}

// =========================================================================
// Lingo literal parser (for behavior initializers)
// =========================================================================
struct LingoLitParser {
    const std::string& s;
    size_t i = 0;
    bool ok = true;
    int depth = 0;

    void ws() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r' || s[i] == '\v' || s[i] == '\f')) ++i;
    }
    bool eat(char c) {
        ws();
        if (i < s.size() && s[i] == c) { ++i; return true; }
        return false;
    }
    static bool isIdent(char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
    }
    std::string ident() {
        size_t b = i;
        while (i < s.size() && isIdent(s[i])) ++i;
        return s.substr(b, i - b);
    }

    std::pair<InitVal, std::string> parseVal() {
        ws();
        InitVal v;
        if (i >= s.size()) { ok = false; return {v, ""}; }
        char c = s[i];
        if (c == '[') {
            if (depth >= 64) { ok = false; return {v, ""}; }
            ++depth;
            v = parseList();
            --depth;
            return {v, ""};
        }
        if (c == '"') {
            ++i;
            size_t b = i;
            while (i < s.size() && s[i] != '"') ++i;
            v.kind = InitVal::Kind::String;
            v.s = s.substr(b, i - b);
            if (i < s.size()) ++i; else ok = false;
            return {v, v.s};
        }
        if (c == '#') {
            ++i;
            std::string id = ident();
            v.kind = InitVal::Kind::Symbol;
            v.s = id;
            return {v, id};
        }
        if ((c >= '0' && c <= '9') || c == '-' || c == '.' || c == '+') {
            size_t b = i++;
            while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' || s[i] == 'e' || s[i] == 'E' ||
                                    ((s[i] == '-' || s[i] == '+') && i > b && (s[i - 1] == 'e' || s[i - 1] == 'E')))) {
                ++i;
            }
            std::string num = s.substr(b, i - b);
            if (num.find('.') != std::string::npos || num.find('e') != std::string::npos || num.find('E') != std::string::npos) {
                v.kind = InitVal::Kind::Float;
                v.f = std::strtod(num.c_str(), nullptr);
            } else {
                v.kind = InitVal::Kind::Int;
                v.i = static_cast<int32_t>(std::strtol(num.c_str(), nullptr, 10));
            }
            return {v, num};
        }
        if (isIdent(c)) {
            size_t b = i;
            std::string id = ident();
            ws();
            if (i < s.size() && s[i] == '(') {
                int depth = 0;
                for (; i < s.size(); ++i) {
                    if (s[i] == '(') ++depth;
                    else if (s[i] == ')' && --depth == 0) { ++i; break; }
                }
                v.kind = InitVal::Kind::String;
                v.s = s.substr(b, i - b);
                return {v, v.s};
            }
            std::string up = toUpper(id);
            if (up == "TRUE") { v.kind = InitVal::Kind::Int; v.i = 1; }
            else if (up == "FALSE") { v.kind = InitVal::Kind::Int; v.i = 0; }
            else if (up == "VOID") { v.kind = InitVal::Kind::Null; }
            else if (up == "EMPTY") { v.kind = InitVal::Kind::String; v.s = ""; }
            else { v.kind = InitVal::Kind::String; v.s = id; }
            return {v, id};
        }
        ok = false;
        return {v, ""};
    }

    InitVal parseList() {
        ++i; // '['
        InitVal v;
        if (eat(':')) {
            eat(']');
            v.kind = InitVal::Kind::PropList;
            return v;
        }
        if (eat(']')) {
            v.kind = InitVal::Kind::List;
            return v;
        }
        bool isProp = false;
        bool first = true;
        while (ok) {
            auto [elem, key] = parseVal();
            if (eat(':')) {
                if (!first && !isProp) { ok = false; break; }
                isProp = true;
                auto [val, _] = parseVal();
                v.propList.push_back({key, std::move(val)});
            } else {
                if (isProp) { ok = false; break; }
                v.list.push_back(std::move(elem));
            }
            first = false;
            if (eat(',')) continue;
            if (eat(']')) break;
            ok = false;
        }
        v.kind = isProp ? InitVal::Kind::PropList : InitVal::Kind::List;
        return v;
    }
};

// =========================================================================
// Score (VWSC / SCVW) decoder
// =========================================================================
struct RawSpriteRec {
    uint8_t spriteType = 0;
    uint8_t ink = 0;
    uint8_t trails = 0;
    uint8_t stretch = 0;
    uint8_t fore = 255;
    uint8_t back = 0;
    uint16_t castLib = 0;
    uint16_t member = 0;
    uint32_t listIdx = 0;
    int16_t locV = 0;
    int16_t locH = 0;
    uint16_t height = 0;
    uint16_t width = 0;
    uint8_t colorFlags = 0;
    uint8_t blendByte = 0;
    uint8_t thickness = 0;
    uint8_t foreG = 0, backG = 0, foreB = 0, backB = 0;
    int32_t rot = 0, skew = 0;

    bool operator==(const RawSpriteRec& o) const {
        return std::memcmp(this, &o, sizeof(RawSpriteRec)) == 0;
    }
};

RawSpriteRec readRawSprite(const uint8_t* d, size_t o) {
    RawSpriteRec r;
    r.spriteType = d[o];
    r.ink = d[o + 1] & 0x3Fu;
    r.trails = (d[o + 1] >> 6) & 1u;
    r.stretch = (d[o + 1] >> 7) & 1u;
    r.fore = d[o + 2];
    r.back = d[o + 3];
    r.castLib = beU16(d, o + 4);
    r.member = beU16(d, o + 6);
    r.listIdx = beU32(d, o + 8);
    r.locV = beI16(d, o + 12);
    r.locH = beI16(d, o + 14);
    r.height = beU16(d, o + 16);
    r.width = beU16(d, o + 18);
    r.colorFlags = d[o + 20];
    r.blendByte = d[o + 21];
    r.thickness = d[o + 22] & 0x7Fu;
    r.foreG = d[o + 24];
    r.backG = d[o + 25];
    r.foreB = d[o + 26];
    r.backB = d[o + 27];
    r.rot = beI32(d, o + 28);
    r.skew = beI32(d, o + 32);
    return r;
}

uint32_t scoreIdxToColor(uint8_t idx) {
    if (idx == 0) return 0xFFFFFFFFu;
    if (idx == 255) return 0xFF000000u;
    uint32_t g = 255u - idx;
    return 0xFF000000u | (g << 16) | (g << 8) | g;
}

struct DecodedScore {
    int frameCount = 0;
    std::vector<SpriteSpan> sprites;
    std::vector<FrameScriptSpan> frameScripts;
    std::vector<PaletteRun> palettes;
};

template <typename NameFn>
DecodedScore decodeScoreChunk(const std::vector<uint8_t>& d, NameFn nameOf, int selfCastLib) {
    DecodedScore out;
    if (d.size() < 24) return out;
    uint32_t entryCount = beU32(d.data(), 12);
    size_t offBase = 24;
    if (entryCount >= (d.size() - offBase) / 4) return out;
    size_t dataBase = offBase + (size_t(entryCount) + 1) * 4;

    std::vector<std::pair<const uint8_t*, size_t>> ents(entryCount);
    for (uint32_t i = 0; i < entryCount; ++i) {
        uint32_t a = beU32(d.data(), offBase + size_t(i) * 4);
        uint32_t b = beU32(d.data(), offBase + size_t(i + 1) * 4);
        if (b < a) b = a;
        size_t s = std::min(d.size(), dataBase + a);
        size_t e = std::min(d.size(), dataBase + b);
        ents[i] = {d.data() + s, e - s};
    }
    if (ents.size() < 2 || ents[0].second < 20 || ents[1].second < 4) return out;

    const uint8_t* e0 = ents[0].first;
    size_t e0Len = ents[0].second;
    // Every frame takes at least its own two-byte length.
    int frameCount = static_cast<int>(std::min<size_t>(beU32(e0, 8), e0Len / 2));
    out.frameCount = frameCount;
    uint16_t recSize = beU16(e0, 14);
    uint16_t numChannels = beU16(e0, 16);
    const int mainChannels = 6;
    // Director 8 stores 48-byte records for up to a thousand sprite channels.
    if (recSize < 36 || recSize > 256 || numChannels <= mainChannels || numChannels > 2048) return out;

    // Intervals & behaviors
    std::unordered_map<uint32_t, std::vector<BehaviorRef>> intervalBehaviors;
    const uint8_t* e1 = ents[1].first;
    size_t e1Len = ents[1].second;
    uint32_t ivCount = beU32(e1, 0);
    for (uint32_t k = 1; k <= ivCount && (k + 1) * 4 <= e1Len; ++k) {
        uint32_t idx = beU32(e1, size_t(k) * 4);
        if (idx == 0 || idx + 1 >= ents.size()) continue;
        const uint8_t* b = ents[idx + 1].first;
        size_t bLen = ents[idx + 1].second;
        std::vector<BehaviorRef> behs;
        for (size_t o = 0; o + 8 <= bLen; o += 8) {
            uint16_t bl = beU16(b, o);
            uint16_t bm = beU16(b, o + 2);
            uint32_t initIdx = beU32(b, o + 4);
            if (bl == 0 && bm == 0) continue;
            BehaviorRef br;
            br.castLib = bl;
            br.member = bm;
            br.name = nameOf(bl, bm);
            if (initIdx > 0 && initIdx < ents.size() && ents[initIdx].second > 0) {
                const uint8_t* idata = ents[initIdx].first;
                size_t ilen = ents[initIdx].second;
                while (ilen > 0 && (idata[ilen - 1] == 0 || idata[ilen - 1] == 0x20 ||
                                    (idata[ilen - 1] >= 0x09 && idata[ilen - 1] <= 0x0D))) {
                    --ilen;
                }
                br.paramsRaw = decodeLatin1(idata, ilen);
                br.hasParams = parseLingoLiteral(br.paramsRaw, br.params);
            }
            behs.push_back(std::move(br));
        }
        intervalBehaviors[idx] = std::move(behs);
    }

    // Frame delta playback
    std::vector<uint8_t> cur(size_t(numChannels) * recSize, 0);
    struct Run { int from, to; RawSpriteRec r; };
    struct TempSpan { int channel, start, end; uint32_t listIdx; std::vector<Run> runs; };
    std::vector<TempSpan> tempSpans;
    std::unordered_map<int, size_t> openSpan;

    struct MainRun { int from, to; std::vector<uint8_t> rec; };
    std::vector<MainRun> fsRuns, palRuns;

    size_t pos = 20;
    for (int f = 1; f <= frameCount && pos + 2 <= e0Len; ++f) {
        uint16_t len = beU16(e0, pos);
        if (len < 2) break;
        size_t end = std::min(e0Len, pos + len);
        pos += 2;
        while (pos + 4 <= end) {
            uint16_t sz = beU16(e0, pos);
            uint16_t off = beU16(e0, pos + 2);
            pos += 4;
            if (size_t(off) + sz <= cur.size() && pos + sz <= e0Len) {
                std::memcpy(cur.data() + off, e0 + pos, sz);
            }
            pos += sz;
        }
        pos = end;

        // Channel 0: frame script
        {
            std::vector<uint8_t> rec(cur.begin(), cur.begin() + recSize);
            if (!fsRuns.empty() && fsRuns.back().to == f - 1 && fsRuns.back().rec == rec) {
                fsRuns.back().to = f;
            } else {
                fsRuns.push_back({f, f, std::move(rec)});
            }
        }
        // Channel 5: palette
        {
            size_t po = size_t(5) * recSize;
            std::vector<uint8_t> rec(cur.begin() + po, cur.begin() + po + recSize);
            if (!palRuns.empty() && palRuns.back().to == f - 1 && palRuns.back().rec == rec) {
                palRuns.back().to = f;
            } else {
                palRuns.push_back({f, f, std::move(rec)});
            }
        }
        // Sprite channels
        for (int ch = mainChannels; ch < numChannels; ++ch) {
            RawSpriteRec r = readRawSprite(cur.data(), size_t(ch) * recSize);
            auto oit = openSpan.find(ch);
            if (r.castLib == 0 && r.member == 0 && r.listIdx == 0) {
                if (oit != openSpan.end()) openSpan.erase(oit);
                continue;
            }
            if (oit != openSpan.end() && tempSpans[oit->second].listIdx == r.listIdx &&
                tempSpans[oit->second].end == f - 1) {
                auto& sp = tempSpans[oit->second];
                sp.end = f;
                if (sp.runs.back().r == r) sp.runs.back().to = f;
                else sp.runs.push_back({f, f, r});
            } else {
                tempSpans.push_back({ch, f, f, r.listIdx, {{f, f, r}}});
                openSpan[ch] = tempSpans.size() - 1;
            }
        }
    }

    auto blendPct = [](uint8_t b) -> int {
        if (b == 0) return 100;
        if (b >= 255) return 0;
        return static_cast<int>(std::lround(double(255 - b) * 100.0 / 255.0));
    };

    for (const auto& sp : tempSpans) {
        SpriteSpan ss;
        ss.channel = sp.channel - mainChannels + 1;
        ss.startFrame = sp.start;
        ss.endFrame = sp.end;
        auto bit = intervalBehaviors.find(sp.listIdx);
        if (bit != intervalBehaviors.end()) ss.behaviors = bit->second;
        for (const auto& run : sp.runs) {
            const auto& r = run.r;
            SpriteState st;
            st.from = run.from;
            st.to = run.to;
            st.castLib = ((r.castLib == 0 || r.castLib == 0xFFFF) && selfCastLib > 0 && r.member)
                             ? selfCastLib
                             : int(r.castLib);
            st.member = r.member;
            st.locH = r.locH;
            st.locV = r.locV;
            st.width = r.width;
            st.height = r.height;
            st.ink = r.ink;
            st.blend = blendPct(r.blendByte);
            st.blendRaw = r.blendByte;
            st.trails = r.trails != 0;
            st.stretch = r.stretch != 0;
            st.flipH = (r.thickness & 0x20) != 0;
            st.flipV = (r.thickness & 0x40) != 0;
            bool foreRgb = (((r.colorFlags >> 4) & 1) != 0);
            bool backRgb = (((r.colorFlags >> 4) & 2) != 0);
            if (foreRgb) {
                st.foreColor = 0xFF000000u | (uint32_t(r.fore) << 16) | (uint32_t(r.foreG) << 8) | r.foreB;
                st.hasForeColor = true;
            } else if (r.fore != 255) {
                st.foreColor = scoreIdxToColor(r.fore);
                st.hasForeColor = true;
            }
            if (backRgb) {
                st.backColor = 0xFF000000u | (uint32_t(r.back) << 16) | (uint32_t(r.backG) << 8) | r.backB;
                st.hasBackColor = true;
            } else if (r.back != 0) {
                st.backColor = scoreIdxToColor(r.back);
                st.hasBackColor = true;
            }
            st.rotation = double(r.rot) / 100.0;
            st.skew = double(r.skew) / 100.0;
            ss.states.push_back(st);
        }
        out.sprites.push_back(std::move(ss));
    }

    for (const auto& run : fsRuns) {
        uint16_t lib = beU16(run.rec.data(), 0);
        uint16_t mem = beU16(run.rec.data(), 2);
        uint32_t li = beU32(run.rec.data(), 4);
        if (lib == 0 && mem == 0) continue;
        FrameScriptSpan fs;
        fs.startFrame = run.from;
        fs.endFrame = run.to;
        fs.castLib = lib;
        fs.member = mem;
        fs.name = nameOf(lib, mem);
        auto bit = intervalBehaviors.find(li);
        if (bit != intervalBehaviors.end()) fs.behaviors = bit->second;
        out.frameScripts.push_back(std::move(fs));
    }

    for (const auto& run : palRuns) {
        int16_t lib = beI16(run.rec.data(), 0);
        int16_t mem = beI16(run.rec.data(), 2);
        if (lib == 0 && mem == 0) continue;
        PaletteRun pr;
        pr.startFrame = run.from;
        pr.endFrame = run.to;
        pr.castLib = lib;
        pr.member = mem;
        if (lib > 0) pr.name = nameOf(lib, mem);
        else pr.system = builtInPaletteName(mem);
        out.palettes.push_back(std::move(pr));
    }

    return out;
}

// =========================================================================
// Script Context (Lctx / Lnam / Lscr)
// =========================================================================
struct ScriptCtx {
    std::vector<int> sections;
    std::vector<std::string> names;
};

bool readScriptContext(DirectorFile& f, int lctxId, ScriptCtx& out) {
    const auto* d = f.chunk(lctxId);
    if (!d || d->size() < 36) return false;
    uint32_t count = beU32(d->data(), 8);
    uint16_t eoff = beU16(d->data(), 16);
    uint16_t esz = beU16(d->data(), 18);
    if (esz == 0) esz = 12;
    int lnamId = static_cast<int>(beU32(d->data(), 32));
    out.sections.clear();
    for (uint32_t i = 0; i < count; ++i) {
        size_t o = eoff + size_t(i) * esz + 4;
        if (o + 4 > d->size()) break;
        out.sections.push_back(beI32(d->data(), o));
    }
    const auto* nb = f.chunk(lnamId);
    out.names.clear();
    if (nb && nb->size() >= 20) {
        uint16_t off = beU16(nb->data(), 16);
        uint16_t ncnt = beU16(nb->data(), 18);
        size_t p = off;
        for (uint16_t i = 0; i < ncnt && p < nb->size(); ++i) {
            uint8_t len = (*nb)[p++];
            size_t avail = std::min<size_t>(len, nb->size() - p);
            out.names.push_back(decodeLatin1(nb->data() + p, avail));
            p += avail;
        }
    }
    return true;
}

void parseLscr(const std::vector<uint8_t>& b, const std::vector<std::string>& names, int dirVersion, LingoScript& out) {
    out.names = names;
    if (b.size() < 92) return;
    auto getName = [&](uint16_t id) -> std::string {
        return id < names.size() ? names[id] : ("name_" + std::to_string(id));
    };

    uint16_t propCnt = beU16(b.data(), 60);
    uint32_t propOff = beU32(b.data(), 62);
    for (uint16_t i = 0; i < propCnt && propOff + size_t(i + 1) * 2 <= b.size(); ++i) {
        out.properties.push_back(getName(beU16(b.data(), propOff + size_t(i) * 2)));
    }

    uint16_t globCnt = beU16(b.data(), 66);
    uint32_t globOff = beU32(b.data(), 68);
    for (uint16_t i = 0; i < globCnt && globOff + size_t(i + 1) * 2 <= b.size(); ++i) {
        out.globals.push_back(getName(beU16(b.data(), globOff + size_t(i) * 2)));
    }

    uint16_t litCnt = beU16(b.data(), 78);
    uint32_t litOff = beU32(b.data(), 80);
    uint32_t litDataOff = beU32(b.data(), 88);
    out.literals.reserve(litCnt);
    for (uint16_t i = 0; i < litCnt && litOff + size_t(i + 1) * 8 <= b.size(); ++i) {
        uint32_t lt = beU32(b.data(), litOff + size_t(i) * 8);
        uint32_t lv = beU32(b.data(), litOff + size_t(i) * 8 + 4);
        LingoLiteral lit;
        if (lt == 1) {
            lit.kind = LingoLiteral::Kind::String;
            size_t p = size_t(litDataOff) + lv;
            if (p + 4 <= b.size()) {
                uint32_t slen = beU32(b.data(), p);
                if (slen > 0 && p + 4 + slen <= b.size()) {
                    size_t actual = (b[p + 4 + slen - 1] == 0) ? slen - 1 : slen;
                    lit.s = decodeLatin1(b.data() + p + 4, actual);
                }
            }
        } else if (lt == 4) {
            lit.kind = LingoLiteral::Kind::Int;
            lit.i = static_cast<int32_t>(lv);
        } else if (lt == 9) {
            lit.kind = LingoLiteral::Kind::Float;
            size_t p = size_t(litDataOff) + lv;
            if (p + 4 <= b.size()) {
                uint32_t flen = beU32(b.data(), p);
                if (flen == 8 && p + 12 <= b.size()) {
                    uint64_t bits = (uint64_t(beU32(b.data(), p + 4)) << 32) | beU32(b.data(), p + 8);
                    std::memcpy(&lit.f, &bits, sizeof(double));
                }
            }
        }
        out.literals.push_back(std::move(lit));
    }

    uint16_t hCnt = beU16(b.data(), 72);
    uint32_t hOff = beU32(b.data(), 74);
    size_t recSize = (dirVersion >= 1700) ? 46 : 42;
    for (uint16_t hi = 0; hi < hCnt && hOff + size_t(hi + 1) * recSize <= b.size(); ++hi) {
        size_t o = hOff + size_t(hi) * recSize;
        LingoHandler h;
        h.nameId = beU16(b.data(), o);
        h.name = getName(static_cast<uint16_t>(h.nameId));
        h.lowerName = toLower(h.name);
        const size_t clen = beU32(b.data(), o + 4);
        const size_t coff = beU32(b.data(), o + 8);
        uint16_t argc = beU16(b.data(), o + 12);
        uint32_t argoff = beU32(b.data(), o + 14);
        uint16_t locc = beU16(b.data(), o + 18);
        uint32_t locoff = beU32(b.data(), o + 20);
        for (uint16_t a = 0; a < argc && argoff + size_t(a + 1) * 2 <= b.size(); ++a) {
            h.argNames.push_back(getName(beU16(b.data(), argoff + size_t(a) * 2)));
        }
        for (uint16_t l = 0; l < locc && locoff + size_t(l + 1) * 2 <= b.size(); ++l) {
            h.localNames.push_back(getName(beU16(b.data(), locoff + size_t(l) * 2)));
        }
        if (coff <= b.size() && clen <= b.size() - coff) {
            h.bytecode.assign(b.begin() + coff, b.begin() + coff + clen);
        }
        out.handlerByLowerName[h.lowerName] = static_cast<int>(out.handlers.size());
        out.handlers.push_back(std::move(h));
    }
}

} // namespace

// =========================================================================
// BitmapData::getMatteMask & SoundData::ensureDecoded
// =========================================================================
const std::vector<uint8_t>& BitmapData::getMatteMask() const {
    if (!matteMask.empty() || width <= 0 || height <= 0) return matteMask;
    const int w = width, h = height;
    matteMask.assign(size_t(w) * h, 1);
    const uint32_t key = keyColorRGB & 0x00FFFFFFu;
    std::vector<uint8_t> seen(size_t(w) * h, 0);
    std::vector<int> stack;
    stack.reserve(size_t(w + h) * 2);

    auto push = [&](int x, int y) {
        int p = y * w + x;
        if (!seen[p] && (pixels[p] & 0x00FFFFFFu) == key) {
            seen[p] = 1;
            stack.push_back(p);
        }
    };
    for (int x = 0; x < w; ++x) {
        push(x, 0);
        push(x, h - 1);
    }
    for (int y = 0; y < h; ++y) {
        push(0, y);
        push(w - 1, y);
    }
    while (!stack.empty()) {
        int p = stack.back();
        stack.pop_back();
        matteMask[p] = 0;
        int x = p % w;
        int y = p / w;
        if (x > 0) push(x - 1, y);
        if (x + 1 < w) push(x + 1, y);
        if (y > 0) push(x, y - 1);
        if (y + 1 < h) push(x, y + 1);
    }
    return matteMask;
}

void SoundData::ensureDecoded() const {
    if (decoded) return;
    decoded = true;
    if (mp3Bytes.empty()) return;
    drmp3_config cfg{};
    drmp3_uint64 totalFrames = 0;
    drmp3_int16* raw = drmp3_open_memory_and_read_pcm_frames_s16(
        mp3Bytes.data(), mp3Bytes.size(), &cfg, &totalFrames, nullptr);
    if (!raw || totalFrames == 0) {
        if (raw) drmp3_free(raw, nullptr);
        return;
    }

    int ch = std::max(1, int(cfg.channels));
    int decodedSamples = static_cast<int>(totalFrames);
    int dropped = (mpegSamples - decodedSamples > 2) ? (mpegSamples - decodedSamples) : 0;
    int start = std::clamp(std::max(0, skipSamples) - dropped, 0, decodedSamples);
    int count = (sampleCount > 0) ? std::min(sampleCount, decodedSamples - start) : (decodedSamples - start);

    pcm.resize(size_t(count));
    for (int i = 0; i < count; ++i) {
        pcm[i] = raw[size_t(start + i) * ch];
    }
    drmp3_free(raw, nullptr);
}

bool parseLingoLiteral(const std::string& text, InitVal& out) {
    LingoLitParser p{text};
    auto [v, _] = p.parseVal();
    p.ws();
    if (p.ok && p.i == text.size()) {
        out = std::move(v);
        return true;
    }
    return false;
}

// =========================================================================
// GameData lookups
// =========================================================================
int GameData::findCastLibByName(const std::string& name) const {
    auto it = castLibByLowerName.find(toLower(name));
    return it != castLibByLowerName.end() ? it->second : 0;
}

std::shared_ptr<MemberData> GameData::findMember(int num, int castLibNum) const {
    if (num <= 0) return nullptr;
    if (castLibNum > 0) {
        if (castLibNum <= int(castLibs.size())) {
            auto it = castLibs[castLibNum - 1].members.find(num);
            if (it != castLibs[castLibNum - 1].members.end()) return it->second;
        }
        return nullptr;
    }
    for (const auto& lib : castLibs) {
        auto it = lib.members.find(num);
        if (it != lib.members.end()) return it->second;
    }
    return nullptr;
}

std::shared_ptr<MemberData> GameData::findMemberByName(const std::string& name, int castLibNum) const {
    std::string key = toLower(name);
    if (key.empty()) return nullptr;
    if (castLibNum > 0) {
        if (castLibNum <= int(castLibs.size())) {
            auto it = castLibs[castLibNum - 1].byLowerName.find(key);
            if (it != castLibs[castLibNum - 1].byLowerName.end()) return it->second;
        }
        return nullptr;
    }
    for (const auto& lib : castLibs) {
        auto it = lib.byLowerName.find(key);
        if (it != lib.byLowerName.end()) return it->second;
    }
    return nullptr;
}

int GameData::findScriptByName(const std::string& name) const {
    auto it = scriptByLowerName.find(toLower(name));
    return it != scriptByLowerName.end() ? it->second : -1;
}

int GameData::findScriptByCastMember(int castLib, int member) const {
    uint64_t key = (uint64_t(uint32_t(castLib)) << 16) | uint32_t(member);
    auto it = scriptByCastMember.find(key);
    return it != scriptByCastMember.end() ? it->second : -1;
}

// =========================================================================
// Main loader: ZipArchive -> GameData
// =========================================================================
namespace {

// File identities from the supported package. Packaging, paths and case may
// differ. These identifiers are for reproducibility, not authentication.
constexpr OriginalFile requiredFiles[] = {
    {"char_beastboy.cct",    "ec75749571ba7e6ae911542441c402fc2a770ce1"},
    {"char_cinderblock.cct", "2a9d48787770729ccc4f67bd08171fa4e4a9b194"},
    {"char_cyborg.cct",      "d43111cb7d9206116ac202f084f88cda9a1ffb9a"},
    {"char_gizmo.cct",       "f9abf18c3d22a23e18be7b475698978be0b20371"},
    {"char_jinx.cct",        "7039a81cbb85327742bcf8df784892785f1441d1"},
    {"char_mammoth.cct",     "ba49ee5ed9c37ad80cf959f50019f9b6231c0092"},
    {"char_plasmus.cct",     "d32900ba7746bb9552cedfeda58264364e2235d6"},
    {"char_raven.cct",       "bf9f05bbfe0de63d73f634b8b1bce5354eaaf1d7"},
    {"char_robin.cct",       "b916b71e6816175b5dd6353137b498aaf66c4299"},
    {"char_shared.cct",      "f56428e941767d71cb484309b302b1563b727885"},
    {"char_starfire.cct",    "81832380b6218e02fad68d9a0b7a6ba196a92be9"},
    {"dirapi.dll",           "68d31023861615f4af0c9e8a45c444a4cc9f1992"},
    {"game.dcr",             "887613cf49e1f05fc41723f2ed9dfb21c3c2d28e"},
};

bool identifyData(const ZipArchive& pkg, GameData& out, std::string& error) {
    std::string missing;
    for (const auto& file : requiredFiles) {
        auto it = pkg.files.find(file.name);
        if (it == pkg.files.end() || it->second.empty()) {
            if (!missing.empty()) missing += ", ";
            missing += file.name;
        }
    }
    if (!missing.empty()) {
        error = "Missing or empty game files: " + missing;
        return false;
    }
    std::string manifest;
    out.referenceData = true;
    for (const auto& file : requiredFiles) {
        const auto& bytes = pkg.files.at(file.name);
        auto hash = computeSha1Hex(bytes.data(), bytes.size());
        manifest += std::string(file.name) + " " + hash + "\n";
        if (hash != file.sha1) {
            out.referenceData = false;
            out.warnings.push_back(std::string("Different from reference package: ") + file.name);
        }
    }
    out.contentSha1 = computeSha1Hex(reinterpret_cast<const uint8_t*>(manifest.data()), manifest.size());
    return true;
}
} // namespace

std::span<const OriginalFile> originalFiles() { return requiredFiles; }

bool loadGameData(const ZipArchive& pkg, GameData& out, std::string& error) {
    error.clear();
    out = GameData{};
    out.sha1Hex = pkg.sha1Hex;
    if (!identifyData(pkg, out, error)) return false;

    const auto dirapiRes = readPeResources(pkg.files.at("dirapi.dll"), 10 /* RT_RCDATA */);
    for (int id : {41, 42, 43, 44, 45, 46, 47, 141, 142}) {
        auto resource = dirapiRes.find(id);
        std::vector<uint32_t> palette;
        if (resource == dirapiRes.end() || !decodePaletteResource(resource->second, palette)) {
            error = "dirapi.dll missing or invalid palette resource " + std::to_string(id);
            return false;
        }
    }
    BuiltInPalettes builtIns(dirapiRes);

    DirectorFile gameFile;
    if (!gameFile.open(pkg.files.at("game.dcr"), error)) {
        error = "game.dcr: " + error;
        return false;
    }

    KeyTable gameKeys;
    gameKeys.load(gameFile);

    // Movie config (DRCF/VWCF)
    const auto* cfgChunk = readConfig(gameFile);
    if (!cfgChunk || cfgChunk->size() < 56) {
        error = "game.dcr missing DRCF/VWCF movie config";
        return false;
    }
    int dirVersion = beU16(cfgChunk->data(), 36);
    int stageTop = beI16(cfgChunk->data(), 4);
    int stageLeft = beI16(cfgChunk->data(), 6);
    int stageBottom = beI16(cfgChunk->data(), 8);
    int stageRight = beI16(cfgChunk->data(), 10);
    bool isRgbBg = (*cfgChunk)[26] != 0;
    uint32_t stageBg = isRgbBg
        ? (0xFF000000u | (uint32_t((*cfgChunk)[18]) << 16) | (uint32_t((*cfgChunk)[19]) << 8) | (*cfgChunk)[27])
        : 0xFF000000u;

    out.score.stageWidth = stageRight - stageLeft;
    out.score.stageHeight = stageBottom - stageTop;
    out.score.stageBgColor = stageBg;

    auto castList = readCastList(gameFile);
    std::unordered_map<int, int> castByOwner;
    for (const auto& e : gameKeys.entries) {
        if (e.tag == "CAS*") castByOwner[e.owner] = e.section;
    }

    struct RawLib {
        int number = 0;
        std::string name;
        bool external = false;
        std::string fileName;
        int minMember = 1;
        DirectorFile ownedFile;
        DirectorFile* file = nullptr;
        KeyTable ownedKeys;
        const KeyTable* keys = nullptr;
        int castId = -1;
        ScriptCtx scriptCtx;
        bool hasScriptCtx = false;
        std::map<int, std::string> fonts;
    };
    std::vector<std::unique_ptr<RawLib>> rawLibs;
    rawLibs.reserve(castList.size());

    for (size_t idx = 0; idx < castList.size(); ++idx) {
        const auto& ce = castList[idx];
        auto rl = std::make_unique<RawLib>();
        rl->number = static_cast<int>(idx + 1);
        rl->name = ce.name;
        rl->external = !ce.path.empty();
        if (!rl->external) {
            rl->file = &gameFile;
            rl->keys = &gameKeys;
            rl->minMember = ce.minMember > 0 ? ce.minMember : 1;
            auto cit = castByOwner.find(ce.id);
            if (cit != castByOwner.end()) rl->castId = cit->second;
        } else {
            rl->fileName = ce.name + ".cct";
            auto extIt = pkg.files.find(toLower(rl->fileName));
            if (extIt == pkg.files.end() || !rl->ownedFile.open(extIt->second, error)) {
                error = toLower(rl->fileName) + ": " + (extIt == pkg.files.end() ? "missing external cast" : error);
                return false;
            }
            rl->file = &rl->ownedFile;
            rl->ownedKeys.load(rl->ownedFile);
            rl->keys = &rl->ownedKeys;
            auto cids = rl->ownedFile.idsWithTag("CAS*");
            if (!cids.empty()) rl->castId = cids[0];
            auto ecl = readCastList(rl->ownedFile);
            if (!ecl.empty() && ecl[0].minMember > 0) {
                rl->minMember = ecl[0].minMember;
            } else if (const auto* cfg = readConfig(rl->ownedFile); cfg && cfg->size() >= 16) {
                // External casts can omit MCsL. CAS* index zero then maps to
                // the first member declared by that cast's movie config.
                int first = beI16(cfg->data(), 12);
                if (first > 0) rl->minMember = first;
            }
        }

        if (rl->file && rl->castId >= 0 && rl->keys) {
            int owner = rl->keys->ownerOf(rl->castId);
            if (owner >= 0) {
                int lctxId = rl->keys->ownedFirst(owner, "Lctx");
                if (lctxId < 0) lctxId = rl->keys->ownedFirst(owner, "LctX");
                if (lctxId >= 0) rl->hasScriptCtx = readScriptContext(*rl->file, lctxId, rl->scriptCtx);
                int fmapId = rl->keys->ownedFirst(owner, "Fmap");
                if (fmapId >= 0) rl->fonts = readFontMap(rl->file->chunk(fmapId));
            }
        }
        rawLibs.push_back(std::move(rl));
    }

    // Pass 1: Read CASt metadata and palettes so bitmap decoding can resolve any palette reference.
    struct PendingMember {
        RawLib* lib = nullptr;
        std::shared_ptr<MemberData> mem;
        int rawType = 0;
        uint32_t infoFlags = 0;
        uint32_t scriptId = 0;
        std::vector<uint8_t> specific;
    };
    std::vector<PendingMember> allPending;

    out.castLibs.resize(rawLibs.size());
    for (size_t i = 0; i < rawLibs.size(); ++i) {
        RawLib* rl = rawLibs[i].get();
        CastLibData& cl = out.castLibs[i];
        cl.number = rl->number;
        cl.name = rl->name;
        cl.lowerName = toLower(rl->name);
        cl.external = rl->external;
        cl.fileName = rl->fileName;
        const auto& original = castList[i].path;
        cl.initialFileName = original.substr(original.find_last_of("/\\:") + 1);
        cl.minMember = rl->minMember;
        out.castLibByLowerName[cl.lowerName] = cl.number;

        if (!rl->file || rl->castId < 0) continue;
        const auto* casChunk = rl->file->chunk(rl->castId);
        if (!casChunk) continue;
        size_t slots = casChunk->size() / 4;
        for (size_t k = 0; k < slots; ++k) {
            int cid = static_cast<int>(beU32(casChunk->data(), k * 4));
            if (cid <= 0 || rl->file->chunkTag(cid) != "CASt") continue;
            const auto* cd = rl->file->chunk(cid);
            if (!cd || cd->size() < 12) continue;

            uint32_t mtype = beU32(cd->data(), 0);
            uint32_t infoLen = beU32(cd->data(), 4);
            uint32_t specLen = beU32(cd->data(), 8);
            if (12 + size_t(infoLen) > cd->size()) continue;
            const uint8_t* info = cd->data() + 12;
            const uint8_t* spec = cd->data() + 12 + infoLen;
            size_t availSpec = std::min<size_t>(specLen, cd->size() - (12 + infoLen));

            auto mem = std::make_shared<MemberData>();
            mem->castLib = rl->number;
            mem->number = rl->minMember + static_cast<int>(k);
            mem->chunkId = cid;

            uint32_t flags = 0, scriptId = 0;
            if (infoLen >= 20) {
                flags = beU32(info, 12);
                scriptId = beU32(info, 16);
                auto items = readOffsetList(info, infoLen, beU32(info, 0));
                if (items.size() > 1) mem->name = readPascalItem(items[1]);
            }
            mem->lowerName = toLower(mem->name);

            switch (mtype) {
                case 1: mem->type = MemberType::Bitmap; break;
                case 2: mem->type = MemberType::FilmLoop; break;
                case 3: mem->type = MemberType::Field; break;
                case 4: mem->type = MemberType::Palette; break;
                case 6: mem->type = MemberType::Sound; break;
                case 7: mem->type = MemberType::Button; break;
                case 8: mem->type = MemberType::Shape; break;
                case 11: mem->type = MemberType::Script; break;
                case 15: {
                    std::string xname;
                    if (availSpec >= 4) {
                        uint32_t xn = beU32(spec, 0);
                        size_t av = std::min<size_t>(xn, availSpec - 4);
                        xname = decodeLatin1(spec + 4, av);
                        while (!xname.empty() && xname.back() == '\0') xname.pop_back();
                    }
                    mem->type = (toLower(xname) == "text") ? MemberType::Text : MemberType::Other;
                    break;
                }
                default: mem->type = MemberType::Other; break;
            }

            // Decode CLUT palettes immediately so pass 2 can resolve them
            if (mem->type == MemberType::Palette) {
                int clutId = rl->keys->ownedFirst(cid, "CLUT");
                if (clutId >= 0) {
                    const auto* clut = rl->file->chunk(clutId);
                    if (clut) mem->paletteRGB = readClut(*clut);
                }
            }

            cl.members[mem->number] = mem;
            if (!mem->lowerName.empty() && cl.byLowerName.find(mem->lowerName) == cl.byLowerName.end()) {
                cl.byLowerName[mem->lowerName] = mem;
            }

            PendingMember pm;
            pm.lib = rl;
            pm.mem = mem;
            pm.rawType = static_cast<int>(mtype);
            pm.infoFlags = flags;
            pm.scriptId = scriptId;
            pm.specific.assign(spec, spec + availSpec);
            allPending.push_back(std::move(pm));
        }
    }

    auto nameOf = [&](int libNum, int memNum) -> std::string {
        auto m = out.findMember(memNum, libNum);
        return m ? m->name : "";
    };

    auto lookupPalette = [&](int palLib, int palMem) -> const std::vector<uint32_t>* {
        auto m = out.findMember(palMem, palLib);
        if (m && m->type == MemberType::Palette && !m->paletteRGB.empty()) return &m->paletteRGB;
        return nullptr;
    };

    // Pass 2: Decode member media & scripts
    for (auto& pm : allPending) {
        RawLib* rl = pm.lib;
        MemberData& m = *pm.mem;
        const uint8_t* spec = pm.specific.data();
        size_t specLen = pm.specific.size();

        auto linked = [&](const std::string& tag) -> const std::vector<uint8_t>* {
            int sid = rl->keys->ownedFirst(m.chunkId, tag);
            return sid >= 0 ? rl->file->chunk(sid) : nullptr;
        };

        if (m.type == MemberType::Bitmap && specLen >= 22) {
            uint16_t pitch = beU16(spec, 0);
            int top = beI16(spec, 2);
            int left = beI16(spec, 4);
            int bottom = beI16(spec, 6);
            int right = beI16(spec, 8);
            bool extended = ((pitch & 0x8000u) != 0) && specLen >= 28;
            uint8_t bflags = specLen > 22 ? spec[22] : 0;
            int depth = extended ? spec[23] : 1;
            int clutLib = extended ? beI16(spec, 24) : 0;
            int clutId = extended ? beI16(spec, 26) : 1;
            bool useAlpha = (bflags & 0x10) != 0;

            int w = right - left;
            int h = bottom - top;
            m.width = w;
            m.height = h;
            m.regX = beI16(spec, 20) - left;
            m.regY = beI16(spec, 18) - top;

            // A damaged header can ask for any depth and up to four billion
            // pixels. The movie's widest scene has about 1.3 million.
            const bool readable = depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16 || depth == 32;
            if (w > 0 && h > 0 && readable && size_t(w) * h <= (size_t(1) << 24)) {
                auto bmp = std::make_shared<BitmapData>();
                bmp->width = w;
                bmp->height = h;
                bmp->regX = m.regX;
                bmp->regY = m.regY;
                bmp->bitDepth = depth;
                bmp->useAlpha = useAlpha;
                bmp->pixels.assign(size_t(w) * h, 0xFFFFFFFFu);

                if (const auto* bitd = linked("BITD")) {
                    if (depth == 16 || depth == 32) {
                        size_t rb = bitdRowBytes(w, depth);
                        bool comp = bitd->size() != rb * size_t(h);
                        std::vector<uint8_t> unpacked;
                        const uint8_t* raw = bitd->data();
                        if (comp) {
                            unpacked = unpackBits(bitd->data(), bitd->size(), rb * size_t(h));
                            raw = unpacked.data();
                        }
                        for (int y = 0; y < h; ++y) {
                            size_t row = size_t(y) * rb;
                            for (int x = 0; x < w; ++x) {
                                uint8_t R = 0, G = 0, B = 0;
                                if (depth == 16) {
                                    uint16_t v = comp
                                        ? uint16_t((raw[row + x] << 8) | raw[row + w + x])
                                        : beU16(raw, row + size_t(x) * 2);
                                    int r5 = (v >> 10) & 31, g5 = (v >> 5) & 31, b5 = v & 31;
                                    R = uint8_t((r5 << 3) | (r5 >> 2));
                                    G = uint8_t((g5 << 3) | (g5 >> 2));
                                    B = uint8_t((b5 << 3) | (b5 >> 2));
                                } else {
                                    // 32-bit: in Battle Blitz useAlpha is false for all 32-bit bitmaps,
                                    // so store opaque 0xFFRRGGBB (matching Director's RGB draw).
                                    if (comp) {
                                        R = raw[row + w + x];
                                        G = raw[row + size_t(w) * 2 + x];
                                        B = raw[row + size_t(w) * 3 + x];
                                    } else {
                                        R = raw[row + size_t(x) * 4 + 1];
                                        G = raw[row + size_t(x) * 4 + 2];
                                        B = raw[row + size_t(x) * 4 + 3];
                                    }
                                }
                                bmp->pixels[size_t(y) * w + x] = 0xFF000000u | (uint32_t(R) << 16) | (uint32_t(G) << 8) | B;
                            }
                        }
                    } else {
                        // 1/2/4/8-bit indexed
                        size_t rb = bitdRowBytes(w, depth);
                        size_t need = rb * size_t(h);
                        std::vector<uint8_t> unpacked;
                        const uint8_t* raw = bitd->data();
                        if (bitd->size() != need) {
                            unpacked = unpackBits(bitd->data(), bitd->size(), need);
                            raw = unpacked.data();
                        }
                        bmp->fileIndices.resize(size_t(w) * h);
                        int per = 8 / depth;
                        uint8_t mask = uint8_t((1 << depth) - 1);
                        for (int y = 0; y < h; ++y) {
                            size_t row = size_t(y) * rb;
                            for (int x = 0; x < w; ++x) {
                                uint8_t byte = raw[row + size_t(x / per)];
                                bmp->fileIndices[size_t(y) * w + x] =
                                    uint8_t((byte >> (8 - depth * ((x % per) + 1))) & mask);
                            }
                        }

                        if (depth == 1) {
                            for (size_t p = 0; p < bmp->fileIndices.size(); ++p) {
                                bmp->pixels[p] = bmp->fileIndices[p] ? 0xFF000000u : 0xFFFFFFFFu;
                            }
                        } else {
                            // Resolve palette
                            std::vector<uint32_t> table;
                            bool isSystem = false;
                            int sysId = 0;
                            if (clutId > 0) {
                                int palLib = (clutLib > 0) ? clutLib : rl->number;
                                const auto* cols = lookupPalette(palLib, clutId);
                                if (!cols) {
                                    for (const auto& cl : out.castLibs) {
                                        cols = lookupPalette(cl.number, clutId);
                                        if (cols) break;
                                    }
                                }
                                if (cols) {
                                    table = *cols;
                                    if (depth == 8 && table.size() == 256) {
                                        const auto& mac = builtIns.mac();
                                        for (int k = 246; k < 256; ++k) {
                                            if ((table[k] & 0xFFFFFFu) == 0 && (mac[k] & 0xFFFFFFu) != 0) {
                                                table[k] = mac[k];
                                            }
                                        }
                                    }
                                }
                            } else {
                                isSystem = true;
                                sysId = clutId - 1;
                                table = builtIns.get(sysId);
                            }

                            int step = (isSystem && depth < 8) ? (255 / ((1 << depth) - 1)) : 1;
                            bool sawIdx0 = false;
                            uint32_t idx0Col = 0xFFFFFFu;
                            for (size_t p = 0; p < bmp->fileIndices.size(); ++p) {
                                uint8_t idx = bmp->fileIndices[p];
                                uint32_t rgb = 0;
                                // Director 2-bit systemMac bitmaps show 255/170/85/0 greyscale!
                                if (isSystem && depth == 2 && sysId == -1) {
                                    static const uint32_t kGray2[4] = {0xFFFFFFu, 0xAAAAAAu, 0x555555u, 0x000000u};
                                    rgb = kGray2[idx & 3];
                                } else {
                                    size_t ti = size_t(idx) * size_t(step);
                                    rgb = (ti < table.size()) ? table[ti] : 0u;
                                }
                                bmp->pixels[p] = 0xFF000000u | (rgb & 0x00FFFFFFu);
                                if (idx == 0 && !sawIdx0) {
                                    sawIdx0 = true;
                                    idx0Col = rgb & 0x00FFFFFFu;
                                }
                            }
                            if (sawIdx0 && idx0Col != 0xFFFFFFu) bmp->keyColorRGB = idx0Col;
                        }
                    }
                    m.bitmap = std::move(bmp);
                } else if (const auto* jpeg = linked("ediM")) {
                    int jw = 0, jh = 0, jch = 0;
                    unsigned char* rgb = stbi_load_from_memory(
                        jpeg->data(), static_cast<int>(jpeg->size()), &jw, &jh, &jch, 4);
                    if (rgb && jw == w && jh == h) {
                        for (int p = 0; p < w * h; ++p) {
                            bmp->pixels[p] = 0xFF000000u |
                                (uint32_t(rgb[p * 4 + 0]) << 16) |
                                (uint32_t(rgb[p * 4 + 1]) << 8) |
                                uint32_t(rgb[p * 4 + 2]);
                        }
                        m.bitmap = std::move(bmp);
                    }
                    if (rgb) stbi_image_free(rgb);
                }
            }
        } else if (m.type == MemberType::Sound) {
            auto sd = std::make_shared<SoundData>();
            sd->loop = (pm.infoFlags & 0x10u) == 0;
            if (const auto* snd = linked("snd ")) {
                if (extractSoundChunk(*snd, *sd)) {
                    m.sound = std::move(sd);
                }
            }
        } else if (m.type == MemberType::Field || m.type == MemberType::Button) {
            decodeFieldMember(spec, specLen, linked("STXT"), rl->fonts, m);
        } else if (m.type == MemberType::Text) {
            // Minimal text-xtra fallback
            m.textData.font = "Arial";
            m.textData.fontSize = 12;
        } else if (m.type == MemberType::Shape && specLen >= 16) {
            m.shapeData.shapeType = beU16(spec, 0);
            int top = beI16(spec, 2);
            int left = beI16(spec, 4);
            int bottom = beI16(spec, 6);
            int right = beI16(spec, 8);
            m.width = right - left;
            m.height = bottom - top;
            m.shapeData.fillType = spec[14];
            m.shapeData.lineThickness = spec[15];
        } else if (m.type == MemberType::FilmLoop && specLen >= 8) {
            auto fl = std::make_shared<FilmLoopData>();
            fl->rectTop = beI16(spec, 0);
            fl->rectLeft = beI16(spec, 2);
            fl->rectBottom = beI16(spec, 4);
            fl->rectRight = beI16(spec, 6);
            uint32_t flags = specLen >= 12 ? beU32(spec, 8) : 0;
            fl->center = (flags & 0x01u) != 0;
            fl->crop = (flags & 0x02u) == 0;
            fl->sound = (flags & 0x08u) != 0;
            fl->loops = (flags & 0x20u) == 0;
            m.width = fl->rectRight - fl->rectLeft;
            m.height = fl->rectBottom - fl->rectTop;
            m.regX = m.width / 2;
            m.regY = m.height / 2;
            const auto* sc = linked("VWSC");
            if (!sc) sc = linked("SCVW");
            if (sc) {
                auto dec = decodeScoreChunk(*sc, nameOf, rl->number);
                fl->frameCount = dec.frameCount;
                fl->sprites = std::move(dec.sprites);
            }
            m.filmLoop = std::move(fl);
        } else if (m.type == MemberType::Script) {
            LingoScript ls;
            ls.id = static_cast<int>(out.scripts.size());
            ls.castLib = rl->number;
            ls.memberNum = m.number;
            ls.name = m.name;
            ls.lowerName = m.lowerName;
            uint16_t st = specLen >= 2 ? beU16(spec, 0) : 0;
            ls.scriptType = (st == 1) ? ScriptType::Score
                          : (st == 3) ? ScriptType::Movie
                          : (st == 7) ? ScriptType::Parent
                          : ScriptType::Unknown;
            if (rl->hasScriptCtx && pm.scriptId > 0 && pm.scriptId <= rl->scriptCtx.sections.size()) {
                int sec = rl->scriptCtx.sections[pm.scriptId - 1];
                if (sec > 0) {
                    ls.chunkId = sec;
                    if (const auto* sc = rl->file->chunk(sec)) {
                        parseLscr(*sc, rl->scriptCtx.names, rl->file->directorVersion ? rl->file->directorVersion : dirVersion, ls);
                    }
                }
            }
            m.scriptIndex = ls.id;
            uint64_t cmKey = (uint64_t(uint32_t(ls.castLib)) << 16) | uint32_t(ls.memberNum);
            out.scriptByCastMember[cmKey] = ls.id;
            if (!ls.lowerName.empty() && out.scriptByLowerName.find(ls.lowerName) == out.scriptByLowerName.end()) {
                out.scriptByLowerName[ls.lowerName] = ls.id;
            }
            if (ls.scriptType == ScriptType::Movie) {
                out.movieScriptIndices.push_back(ls.id);
            }
            out.scripts.push_back(std::move(ls));
        }
    }

    // Main score (VWSC) + Labels (VWLB)
    int vwscId = gameKeys.ownedFirst(1024, "VWSC");
    if (vwscId < 0) {
        auto ids = gameFile.idsWithTag("VWSC");
        if (!ids.empty()) vwscId = ids[0];
    }
    if (vwscId < 0) {
        error = "game.dcr missing VWSC score chunk";
        return false;
    }
    if (const auto* vwsc = gameFile.chunk(vwscId)) {
        auto dec = decodeScoreChunk(*vwsc, nameOf, 0);
        out.score.frameCount = dec.frameCount;
        out.score.sprites = std::move(dec.sprites);
        out.score.frameScripts = std::move(dec.frameScripts);
        out.score.palettes = std::move(dec.palettes);
    }

    if (out.score.frameCount < 1 || out.score.frameScripts.empty() || out.score.sprites.empty() ||
        out.scripts.empty() || out.movieScriptIndices.empty()) {
        error = "game.dcr contains no usable score or movie scripts";
        return false;
    }
    for (const auto& cl : out.castLibs) {
        if (!cl.external) continue;
        bool bitmap = false, sound = false;
        for (const auto& entry : cl.members) {
            const auto& m = entry.second;
            bitmap |= m && m->bitmap && !m->bitmap->pixels.empty();
            sound |= m && m->sound && !m->sound->mp3Bytes.empty();
        }
        if (!bitmap || !sound) {
            error = toLower(cl.fileName) + ": empty or incomplete external cast";
            return false;
        }
    }

    int vwlbId = gameKeys.ownedFirst(1024, "VWLB");
    if (vwlbId < 0) {
        auto ids = gameFile.idsWithTag("VWLB");
        if (!ids.empty()) vwlbId = ids[0];
    }
    if (vwlbId >= 0) {
        if (const auto* lb = gameFile.chunk(vwlbId)) {
            if (lb->size() >= 2) {
                uint16_t cnt = beU16(lb->data(), 0);
                size_t textLenOff = 2 + size_t(cnt) * 4;
                if (textLenOff + 4 <= lb->size()) {
                    uint32_t textLen = beU32(lb->data(), textLenOff);
                    size_t base = textLenOff + 4;
                    for (uint16_t i = 0; i < cnt; ++i) {
                        int frame = beU16(lb->data(), 2 + size_t(i) * 4);
                        uint16_t off = beU16(lb->data(), 2 + size_t(i) * 4 + 2);
                        uint32_t next = (i + 1 < cnt) ? beU16(lb->data(), 2 + size_t(i + 1) * 4 + 2) : textLen;
                        if (next < off) next = off;
                        size_t s = std::min(lb->size(), base + off);
                        size_t e = std::min(lb->size(), base + next);
                        std::string lname = decodeLatin1(lb->data() + s, e - s);
                        out.score.labelList.push_back({frame, lname});
                        std::string low = toLower(lname);
                        if (out.score.labelByLowerName.find(low) == out.score.labelByLowerName.end()) {
                            out.score.labelByLowerName[low] = frame;
                        }
                    }
                }
            }
        }
    }

    return true;
}

} // namespace bb
