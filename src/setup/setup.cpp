#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include "recipe.hpp"
#include "../extract/zip_reader.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>

namespace bb::setup {

Bytes readFile(const fs::path& path, size_t limit) {
    auto name = utf8Path(path.filename());
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(path, ec)))
        throw std::runtime_error("Missing or linked file: " + name);
    auto length = fs::file_size(path);
    if (!length || length > limit) throw std::runtime_error("Unexpected file size: " + name);
    std::ifstream file(path, std::ios::binary);
    Bytes bytes(static_cast<size_t>(length));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(length)) || file.peek() != EOF)
        throw std::runtime_error("Cannot read " + name);
    return bytes;
}

void writeFile(const fs::path& path, View bytes) {
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    file.close();
    if (!file) throw std::runtime_error("Could not save " + utf8Path(path.filename()) + ". Check space and permissions.");
}

void writeText(const fs::path& path, const std::string& text) {
    writeFile(path, {reinterpret_cast<const uint8_t*>(text.data()), text.size()});
}

fs::path executableDirectory() {
#ifdef _WIN32
    std::wstring buffer(32768, L'\0');
    auto n = GetModuleFileNameW(nullptr, buffer.data(), DWORD(buffer.size()));
    if (!n || n == buffer.size()) throw std::runtime_error("Cannot locate executable");
    buffer.resize(n);
    return fs::path(buffer).parent_path();
#elif defined(__ANDROID__)
    // The Android host copies its bundled recipe to app-private storage.
    return home();
#else
    return fs::read_symlink("/proc/self/exe").parent_path();
#endif
}

fs::path home() {
#ifdef _WIN32
    if (auto p = _wgetenv(L"OBB_HOME"); p && *p) return fs::absolute(p);
    if (auto p = _wgetenv(L"LOCALAPPDATA"); p && *p) return fs::path(p) / "OpenBattleBlitz" / "data";
#else
    if (auto p = std::getenv("OBB_HOME"); p && *p) return fs::absolute(p);
    if (auto p = std::getenv("XDG_DATA_HOME"); p && *p == '/') return fs::path(p) / "OpenBattleBlitz";
    if (auto p = std::getenv("HOME"); p && *p) return fs::path(p) / ".local/share/OpenBattleBlitz";
#endif
    throw std::runtime_error("Set OBB_HOME to a writable folder and try again.");
}

EnhancementOptions Installation::enhancements() const {
    EnhancementOptions packs;
    packs.hd = enabled.picture;
    if (enabled.picture) packs.textures = utf8Path(scoreboard);
    if (enabled.sound) packs.sounds = utf8Path(sounds);
    return packs;
}

namespace {

constexpr auto pictureId = "5d4abf89080ba09b98e746b5caebcf82eb341e84";
constexpr auto soundId = "3a3e2154d3e4b7aa7e1c85fede35af077f8b849b";

bool plainDirectory(const fs::path& path) {
    std::error_code ec;
    if (path.empty() || !fs::is_directory(fs::symlink_status(path, ec))) return false;
#ifdef _WIN32
    if (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return false;
#endif
    return true;
}

std::string digest(View bytes) {
    return computeSha1Hex(bytes.data(), bytes.size());
}

ZipArchive verified(const fs::path& source) {
    ZipArchive package;
    std::string error;
    if (source.empty() || !loadGamePackage(utf8Path(source), package, error))
        throw std::runtime_error(error.empty() ? "Choose the original ZIP, DCR movie or its game folder." : error);
    for (const auto& item : originalFiles()) {
        auto entry = package.files.find(item.name);
        if (entry == package.files.end() || entry->second.empty())
            throw std::runtime_error(std::string("Missing original file: ") + item.name);
        if (digest(entry->second) != item.sha1)
            throw std::runtime_error(std::string("Different original: ") + item.name + ". Select the supported game data.");
    }
    return package;
}

GameData decode(const ZipArchive& pkg) {
    std::string error;
    GameData game;
    if (!loadGameData(pkg, game, error) || !game.referenceData)
        throw std::runtime_error("Game data could not be decoded. " + error);
    return game;
}

// Read exactly one flat component. Nothing in the source ZIP or marker can
// nominate a destination filename or redirect a write into an old install.
void checkOriginals(const fs::path& path) {
    if (!plainDirectory(path)) throw std::runtime_error("Choose the original Battle Blitz data.");
    size_t count = 0;
    for (const auto& entry : fs::directory_iterator(path)) {
        if (!fs::is_regular_file(entry.symlink_status()) || ++count > originalFiles().size())
            throw std::runtime_error("Unexpected file in installed game folder");
    }
    for (const auto& item : originalFiles())
        if (digest(readFile(path / item.name, 16 * 1024 * 1024)) != item.sha1)
            throw std::runtime_error(std::string("Restore original file: ") + item.name);
}

void checkPack(const fs::path& path, bool picture) {
    if (!plainDirectory(path)) throw std::runtime_error("Missing pack. Run setup to repair it.");
    std::map<std::string, std::string> entries;
    size_t remaining = picture ? 1024 * 1024 : 20 * 1024 * 1024;
    const size_t expected = picture ? 21 : 136;
    for (const auto& file : fs::directory_iterator(path)) {
        if (entries.size() >= expected) throw std::runtime_error("Unexpected file in installed pack");
        auto bytes = readFile(file.path(), remaining);
        remaining -= bytes.size();
        entries.emplace(utf8Path(file.path().filename()), digest(bytes));
    }
    std::string list;
    for (const auto& [name, hash] : entries) list += name + " " + hash + "\n";
    auto id = computeSha1Hex(reinterpret_cast<const uint8_t*>(list.data()), list.size());
    if (id != (picture ? pictureId : soundId))
        throw std::runtime_error(std::string(picture ? "Picture" : "Sound") + " pack differs. Run setup to repair it.");
}

bool validName(const std::string& name, std::string_view prefix) {
    return name.starts_with(prefix) && name.size() == prefix.size()+16 &&
           name.find_first_not_of("0123456789abcdef", prefix.size()) == std::string::npos;
}

Installation selection(const fs::path& root) {
    if (!plainDirectory(root)) throw std::runtime_error("No installation yet.");
    const auto bytes = readFile(root / "active.txt", 256);
    std::istringstream info(std::string(bytes.begin(), bytes.end()));
    std::string version, game, picture, sound, extra;
    int p, s;
    if (!(info >> version >> game >> picture >> sound >> p >> s) || info >> extra ||
        version != "OBB-INSTALL-1" || !validName(game, "game-") ||
        (picture != "-" && !validName(picture, "scoreboard-")) ||
        (sound != "-" && !validName(sound, "sounds-")) ||
        (p != 0 && (p != 1 || picture == "-")) || (s != 0 && (s != 1 || sound == "-")))
        throw std::runtime_error("Invalid installation record. Select the original game to repair.");
    Installation installed;
    installed.game = root / game;
    if (picture != "-") installed.scoreboard = root / picture;
    if (sound != "-") installed.sounds = root / sound;
    installed.enabled = {bool(p), bool(s)};
    return installed;
}

std::string filename(const fs::path& path) {
    return path.empty() ? "-" : utf8Path(path.filename());
}

// Each operation owns only the fresh directories it created. The old record
// stays readable until all requested parts have survived a second load.
struct Transaction {
    std::vector<fs::path> created;
    ~Transaction() {
        std::error_code ec;
        for (const auto& path : created) fs::remove_all(path, ec);
    }
    fs::path stage(const fs::path& root, const char* prefix) {
        uint64_t stamp = uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
        for (unsigned i = 0; i < 32; ++i) {
            std::ostringstream name;
            name << prefix << std::hex << std::setfill('0') << std::setw(16) << (stamp+i);
            auto dir = root / name.str();
            if (!fs::create_directory(dir)) continue;
            created.push_back(dir);
            return dir;
        }
        throw std::runtime_error("Could not create private installation folder");
    }
    void activate(const fs::path& root, const Installation& result) {
        auto marker = root / "active.txt";
        if (fs::exists(fs::symlink_status(marker))) {
            const auto bytes = readFile(marker, 256);
            if (!std::string_view(reinterpret_cast<const char*>(bytes.data()),bytes.size()).starts_with("OBB-INSTALL-1 "))
                throw std::runtime_error("An unrelated active.txt already exists. Choose another data folder.");
        }
        auto scratch = stage(root, "pending-");
        auto pending = scratch / "active.txt";
        writeText(pending, "OBB-INSTALL-1 " + filename(result.game) + " " + filename(result.scoreboard) +
                  " " + filename(result.sounds) + (result.enabled.picture ? " 1" : " 0") +
                  (result.enabled.sound ? " 1\n" : " 0\n"));
#ifdef _WIN32
        if (!MoveFileExW(pending.c_str(), marker.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Could not save setup. Close other setup windows and try again.");
#else
        fs::rename(pending, marker);
#endif
        created.clear();
        std::error_code ec;
        fs::remove(scratch, ec);
    }
};

void ensureSeparate(const fs::path& root, const fs::path& source) {
    auto input = fs::canonical(source);
    if (fs::is_regular_file(input)) return;
    auto dir = fs::weakly_canonical(fs::absolute(root));
    while (!dir.empty()) {
        std::error_code ec;
        if (fs::equivalent(dir, input, ec))
            throw std::runtime_error("Choose an install folder outside the original data folder.");
        if (dir == dir.parent_path()) break;
        dir = dir.parent_path();
    }
}

} // namespace

Installation readInstallation(const fs::path& root) {
    auto result = selection(root);
    checkOriginals(result.game);
    if (result.enabled.picture) checkPack(result.scoreboard, true);
    if (result.enabled.sound) checkPack(result.sounds, false);
    return result;
}

Options savedOptions(const fs::path& root) {
    try { return selection(root).enabled; }
    catch (const std::exception&) { return {}; }
}

fs::path suggestSource(const fs::path& root) {
    try {
        auto old = selection(root);
        checkOriginals(old.game);
        return old.game;
    } catch (const std::exception&) {}
    for (auto file : {"ttbattleblitz.zip", "game.dcr", "battleblitz.dcr"}) {
        auto candidate = executableDirectory() / file;
        std::error_code ec;
        if (fs::is_regular_file(candidate, ec)) return candidate;
    }
    return {};
}

Installation install(const fs::path& root, const fs::path& source, Options options, const Progress& progress) {
    progress(3);
    auto package = verified(source);
    ensureSeparate(root, nativePath(package.sourcePath));
    progress(12);
    Installation result;
    try { result = selection(root); } catch (const std::exception&) {}
    result.enabled = options;
    fs::create_directories(root);
    if (!plainDirectory(root)) throw std::runtime_error("Choose a local data folder without links.");
    Transaction transaction;
    try { checkOriginals(result.game); }
    catch (const std::exception&) {
        result.game = transaction.stage(root, "game-");
        for (const auto& item : originalFiles()) writeFile(result.game / item.name, package.files.at(item.name));
        checkOriginals(result.game);
    }
    progress(18);
    auto game = decode(verified(result.game));
    progress(23);
    if (options.picture) {
        try { checkPack(result.scoreboard, true); }
        catch (const std::exception&) {
            result.scoreboard = transaction.stage(root, "scoreboard-");
            buildDigits(game, result.scoreboard, 2);
            checkPack(result.scoreboard, true);
        }
    }
    progress(30);
    if (options.sound) {
        try { checkPack(result.sounds, false); }
        catch (const std::exception&) {
            result.sounds = transaction.stage(root, "sounds-");
            buildSounds(game, result.sounds, progress);
            checkPack(result.sounds, false);
        }
    }
    progress(93);
    std::string error;
    if (!loadEnhancements(game, result.enhancements(), error) ||
        game.textureCount != (options.picture ? 20u : 0u) || game.soundCount != (options.sound ? 135u : 0u))
        throw std::runtime_error("Pack validation failed. " + error);
    progress(99);
    transaction.activate(root, result);
    return result;
}

void exportDigits(const fs::path& source, const fs::path& output, int scale) {
    auto package = verified(source);
    ensureSeparate(output, nativePath(package.sourcePath));
    auto game = decode(package);
    if (scale < 2 || scale > 4) throw std::runtime_error("Choose 2, 3 or 4 for the texture scale.");
    if (!fs::create_directories(output)) throw std::runtime_error("Choose a new output directory.");
    Transaction transaction;
    transaction.created.push_back(output);
    buildDigits(game, output, scale);
    transaction.created.clear();
}

} // namespace bb::setup
