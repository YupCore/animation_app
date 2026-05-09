#include "engine_api.h"
#include "platform/log.h"
#include "utils/utilities.h"
#include "rendering/renderer.h"

#include <string>
#include <cstdint>

extern "C" {

void* engine_create(const EngineInitParams* params) {
    if (!params) return nullptr;

    if (params->log_callback)
        AnimationAPP::setLogCallback(params->log_callback);

    AnimationAPP::Utilities::setBasePaths(
        params->assets_path ? params->assets_path : "assets/",
        params->docs_path   ? params->docs_path   : "");

    AnimationAPP::Renderer* renderer = new AnimationAPP::Renderer();

    renderer->initEngine(params);

    ENGINE_LOG("engine_create: OK (%dx%d)", params->viewport_width, params->viewport_height);
    return renderer;
}

void engine_destroy(void* handle) {
    if (!handle) return;
    static_cast<AnimationAPP::Renderer*>(handle)->shutdown();
    delete static_cast<AnimationAPP::Renderer*>(handle);
}

void engine_resize(void* handle, int width, int height) {
    if (!handle) return;
    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);

    if (!renderer) return;

    renderer->setViewport(0, 0, width, height);
}

void engine_read_pixels(void* handle, void* dst, int stride) {
    if (!handle) return;
    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer || !dst) return;
    renderer->readPixels(dst, stride);
}

EngineFrameInfo engine_render_frame(void* handle, uint64_t frame_id, void* dst, int stride) {
    (void)frame_id;
    EngineFrameInfo info{};
    if (!handle || !dst) return info;

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) return info;

    info.width = renderer->getViewportWidth();
    info.height = renderer->getViewportHeight();

    const bool shouldRender = static_cast<AnimationAPP::Renderer*>(handle)->needsContinuousRendering();

    if (!shouldRender) return info;

    renderer->render();
    renderer->readPixels(dst, stride);

    info.rendered = 1;

    return info;
}

void engine_post_movement(void* handle, const EnginePointerEvent* event) {
    if (!handle || !event) return;

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) return;

    renderer->handlePointer(*event);
}

void engine_post_key(void* handle, const EngineKeyEvent* event) {
    if (!handle || !event) return;

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) return;

    //renderer->handleKey(*event); //TODO
}

void engine_save(void* handle, const char* path) {
    if (!handle  || !path || !*path) return;

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) return;

    renderer->getCanvas()->saveToFile(path);

}

void engine_load(void* handle, const char* path) {
    if (!handle || !path || !*path) return;

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) return;

    renderer->getCanvas()->loadFromFile(path);

}

void engine_set_log_callback(void (*callback)(int level, const char* msg)) {
    AnimationAPP::setLogCallback(callback);
}

EngineResponse engine_post_command(void* handle, const EngineCommandType type, const char* json_command, size_t payload_size) {

    EngineResponse response{};
    response.statusCode = 1;
    
     if (!handle || !json_command || payload_size == 0) return response;

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) return response;

    return renderer->handleCommand(type, json_command, payload_size);
}

} // extern "C"
