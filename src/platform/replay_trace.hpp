#pragma once

#include <cstdint>
#include <iosfwd>

namespace bb {

class DirectorEngine;
class FrameComparison;
struct Scenario;

uint64_t frameHash(const DirectorEngine& engine);
const char* executionMode(const DirectorEngine& engine);
void startTrace(std::ostream& out, const DirectorEngine& engine, const Scenario& input);
void traceTick(std::ostream* json, std::ostream* text, const DirectorEngine& engine);
void endTrace(std::ostream& out, const DirectorEngine& engine, const FrameComparison* pixels = nullptr);

} // namespace bb
