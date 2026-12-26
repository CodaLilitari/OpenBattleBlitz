#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bb {

struct ScenarioEvent {
    int tick = 0;
    std::string type;
    int x = 0, y = 0;
    int key = 0;
    bool down = false;
    double subMs = 0.0;

    bool operator==(const ScenarioEvent&) const = default;
};

struct Scenario {
    std::string name;
    int32_t seed = 1;
    int ticks = 60;
    std::vector<ScenarioEvent> events;
    std::string sourceSha1;

    // Includes seed, duration and the decoded input sequence. Ignores JSON formatting.
    std::string canonicalJson() const;
};

bool parseScenario(const std::string& json, Scenario& result, std::string& error);
bool loadScenario(const std::string& path, Scenario& result, std::string& error);

} // namespace bb
