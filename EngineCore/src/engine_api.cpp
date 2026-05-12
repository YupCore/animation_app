#include "engine_api.h"
#include "platform/log.h"
#include "utils/utilities.h"
#include "rendering/renderer.h"
#include "core/constants.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <cstdint>
#include <chrono>
#include <cstring>
#include <mutex>
#include <vector>

#include <serializer.h>

namespace {

namespace fs = std::filesystem;

std::mutex g_last_error_mutex;
std::string g_last_error;
thread_local std::vector<std::uint8_t> g_command_response_scratch;

void SetLastError(const std::string& message) {
    std::lock_guard<std::mutex> lock(g_last_error_mutex);
    g_last_error = message;
}

void ClearLastError() {
    std::lock_guard<std::mutex> lock(g_last_error_mutex);
    g_last_error.clear();
}

EngineStatus ValidatePointerEvent(const EnginePointerEvent* event) {
    if (!event) {
        SetLastError("engine_post_movement: null event");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event->size != sizeof(EnginePointerEvent)) {
        SetLastError("engine_post_movement: invalid pointer event size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event->version != ENGINE_POINTER_EVENT_VERSION_1) {
        SetLastError("engine_post_movement: unsupported pointer event version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    return ENGINE_STATUS_OK;
}

template <typename TValue>
bool EncodePayload(const TValue& value,
                   std::vector<std::uint8_t>& out_payload,
                   std::string* error) {
    try {
        std::vector<unsigned char> buffer;
        zpp::serializer::memory_output_archive archive(buffer);
        archive(value);
        out_payload.assign(buffer.begin(), buffer.end());
        if (error) {
            error->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        if (error) {
            *error = ex.what();
        }
        return false;
    } catch (...) {
        if (error) {
            *error = "unknown encode failure";
        }
        return false;
    }
}

template <typename TValue>
bool DecodePayload(const std::uint8_t* payload,
                   std::size_t payload_size,
                   TValue& out_value,
                   std::string* error) {
    if (payload_size > 0 && payload == nullptr) {
        if (error) {
            *error = "non-empty payload has null pointer";
        }
        return false;
    }

    try {
        const auto* bytes = reinterpret_cast<const unsigned char*>(payload);
        zpp::serializer::memory_view_input_archive archive(bytes, payload_size);
        archive(out_value);
        if (archive.offset() != payload_size) {
            if (error) {
                *error = "payload has trailing bytes";
            }
            return false;
        }
        if (error) {
            error->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        if (error) {
            *error = ex.what();
        }
        return false;
    } catch (...) {
        if (error) {
            *error = "unknown decode failure";
        }
        return false;
    }
}

EngineResponse HandleEngineCommand(AnimationAPP::Renderer* renderer, const EngineCommandType type, const std::uint8_t* payload, const size_t payload_size) {
    EngineResponse response{};
    response.statusCode = -1;

    auto* canvas = renderer->getCanvas();
    if (!canvas) {
        response.statusCode = -2;
        SetLastError("engine_post_command: renderer canvas is unavailable");
        return response;
    }

    auto set_payload = [&](const auto& value,
                           const char* context_message) -> bool {
        std::string error;
        if (!EncodePayload(value, g_command_response_scratch, &error)) {
            response.statusCode = 2;
            SetLastError(
                std::string(context_message) +
                (error.empty() ? "" : std::string(": ") + error));
            return false;
        }
        response.payload = g_command_response_scratch.empty()
            ? nullptr
            : g_command_response_scratch.data();
        response.payload_size = g_command_response_scratch.size();
        return true;
    };

    switch (type) {
        case ENGINE_COMMAND_BRUSH_SETTINGS_GET: {
            const auto& settings = canvas->getBrushSettings();
            if (!set_payload(settings, "engine_post_command: failed to encode brush settings")) {
                return response;
            }
            response.statusCode = 0;
            return response;
        }
        case ENGINE_COMMAND_BRUSH_SETTINGS_SET: {
            if (!payload || payload_size == 0) {
                response.statusCode = 1;
                SetLastError("engine_post_command: brush settings payload is empty");
                return response;
            }

            AnimationAPP::BrushSettings settings;
            std::string error;
            if (!DecodePayload(payload, payload_size, settings, &error)) {
                response.statusCode = 2;
                SetLastError(
                    std::string("engine_post_command: failed to decode brush settings payload") +
                    (error.empty() ? "" : std::string(": ") + error));
                return response;
            }

            response.statusCode = canvas->applyBrushSettings(settings);
            if (response.statusCode != 0) {
                SetLastError("engine_post_command: failed to apply brush settings");
            }
            return response;
        }
        case ENGINE_COMMAND_BRUSH_PRESET_LIST: {
            std::vector<std::string> preset_names;
            const std::string brush_dir = AnimationAPP::Utilities::getPrefDir("brushes/");
            if (!brush_dir.empty() && fs::exists(brush_dir)) {
                for (const auto& entry : fs::directory_iterator(brush_dir)) {
                    if (entry.path().extension() == AnimationAPP::BRUSH_FILE_EXT) {
                        preset_names.push_back(entry.path().stem().generic_string());
                    }
                }
            }

            std::sort(preset_names.begin(), preset_names.end());
            if (!set_payload(preset_names, "engine_post_command: failed to encode brush preset list")) {
                return response;
            }
            response.statusCode = 0;
            return response;
        }
        case ENGINE_COMMAND_BRUSH_PRESET_LOAD: {
            if (!payload || payload_size == 0) {
                response.statusCode = 1;
                SetLastError("engine_post_command: brush preset payload is empty");
                return response;
            }

            std::string preset_name;
            std::string error;
            if (!DecodePayload(payload, payload_size, preset_name, &error)) {
                response.statusCode = 2;
                SetLastError(
                    std::string("engine_post_command: failed to decode brush preset name payload") +
                    (error.empty() ? "" : std::string(": ") + error));
                return response;
            }
            if (preset_name.empty()) {
                response.statusCode = 2;
                SetLastError("engine_post_command: brush preset name is empty");
                return response;
            }
            if (!canvas->loadBrushPreset(preset_name)) {
                response.statusCode = 3;
                SetLastError("engine_post_command: failed to load brush preset");
                return response;
            }

            if (!set_payload(canvas->getBrushSettings(), "engine_post_command: failed to encode loaded brush settings")) {
                return response;
            }
            response.statusCode = 0;
            return response;
        }
        default:
            response.statusCode = -1;
            SetLastError("engine_post_command: unknown command type");
            return response;
    }
}

} // namespace

extern "C" {

void* engine_create(const EngineInitParams* params) {
    if (!params) {
        SetLastError("engine_create: null init params");
        return nullptr;
    }

    if (params->log_callback)
        AnimationAPP::setLogCallback(params->log_callback);

    AnimationAPP::Utilities::setBasePaths(
        params->assets_path ? params->assets_path : "assets/",
        params->docs_path   ? params->docs_path   : "");

    AnimationAPP::Renderer* renderer = new AnimationAPP::Renderer();

    renderer->initEngine(params);
    ClearLastError();

    ENGINE_LOG("engine_create: OK (%dx%d)", params->viewport_width, params->viewport_height);
    return renderer;
}

void engine_destroy(void* handle) {
    if (!handle) return;
    static_cast<AnimationAPP::Renderer*>(handle)->shutdown();
    delete static_cast<AnimationAPP::Renderer*>(handle);
}

EngineStatus engine_resize(void* handle, int width, int height) {
    if (!handle) {
        SetLastError("engine_resize: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (width <= 0 || height <= 0) {
        SetLastError("engine_resize: width and height must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_resize: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    renderer->setViewport(0, 0, width, height);
    ClearLastError();
    return ENGINE_STATUS_OK;
}

void engine_read_pixels(void* handle, void* dst, int stride) {
    if (!handle) return;
    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer || !dst) return;
    renderer->readPixels(dst, stride);
}

EngineFrameInfo engine_render_frame(void* handle, uint64_t frame_id, void* dst, int stride) {
    EngineFrameInfo info{};
    if (!handle || !dst) return info;

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) return info;

    info.width = renderer->getViewportWidth();
    info.height = renderer->getViewportHeight();

    const bool shouldRender = (frame_id == 0) || renderer->needsContinuousRendering();

    if (!shouldRender) return info;

    renderer->render();
    const auto readback_start = std::chrono::steady_clock::now();
    renderer->readPixels(dst, stride);
    const auto readback_end = std::chrono::steady_clock::now();
    info.readback_time_us = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            readback_end - readback_start)
            .count());

    info.rendered = 1;

    return info;
}

EngineStatus engine_post_movement(void* handle, const EnginePointerEvent* event) {
    if (!handle) {
        SetLastError("engine_post_movement: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    const EngineStatus pointer_status = ValidatePointerEvent(event);
    if (pointer_status != ENGINE_STATUS_OK) {
        return pointer_status;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_post_movement: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    renderer->handlePointer(*event);
    ClearLastError();
    return ENGINE_STATUS_OK;
}

void engine_post_key(void* handle, const EngineKeyEvent* event) {
    if (!handle || !event) return;

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) return;

    //renderer->handleKey(*event); //TODO
}

EngineStatus engine_save(void* handle, const char* path) {
    if (!handle) {
        SetLastError("engine_save: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!path || !*path) {
        SetLastError("engine_save: empty path");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer || !renderer->getCanvas()) {
        SetLastError("engine_save: renderer/canvas unavailable");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    if (!renderer->getCanvas()->saveToFile(path)) {
        SetLastError(std::string("engine_save: failed to save project to '") + path + "'");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_load(void* handle, const char* path) {
    if (!handle) {
        SetLastError("engine_load: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!path || !*path) {
        SetLastError("engine_load: empty path");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer || !renderer->getCanvas()) {
        SetLastError("engine_load: renderer/canvas unavailable");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    if (!renderer->getCanvas()->loadFromFile(path)) {
        SetLastError(std::string("engine_load: failed to load project from '") + path + "'");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

void engine_set_log_callback(void (*callback)(int level, const char* msg)) {
    AnimationAPP::setLogCallback(callback);
}

EngineResponse engine_post_command(void* handle, const EngineCommandType type, const std::uint8_t* payload, size_t payload_size) {

    EngineResponse response{};
    response.statusCode = 1;
    
    if (!handle) {
        SetLastError("engine_post_command: null engine handle");
        return response;
    }
    if (payload_size > 0 && !payload) {
        SetLastError("engine_post_command: non-empty payload has null pointer");
        return response;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_post_command: invalid renderer handle");
        return response;
    }

    response = HandleEngineCommand(renderer, type, payload, payload_size);
    if (response.statusCode == 0) {
        ClearLastError();
    }
    return response;
}

const char* engine_last_error(void) {
    std::lock_guard<std::mutex> lock(g_last_error_mutex);
    return g_last_error.empty() ? nullptr : g_last_error.c_str();
}

size_t engine_last_error_copy(char* out_buffer, size_t out_buffer_size) {
    std::lock_guard<std::mutex> lock(g_last_error_mutex);
    const size_t needed = g_last_error.size();
    if (!out_buffer || out_buffer_size == 0) {
        return needed;
    }

    const size_t copy_len = (needed < out_buffer_size - 1) ? needed : (out_buffer_size - 1);
    std::memcpy(out_buffer, g_last_error.data(), copy_len);
    out_buffer[copy_len] = '\0';
    return needed;
}

} // extern "C"
