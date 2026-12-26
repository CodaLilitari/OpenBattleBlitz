#pragma once

#include "../runtime/stage.hpp"
#define STBI_NO_STDIO
#include "../third_party/stb_image.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <ostream>
#include <span>
#include <stdexcept>
#include <vector>

namespace bb {

// A read-only observer. The game never receives pixels or values from the reference.
class FrameComparison {
public:
    void check(const std::filesystem::path& directory, const Stage& stage, int tick) {
        char name[32];
        std::snprintf(name, sizeof(name), "%06d.png", tick);
        const auto path = directory / name;
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        if (!input) throw std::runtime_error("Missing reference frame " + path.string());
        const auto length = input.tellg();
        // The 600x400 RGB capture is less than 1 MB even without compression.
        if (length < 26 || length > 4 * 1024 * 1024)
            throw std::runtime_error("Invalid reference frame size " + path.string());
        std::vector<unsigned char> bytes(static_cast<size_t>(length));
        input.seekg(0);
        if (!input.read(reinterpret_cast<char*>(bytes.data()), length))
            throw std::runtime_error("Cannot read " + path.string());
        const unsigned char signature[] = {137,80,78,71,13,10,26,10};
        int w = 0, h = 0, channels = 0;
        if (!std::equal(std::begin(signature), std::end(signature), bytes.begin()) ||
            bytes[24] != 8 || bytes[25] != 2 ||
            !stbi_info_from_memory(bytes.data(), int(bytes.size()), &w, &h, &channels) ||
            w != stage.width() || h != stage.height() || channels != 3)
            throw std::runtime_error("Expected a stage-sized RGB PNG at " + path.string());
        std::unique_ptr<unsigned char, decltype(&stbi_image_free)> rgb(
            stbi_load_from_memory(bytes.data(), int(bytes.size()), &w, &h, &channels, 3), stbi_image_free);
        if (!rgb || w != stage.width() || h != stage.height())
            throw std::runtime_error("Cannot decode " + path.string());
        compare(stage.framebuffer(), {rgb.get(), size_t(w) * h * 3}, w, tick);
    }

    void compare(std::span<const uint32_t> stage, std::span<const unsigned char> rgb, int width, int tick) {
        if (tick != frames_ + 1 || width <= 0 || stage.empty() || stage.size() % width ||
            rgb.size() != stage.size() * 3)
            throw std::runtime_error("Invalid frame comparison input");
        ++frames_;
        pixels_ += stage.size();
        const auto before = differentPixels_;
        for (size_t i = 0; i < stage.size(); ++i) {
            const uint32_t expected = (rgb[3*i] << 16) | (rgb[3*i+1] << 8) | rgb[3*i+2];
            const uint32_t actual = stage[i] & 0xffffff;
            if (actual == expected) continue;
            if (differentPixels_++ == 0) {
                firstTick_ = tick;
                firstX_ = int(i % width);
                firstY_ = int(i / width);
                firstExpected_ = expected;
                firstActual_ = actual;
            }
        }
        if (before != differentPixels_) ++differentFrames_;
    }

    bool matches() const { return frames_ > 0 && !differentPixels_; }

    void write(std::ostream& out) const {
        out << "{\"frames\":" << frames_ << ",\"pixels\":" << pixels_
            << ",\"differentFrames\":" << differentFrames_ << ",\"differentPixels\":" << differentPixels_
            << ",\"first\":";
        if (!differentPixels_) out << "null";
        else out << "{\"tick\":" << firstTick_ << ",\"x\":" << firstX_ << ",\"y\":" << firstY_
                 << ",\"expected\":" << firstExpected_ << ",\"actual\":" << firstActual_ << '}';
        out << '}';
    }

private:
    int frames_ = 0, differentFrames_ = 0;
    uint64_t pixels_ = 0, differentPixels_ = 0;
    int firstTick_ = 0, firstX_ = 0, firstY_ = 0;
    uint32_t firstExpected_ = 0, firstActual_ = 0;
};

} // namespace bb
