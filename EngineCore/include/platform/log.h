#pragma once
#include <cstdarg>
#include <cstdio>

namespace AnimationAPP {

using LogCallback = void(*)(int level, const char* msg);

inline LogCallback& getLogCallback() {
    static LogCallback s_cb = nullptr;
    return s_cb;
}

inline void setLogCallback(LogCallback cb) {
    getLogCallback() = cb;
}

inline void engineLog(int level, const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    if (getLogCallback()) {
        getLogCallback()(level, buf);
    } else {
        fprintf(stderr, "[Engine] %s\n", buf);
    }
}

} // namespace AnimationAPP

#define ENGINE_LOG(fmt, ...) AnimationAPP::engineLog(0, fmt, ##__VA_ARGS__)
#define ENGINE_LOG_WARN(fmt, ...) AnimationAPP::engineLog(1, fmt, ##__VA_ARGS__)
#define ENGINE_LOG_ERROR(fmt, ...) AnimationAPP::engineLog(2, fmt, ##__VA_ARGS__)
#define ENGINE_LOG_BRIDGE(fmt, ...) AnimationAPP::engineLog(0, "[bridge.transport] " fmt, ##__VA_ARGS__)
