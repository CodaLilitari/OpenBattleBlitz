#pragma once
#include <cstdint>

namespace bb {

// Map the event's 32-bit millisecond clock to the caller's monotonic clock.
// Both readings come from the same platform counter, so wrap is harmless.
inline double eventTimeMs(double now, uint32_t counter, uint32_t stamp) {
    uint32_t age = counter - stamp;
    return age > 0x7fffffffU ? now : now - age;
}

} // namespace bb
