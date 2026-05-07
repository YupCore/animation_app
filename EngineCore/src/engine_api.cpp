#include "engine_api.h"
#include "platform/log.h"
#include "utils/utilities.h"
#include "rendering/renderer.h"

#include <memory>
#include <mutex>
#include <unordered_map>

struct EngineCore_ {
    std::unique_ptr<AnimationAPP::Renderer> renderer;

    // Guards renderer access across the render thread and the Flutter UI thread.
    std::mutex renderMutex;

    int width  = 0;
    int height = 0;

    // Dialog callback — called by the engine when it needs a file dialog.
    EngineDialogRequestCallback dialogCb   = nullptr;
    void*                       dialogData = nullptr;

    // Maps in-flight request_id → isSave so deliver can route correctly.
    std::unordered_map<int, bool> pendingDialogs;
    std::mutex dialogMapMutex;
};

extern "C" {

EngineHandle engine_create(const EngineInitParams* params) {
    if (!params) return nullptr;

    if (params->log_callback)
        AnimationAPP::setLogCallback(params->log_callback);

    AnimationAPP::Utilities::setBasePaths(
        params->assets_path ? params->assets_path : "assets/",
        params->docs_path   ? params->docs_path   : "");

    auto* core = new EngineCore_();
    core->width  = params->viewport_width;
    core->height = params->viewport_height;

    core->renderer = std::make_unique<AnimationAPP::Renderer>();

    // Wire renderer dialog requests → Flutter callback.
    core->renderer->setDialogCallback(
        [core](int requestId, bool isSave) {
            {
                std::lock_guard<std::mutex> lk(core->dialogMapMutex);
                core->pendingDialogs[requestId] = isSave;
            }
            if (core->dialogCb)
                core->dialogCb(core, requestId, isSave ? 1 : 0, core->dialogData);
        });

    if (!core->renderer->initialize(params->viewport_width, params->viewport_height)) {
        ENGINE_LOG_ERROR("engine_create: Renderer::initialize failed");
        delete core;
        return nullptr;
    }

    ENGINE_LOG("engine_create: OK (%dx%d)", params->viewport_width, params->viewport_height);
    return core;
}

void engine_destroy(EngineHandle handle) {
    if (!handle) return;
    handle->renderer->shutdown();
    delete handle;
}

void engine_resize(EngineHandle handle, int width, int height) {
    if (!handle || !handle->renderer) return;
    std::lock_guard<std::mutex> lock(handle->renderMutex);
    handle->width  = width;
    handle->height = height;
    handle->renderer->setViewport(0, 0, width, height);
}

void engine_render(EngineHandle handle, uint64_t /*frame_id*/) {
    if (!handle || !handle->renderer) return;
    std::lock_guard<std::mutex> lock(handle->renderMutex);
    handle->renderer->render();
}

void engine_read_pixels(EngineHandle handle, void* dst, int stride) {
    if (!handle || !handle->renderer || !dst) return;
    std::lock_guard<std::mutex> lock(handle->renderMutex);
    handle->renderer->readPixels(dst, stride);
}

void engine_post_pointer(EngineHandle handle, const EnginePointerEvent* event) {
    if (!handle || !handle->renderer || !event) return;
    std::lock_guard<std::mutex> lock(handle->renderMutex);
    handle->renderer->handlePointer(*event);
}

void engine_post_key(EngineHandle handle, const EngineKeyEvent* event) {
    // Phase 3 custom backend will wire key events into ImGui IO fully.
    (void)handle; (void)event;
}

void engine_set_brush_color(EngineHandle handle, float r, float g, float b, float a) {
    if (!handle || !handle->renderer) return;
    std::lock_guard<std::mutex> lock(handle->renderMutex);
    handle->renderer->setBrushColor(r, g, b, a);
}

void engine_save(EngineHandle handle, const char* path) {
    if (!handle || !handle->renderer || !path || !*path) return;
    std::lock_guard<std::mutex> lock(handle->renderMutex);
    handle->renderer->deliverDialogResult(/*isSave=*/true, path);
}

void engine_load(EngineHandle handle, const char* path) {
    if (!handle || !handle->renderer || !path || !*path) return;
    std::lock_guard<std::mutex> lock(handle->renderMutex);
    handle->renderer->deliverDialogResult(/*isSave=*/false, path);
}

void engine_set_log_callback(void (*callback)(int level, const char* msg)) {
    AnimationAPP::setLogCallback(callback);
}

void engine_set_paths(EngineHandle handle, const char* assets, const char* docs) {
    (void)handle;
    AnimationAPP::Utilities::setBasePaths(
        assets ? assets : "assets/",
        docs   ? docs   : "");
}

void engine_set_dialog_callback(EngineHandle handle, EngineDialogRequestCallback cb, void* user_data) {
    if (!handle) return;
    handle->dialogCb   = cb;
    handle->dialogData = user_data;
}

void engine_deliver_dialog_result(EngineHandle handle, int request_id, const char* path) {
    if (!handle || !handle->renderer) return;

    bool isSave = false;
    {
        std::lock_guard<std::mutex> lk(handle->dialogMapMutex);
        auto it = handle->pendingDialogs.find(request_id);
        if (it == handle->pendingDialogs.end()) return;
        isSave = it->second;
        handle->pendingDialogs.erase(it);
    }

    std::string pathStr = path ? path : "";
    if (!pathStr.empty()) {
        std::lock_guard<std::mutex> lock(handle->renderMutex);
        handle->renderer->deliverDialogResult(isSave, pathStr);
    }
}

} // extern "C"
