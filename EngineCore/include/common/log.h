#pragma once
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace AnimationAPP {

using LogCallback = void(*)(int level, const char* msg);

inline LogCallback& getLogCallback() {
    static LogCallback s_cb = nullptr;
    return s_cb;
}

inline void setLogCallback(LogCallback cb) {
    getLogCallback() = cb;
}

inline bool envTruthy(const char* value) {
    return value && value[0] != '\0' &&
           (std::strcmp(value, "1") == 0 ||
            std::strcmp(value, "true") == 0 ||
            std::strcmp(value, "TRUE") == 0 ||
            std::strcmp(value, "yes") == 0 ||
            std::strcmp(value, "YES") == 0 ||
            std::strcmp(value, "on") == 0 ||
            std::strcmp(value, "ON") == 0);
}

inline bool engineLogFileEnabled() {
    const char* value = std::getenv("ANIMATIONAPP_RENDER_DEBUG_LOG_FILE");
    return envTruthy(value);
}

inline FILE* engineLogFile() {
    static FILE* s_file = []() -> FILE* {
        if (!engineLogFileEnabled()) {
            return nullptr;
        }

        std::time_t now = std::time(nullptr);
        std::tm tm_value{};
#ifdef _WIN32
        localtime_s(&tm_value, &now);
#else
        localtime_r(&now, &tm_value);
#endif

        char filename[64] = {};
        std::strftime(filename, sizeof(filename), "debug-%Y%m%d-%H%M%S.log", &tm_value);
        FILE* file = nullptr;
#ifdef _WIN32
        if (fopen_s(&file, filename, "wb") != 0) {
            return nullptr;
        }
#else
        file = std::fopen(filename, "wb");
#endif
        if (file) {
            std::fprintf(file, "[Engine] native debug log file: %s\n", filename);
            std::fflush(file);
        }
        return file;
    }();
    return s_file;
}

inline void engineLog(int level, const char* fmt, ...) {
    char buf[4096];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    if (FILE* file = engineLogFile()) {
        std::fprintf(file, "[Engine][%d] %s\n", level, buf);
        std::fflush(file);
    }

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
