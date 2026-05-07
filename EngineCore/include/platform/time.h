#pragma once
#include <chrono>
#include <cstdint>

namespace AnimationAPP {
namespace Time {

inline uint64_t getTicksMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(
        duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

inline double getTicksSec() {
    return static_cast<double>(getTicksMs()) / 1000.0;
}

inline std::chrono::steady_clock::time_point now() {
    return std::chrono::steady_clock::now();
}

inline double elapsedSeconds(std::chrono::steady_clock::time_point from,
                              std::chrono::steady_clock::time_point to) {
    using namespace std::chrono;
    return duration_cast<duration<double>>(to - from).count();
}

} // namespace Time
} // namespace AnimationAPP
