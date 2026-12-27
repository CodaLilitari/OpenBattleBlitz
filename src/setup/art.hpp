#pragma once

#include "setup.hpp"

#include <string_view>

namespace bb::setup::ui {

using Color = unsigned;
struct Box { int x, y, w, h; };
struct Point { int x, y; };

constexpr int width = 800, height = 552;
constexpr Color night = 0x0c1426, field = 0x070f20, white = 0xf7fbff,
                muted = 0xb0c1d9, mint = 0x53efd8, gold = 0xffd448;
enum Control { Source, Browse, Picture, Sound, Cancel, Play, Count };
constexpr Box bounds[Count] = {
    {38, 226, 572, 36}, {632, 220, 134, 48},
    {34, 334, 357, 84}, {409, 334, 357, 84},
    {34, 474, 104, 52}, {525, 474, 241, 52}
};
constexpr const char* labels[Count] = {
    "Original game path", "Browse", "HD picture", "HD sound", "Cancel", "Set up and play"
};

struct Canvas {
    virtual ~Canvas() = default;
    virtual void rect(int x, int y, int w, int h, Color color) = 0;
    virtual void oval(int x, int y, int w, int h, Color color) = 0;
    virtual void polygon(Color color, std::span<const Point> points) = 0;
    void poly(Color color, std::initializer_list<Point> points) { polygon(color, points); }
    virtual void text(Box area, const std::string& s, int pixels, Color color,
                      bool bold = false, bool centered = false) = 0;
};

struct State {
    Options options;
    bool installed = false;
    std::string error;
    int progress = 0;
};

void backdrop(Canvas& c, const State& state, bool focused);
void button(Canvas& c, Control id, const State& state, bool hot, bool focused, bool down);
std::string label(Control id, const State& state);

} // namespace bb::setup::ui
