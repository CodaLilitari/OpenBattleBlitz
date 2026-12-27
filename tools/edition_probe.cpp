// Read a single local Director file from stdin, or count the playable package.
// The Python front end supplies bounded inputs. Only metadata leaves this process.
#include "extract/director_loader.hpp"
#include "extract/rifx.hpp"
#include "extract/zip_reader.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <map>
#include <set>
#include <string_view>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
using namespace bb;

namespace {
using Bytes = std::vector<uint8_t>;
constexpr std::array<std::string_view, 13> labels{{
    "robin","red x","black fire","terra","slade","deathstroke","speedy",
    "kid flash","aqualad","bumblebee","brother blood","mad mod","cheshire"
}};

char fold(uint8_t b) {
    return b >= 'A' && b <= 'Z' ? char(b + 32) : char(b);
}

// Optional single separators, no joining across NUL-terminated strings.
// Check Latin, UTF-16LE and UTF-16BE independently.
bool found(const Bytes& data, size_t at, std::string_view term, size_t stride, size_t low) {
    for (char ch : term) {
        if (at + stride > data.size()) return false;
        if (stride == 2 && data[at + 1 - low]) return false;
        char c = fold(data[at+low]);
        if (ch == ' ') {
            if (c == ' ' || c == '-' || c == '_') at += stride;
            continue;
        }
        if (c != ch) return false;
        at += stride;
    }
    return true;
}
void scan(const Bytes& data, std::set<std::string_view>& hits) {
    static const auto terms = [] {
        std::array<std::vector<std::string_view>, 256> index;
        for (auto word : labels) index[uint8_t(word.front())].push_back(word);
        return index;
    }();
    for (size_t pos = 0; pos < data.size(); ++pos) {
        for (auto word : terms[uint8_t(fold(data[pos]))]) {
            if (found(data,pos,word,1,0) || found(data,pos,word,2,0)
                || (pos && found(data,pos-1,word,2,1))) hits.insert(word);
        }
    }
}

int inspectMovie() {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    Bytes data;
    std::array<char,65536> block{};
    while (std::cin) {
        std::cin.read(block.data(), block.size());
        if (data.size() + std::cin.gcount() > 128u*1024*1024) return 2;
        data.insert(data.end(),block.data(),block.data()+std::cin.gcount());
    }
    DirectorFile movie;
    std::string error;
    if (!movie.open(data,error)) { std::cerr << error << '\n'; return 3; }
    auto ids = movie.chunkIds();
    size_t read = 0, scripts = 0;
    std::vector<int> empty;
    std::map<std::string_view,int> counts;
    for (int id : ids) {
        auto chunk = movie.chunk(id);
        if (!chunk) continue;
        ++read;
        if (movie.chunkTag(id) == "Lscr") {
            ++scripts;
            if (chunk->size() >= 92 && !beU16(chunk->data(),72)) empty.push_back(id);
        }
        std::set<std::string_view> hits;
        scan(*chunk,hits);
        for (auto term : hits) ++counts[term];
    }
    std::cout << "{\"indexed\":" << ids.size() << ",\"readable\":" << read
              << ",\"scripts\":" << scripts << ",\"no_handlers\":[";
    for (size_t i=0; i<empty.size(); ++i) std::cout << (i?",":"") << empty[i];
    std::cout << "],\"named_chunks\":{";
    bool first = true;
    for (auto [word,n] : counts) {
        std::cout << (first?"":",") << '"' << word << "\":" << n;
        first=false;
    }
    std::cout << "}}\n";
    return 0;
}

int inspectPackage(const std::string& path) {
    ZipArchive package;
    GameData game;
    std::string error;
    if (!loadGamePackage(path,package,error) || !loadGameData(package,game,error)) {
        std::cerr << error << '\n';
        return 4;
    }
    size_t members = 0, bitmaps = 0, adapters = 0, ai = 0, handlers = 0;
    size_t figures = 0, controls = 0, banners = 0;
    for (const auto& lib : game.castLibs) for (const auto& [id,m] : lib.members) {
        if (!m) continue;
        ++members;
        if (!m->bitmap) continue;
        ++bitmaps;
        const auto& name = m->lowerName;
        figures += lib.name == "select_screen" && name.starts_with("figure_still_");
        controls += lib.name == "controls_screen" && name.starts_with("controls_") && name.ends_with("_overlay");
        banners += lib.name == "versus_screen" && name.ends_with("_vs.name");
    }
    for (const auto& script : game.scripts) {
        handlers += script.handlers.size();
        auto& name = script.lowerName;
        if (!name.starts_with("class_")) continue;
        if (name != "class_keyadapter" && name.ends_with("keyadapter")) ++adapters;
        if (name != "class_ai" && name.ends_with("ai")) ++ai;
    }
    std::cout << "{\"content_sha1\":\"" << game.contentSha1 << "\",\"cast_members\":" << members
              << ",\"bitmaps\":" << bitmaps << ",\"scripts\":" << game.scripts.size()
              << ",\"handlers\":" << handlers << ",\"key_adapters\":" << adapters
              << ",\"computer_adapters\":" << ai << ",\"select_figures\":" << figures
              << ",\"controls_overlays\":" << controls << ",\"versus_names\":" << banners << "}\n";
    return 0;
}
}

int main(int argc,char** argv) {
    if (argc==1) return inspectMovie();
    if (argc==3 && std::string_view(argv[1])=="--package") return inspectPackage(argv[2]);
    return 2;
}
