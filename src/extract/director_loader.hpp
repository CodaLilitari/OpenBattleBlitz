#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace bb {

struct ZipArchive;

// Simple typed value for parsed score behavior initializers (Lingo literals).
struct InitVal {
    enum class Kind { Null, Int, Float, String, Symbol, List, PropList };
    Kind kind = Kind::Null;
    int32_t i = 0;
    double f = 0.0;
    std::string s;
    std::vector<InitVal> list;
    std::vector<std::pair<std::string, InitVal>> propList;
};

struct BehaviorRef {
    int castLib = 0;
    int member = 0;
    std::string name;
    std::string paramsRaw;
    InitVal params;
    bool hasParams = false;
};

struct SpriteState {
    int from = 1;
    int to = 1;
    int castLib = 0;
    int member = 0;
    int locH = 0;
    int locV = 0;
    int width = 0;
    int height = 0;
    int ink = 0;
    int blend = 100;
    int blendRaw = 0;
    bool trails = false;
    bool stretch = false;
    bool flipH = false;
    bool flipV = false;
    uint32_t foreColor = 0xFF000000u; // ARGB (0xFFRRGGBB)
    uint32_t backColor = 0xFFFFFFFFu; // ARGB
    bool hasForeColor = false;
    bool hasBackColor = false;
    double rotation = 0.0;
    double skew = 0.0;
};

struct SpriteSpan {
    int channel = 0; // 1-based sprite channel
    int startFrame = 1;
    int endFrame = 1;
    std::vector<BehaviorRef> behaviors;
    std::vector<SpriteState> states;
};

struct FrameScriptSpan {
    int startFrame = 1;
    int endFrame = 1;
    int castLib = 0;
    int member = 0;
    std::string name;
    std::vector<BehaviorRef> behaviors;
};

struct PaletteRun {
    int startFrame = 1;
    int endFrame = 1;
    int castLib = 0; // < 0 for system palette
    int member = 0;
    std::string name;
    std::string system;
};

struct FilmLoopData {
    int rectLeft = 0, rectTop = 0, rectRight = 0, rectBottom = 0;
    bool center = false;
    bool crop = true;
    bool sound = false;
    bool loops = true;
    int frameCount = 0;
    std::vector<SpriteSpan> sprites;
};

struct LingoLiteral {
    enum class Kind { String, Int, Float, Void };
    Kind kind = Kind::Void;
    std::string s;
    int32_t i = 0;
    double f = 0.0;
};

struct LingoHandler {
    std::string name;
    std::string lowerName;
    int nameId = 0;
    std::vector<std::string> argNames;
    std::vector<std::string> localNames;
    std::vector<uint8_t> bytecode;
};

enum class ScriptType { Unknown = 0, Score = 1, Movie = 3, Parent = 7 };

struct LingoScript {
    int id = 0;          // unique index in GameData::scripts
    int chunkId = 0;     // Lscr chunk id
    int castLib = 0;
    int memberNum = 0;
    std::string name;
    std::string lowerName;
    ScriptType scriptType = ScriptType::Unknown;
    std::vector<std::string> names;       // Lnam table
    std::vector<std::string> properties;  // declared property names
    std::vector<std::string> globals;     // declared global names
    std::vector<LingoLiteral> literals;
    std::vector<LingoHandler> handlers;
    std::unordered_map<std::string, int> handlerByLowerName;
};

// Optional display artwork. Script-generated bitmaps have no replacement.
struct HdTexture {
    int width = 0, height = 0;
    bool explicitAlpha = false;
    std::vector<uint32_t> pixels; // straight alpha, 0xAARRGGBB
};

struct BitmapData {
    std::shared_ptr<const HdTexture> texture;
    int width = 0;
    int height = 0;
    int regX = 0;
    int regY = 0;
    int bitDepth = 0;
    bool useAlpha = false;
    uint32_t keyColorRGB = 0x00FFFFFFu; // 0x00RRGGBB
    // Native Windows BI_RGB 32-bit pixels: 0xAARRGGBB (little-endian bytes: B, G, R, A).
    // Always stored opaque (A=0xFF) for Director ink/matte rendering.
    std::vector<uint32_t> pixels;
    // File palette indices (width*height) for 1/2/4/8-bit bitmaps (used by Director shrink combining).
    std::vector<uint8_t> fileIndices;
    // Lazy-built 1-bit matte mask (edge-connected keyColor pixels = 0, interior/non-key = 1).
    mutable std::vector<uint8_t> matteMask;
    mutable uint32_t version = 1;

    const std::vector<uint8_t>& getMatteMask() const;
};

struct SoundData {
    std::vector<uint8_t> mp3Bytes;
    int sampleRate = 22050;
    int sampleCount = 0;
    int skipSamples = 0;
    int mpegSamples = 0;
    bool loop = false;
    // Decoded trimmed mono PCM samples [skipSamples, skipSamples + sampleCount)
    mutable std::vector<int16_t> pcm;
    mutable bool decoded = false;
    // A replacement covers the original playable region at the mixer's output rate.
    std::vector<int16_t> hdPcm;
    void ensureDecoded() const;
};

struct TextData {
    std::string text;
    std::string font = "Arial";
    int fontSize = 12;
    int fontStyle = 0; // bit 0 bold, bit 1 italic
    std::string alignment = "left";
    uint32_t colorARGB = 0xFFFFFFFFu;
    uint32_t bgColorARGB = 0xFF000000u;
    int boxLeft = 0, boxTop = 0, boxRight = 0, boxBottom = 0;
};

struct ShapeData {
    int shapeType = 1;
    int fillType = 1;
    int lineThickness = 1;
};

enum class MemberType {
    Empty = 0,
    Bitmap,
    FilmLoop,
    Field,
    Palette,
    Sound,
    Button,
    Shape,
    Script,
    Text,
    Other
};

struct MemberData {
    int castLib = 0;
    int number = 0;
    int chunkId = 0;
    std::string name;
    std::string lowerName;
    MemberType type = MemberType::Empty;

    int width = 0;
    int height = 0;
    int regX = 0;
    int regY = 0;

    std::shared_ptr<BitmapData> bitmap;
    std::shared_ptr<SoundData> sound;
    std::shared_ptr<FilmLoopData> filmLoop;
    TextData textData;
    ShapeData shapeData;
    std::vector<uint32_t> paletteRGB; // 0x00RRGGBB
    int scriptIndex = -1;             // index into GameData::scripts
    uint32_t version = 1;

    // Forked movie instances share artwork until Lingo requests a writable
    // image or changes its registration point. HD textures stay immutable.
    bool borrowedPixels = false;
    void detachBitmap() {
        if (borrowedPixels && bitmap) bitmap = std::make_shared<BitmapData>(*bitmap);
        borrowedPixels = false;
    }
};

struct CastLibData {
    int number = 0; // 1-based
    std::string name;
    std::string lowerName;
    bool external = false;
    std::string fileName;
    std::string initialFileName; // Movie link, which may point at an empty cast.
    int minMember = 1;
    std::map<int, std::shared_ptr<MemberData>> members;
    std::unordered_map<std::string, std::shared_ptr<MemberData>> byLowerName;
};

struct ScoreData {
    int stageWidth = 600;
    int stageHeight = 400;
    uint32_t stageBgColor = 0xFF000000u;
    int frameCount = 0;
    std::vector<std::pair<int, std::string>> labelList;
    std::unordered_map<std::string, int> labelByLowerName;
    std::vector<FrameScriptSpan> frameScripts;
    std::vector<PaletteRun> palettes;
    std::vector<SpriteSpan> sprites;
};

struct GameData {
    std::string sha1Hex;      // Container, empty for a directory.
    std::string contentSha1;  // Same for matching files across directories and ZIPs.
    bool referenceData = false;
    int textureScale = 1;
    size_t textureCount = 0, soundCount = 0;
    std::vector<CastLibData> castLibs; // index 0 = castLib 1
    std::unordered_map<std::string, int> castLibByLowerName;
    ScoreData score;
    std::vector<LingoScript> scripts;
    std::unordered_map<std::string, int> scriptByLowerName;
    std::unordered_map<uint64_t, int> scriptByCastMember; // (castLib<<16)|member -> scriptIndex
    std::vector<int> movieScriptIndices;
    std::vector<std::string> warnings;

    std::shared_ptr<MemberData> findMember(int num, int castLibNum = 0) const;
    std::shared_ptr<MemberData> findMemberByName(const std::string& name, int castLibNum = 0) const;
    int findCastLibByName(const std::string& name) const;
    int findScriptByName(const std::string& name) const;
    int findScriptByCastMember(int castLib, int member) const;
};

// Immutable file list used for reference identification and first-run setup.
struct OriginalFile { const char* name; const char* sha1; };
std::span<const OriginalFile> originalFiles();

bool loadGameData(const ZipArchive& pkg, GameData& out, std::string& error);

// Parse a Lingo behavior initializer string (used by loader and Lingo value()).
bool parseLingoLiteral(const std::string& text, InitVal& out);

} // namespace bb
