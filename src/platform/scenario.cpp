#include "scenario.hpp"

#include "../extract/zip_reader.hpp"
#include "../runtime/director_engine.hpp"
#include "../third_party/json.h"

#include <algorithm>
#include <charconv>
#ifdef __ANDROID__
#include <cerrno>
#include <locale.h>
#endif
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <type_traits>

namespace bb {
namespace {

int keyCode(const std::string& k) {
    static const std::map<std::string, int> m = {
        {"keya", 0}, {"a", 0}, {"keys", 1}, {"s", 1}, {"keyd", 2}, {"d", 2},
        {"keyf", 3}, {"f", 3}, {"keyh", 4}, {"h", 4}, {"keyg", 5}, {"g", 5},
        {"keyz", 6}, {"z", 6}, {"keyx", 7}, {"x", 7}, {"keyc", 8}, {"c", 8},
        {"keyv", 9}, {"v", 9}, {"keyb", 11}, {"b", 11}, {"keyq", 12}, {"q", 12},
        {"keyw", 13}, {"w", 13}, {"keye", 14}, {"e", 14}, {"keyr", 15}, {"r", 15},
        {"keyy", 16}, {"y", 16}, {"keyt", 17}, {"t", 17},
        {"digit1", 18}, {"1", 18}, {"digit2", 19}, {"2", 19}, {"digit3", 20}, {"3", 20},
        {"digit4", 21}, {"4", 21}, {"digit6", 22}, {"6", 22}, {"digit5", 23}, {"5", 23},
        {"digit9", 25}, {"9", 25}, {"digit7", 26}, {"7", 26}, {"digit8", 28}, {"8", 28},
        {"digit0", 29}, {"0", 29}, {"keyo", 31}, {"o", 31}, {"keyu", 32}, {"u", 32},
        {"keyi", 34}, {"i", 34}, {"keyp", 35}, {"p", 35}, {"enter", 36}, {"return", 36},
        {"keyl", 37}, {"l", 37}, {"keyj", 38}, {"j", 38}, {"keyk", 40}, {"k", 40},
        {"keyn", 45}, {"n", 45}, {"keym", 46}, {"m", 46}, {"tab", 48},
        {"space", 49}, {"backspace", 51}, {"esc", 53}, {"escape", 53},
        {"left", 123}, {"arrowleft", 123}, {"right", 124}, {"arrowright", 124},
        {"down", 125}, {"arrowdown", 125}, {"up", 126}, {"arrowup", 126},
    };
    std::string low = bb::asciiLower(k);
    auto it = m.find(low);
    if (it != m.end()) return it->second;
    throw std::invalid_argument("unrecognized key name");
}

using Fields = std::map<std::string_view, json_value_s*>;

Fields fields(json_value_s* value, std::initializer_list<std::string_view> allowed) {
    auto* obj = json_value_as_object(value);
    if (!obj) throw std::invalid_argument("expected an object");
    Fields result;
    for (auto* p = obj->start; p; p = p->next) {
        std::string_view key(p->name->string, p->name->string_size);
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end())
            throw std::invalid_argument("unknown field '" + std::string(key) + "'");
        if (!result.emplace(key, p->value).second)
            throw std::invalid_argument("duplicate field '" + std::string(key) + "'");
    }
    return result;
}

json_value_s* required(const Fields& obj, std::string_view key) {
    auto it = obj.find(key);
    if (it == obj.end()) throw std::invalid_argument("missing field '" + std::string(key) + "'");
    return it->second;
}

std::string stringField(const Fields& obj, std::string_view key) {
    auto* s = json_value_as_string(required(obj, key));
    if (!s) throw std::invalid_argument(std::string(key) + " must be a string");
    return {s->string, s->string_size};
}

template<typename T = int>
T number(const Fields& obj, std::string_view key) {
    auto* n = json_value_as_number(required(obj, key));
    if (n) {
        T result{};
        auto* end = n->number + n->number_size;
#ifdef __ANDROID__
        // NDK r27's libc++ lacks floating-point from_chars. Keep JSON decimal
        // parsing independent of the device locale and consume the whole token.
        if constexpr (std::is_floating_point_v<T>) {
            std::string value(n->number,n->number_size);
            locale_t locale=newlocale(LC_NUMERIC_MASK,"C",nullptr);
            if (!locale) throw std::runtime_error("Cannot initialize numeric locale");
            char* tail=nullptr;
            errno=0;
            result=strtod_l(value.c_str(),&tail,locale);
            bool valid=errno!=ERANGE && tail==value.data()+value.size() && std::isfinite(result);
            freelocale(locale);
            if (valid) return result;
        } else
#endif
        {
            auto [ptr, ec] = std::from_chars(n->number, end, result);
            if (ec == std::errc{} && ptr == end && std::isfinite(result)) return result;
        }
    }
    throw std::invalid_argument(std::string(key) + (std::is_integral_v<T> ? " must be an integer" : " must be a finite number"));
}

ScenarioEvent eventFromJson(json_value_s* value, int ticks) {
    auto obj = fields(value, {"tick", "type", "x", "y", "key", "down", "subMs"});
    ScenarioEvent ev;
    ev.tick = number(obj, "tick");
    if (ev.tick < 1 || ev.tick > ticks) throw std::invalid_argument("tick outside 1..ticks");
    ev.type = stringField(obj, "type");
    if (ev.type == "key") {
        if (obj.contains("x") || obj.contains("y")) throw std::invalid_argument("unexpected coordinates on key event");
        auto* key = required(obj, "key");
        ev.key = key->type == json_type_string ? keyCode(stringField(obj, "key")) : number(obj, "key");
        if (ev.key < 0 || ev.key > 255) throw std::invalid_argument("Mac key code outside 0..255");
        auto* down = required(obj, "down");
        if (down->type != json_type_true && down->type != json_type_false)
            throw std::invalid_argument("down must be true or false");
        ev.down = down->type == json_type_true;
        if (obj.contains("subMs")) ev.subMs = number<double>(obj, "subMs");
        if (ev.subMs < 0 || ev.subMs > DirectorEngine::kFrameMs)
            throw std::invalid_argument("subMs outside a 30 Hz tick");
    } else if (ev.type == "down" || ev.type == "up" || ev.type == "move") {
        if (obj.contains("key") || obj.contains("down") || obj.contains("subMs"))
            throw std::invalid_argument("unexpected keyboard field on mouse event");
        ev.x = number(obj, "x");
        ev.y = number(obj, "y");
    } else {
        throw std::invalid_argument("unknown event type");
    }
    return ev;
}

} // namespace

bool parseScenario(const std::string& json, Scenario& result, std::string& error) {
    error.clear();
    json_parse_result_s issue{};
    std::unique_ptr<json_value_s, decltype(&std::free)> doc(
        json_parse_ex(json.data(), json.size(), json_parse_flags_default, nullptr, nullptr, &issue), &std::free);
    if (!doc) {
        error = "invalid JSON at byte " + std::to_string(issue.error_offset);
        return false;
    }
    Scenario parsed;
    std::string where;
    try {
        auto obj = fields(doc.get(), {"name", "seed", "ticks", "events"});
        if (obj.contains("name")) parsed.name = stringField(obj, "name");
        if (obj.contains("seed")) parsed.seed = number<int32_t>(obj, "seed");
        if (obj.contains("ticks")) parsed.ticks = number(obj, "ticks");
        if (parsed.ticks < 1) throw std::invalid_argument("ticks must be positive");
        auto* events = json_value_as_array(required(obj, "events"));
        if (!events) throw std::invalid_argument("events must be an array");
        for (auto* p = events->start; p; p = p->next) {
            where = "events[" + std::to_string(parsed.events.size()) + "]: ";
            parsed.events.push_back(eventFromJson(p->value, parsed.ticks));
        }
    } catch (const std::invalid_argument& ex) {
        error = where + ex.what();
        return false;
    }
    parsed.sourceSha1 = computeSha1Hex(reinterpret_cast<const uint8_t*>(json.data()), json.size());
    result = std::move(parsed);
    return true;
}

bool loadScenario(const std::string& path, Scenario& result, std::string& error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = "cannot open file";
        return false;
    }
    std::string data((std::istreambuf_iterator<char>(file)), {});
    return parseScenario(data, result, error);
}

std::string Scenario::canonicalJson() const {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10);
    out << "{\"seed\":" << seed << ",\"ticks\":" << ticks << ",\"events\":[";
    bool comma = false;
    for (const auto& e : events) {
        if (comma) out << ',';
        comma = true;
        out << "{\"tick\":" << e.tick << ",\"type\":\"" << e.type << '"';
        if (e.type == "key") {
            out << ",\"key\":" << e.key << ",\"down\":" << (e.down ? "true" : "false")
                << ",\"subMs\":" << e.subMs;
        } else {
            out << ",\"x\":" << e.x << ",\"y\":" << e.y;
        }
        out << '}';
    }
    out << "]}";
    return out.str();
}

} // namespace bb
