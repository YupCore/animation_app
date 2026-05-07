#include "engine_api.h"
#include "platform/log.h"
#include "utils/utilities.h"
#include "rendering/renderer.h"

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

enum class EngineCommandType {
    Resize,
    Pointer,
    Save,
    Load,
    BrushSettings
};

struct EngineCommand {
    EngineCommandType type;
    EnginePointerEvent pointer{};
    int width = 0;
    int height = 0;
    float color[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    std::string path;
};

} // namespace

struct EngineCore_ {
    std::unique_ptr<AnimationAPP::Renderer> renderer;

    int width  = 0;
    int height = 0;
    bool frameDirty = true;

    std::mutex commandMutex;
    std::vector<EngineCommand> pendingCommands;

    // Dialog callback — called by the engine when it needs a file dialog.
    EngineDialogRequestCallback dialogCb   = nullptr;
    void*                       dialogData = nullptr;

    // Maps in-flight request_id → isSave so deliver can route correctly.
    std::unordered_map<int, bool> pendingDialogs;
    std::mutex dialogMapMutex;
};

static void enqueueCommand(EngineCore_* core, EngineCommand command) {
    if (!core) return;
    std::lock_guard<std::mutex> lock(core->commandMutex);

    // Coalesce back-to-back state updates that do not need intermediate frames.
    if (!core->pendingCommands.empty()) {
        EngineCommand& last = core->pendingCommands.back();
        if (last.type == EngineCommandType::Resize && command.type == EngineCommandType::Resize) {
            last = std::move(command);
            core->frameDirty = true;
            return;
        }
        if (last.type == EngineCommandType::BrushSettings && command.type == EngineCommandType::BrushSettings) {
            last = std::move(command);
            core->frameDirty = true;
            return;
        }
    }

    core->pendingCommands.push_back(std::move(command));
    core->frameDirty = true;
}

static bool drainCommands(EngineCore_* core) {
    if (!core || !core->renderer) return false;

    std::vector<EngineCommand> commands;
    {
        std::lock_guard<std::mutex> lock(core->commandMutex);
        commands.swap(core->pendingCommands);
    }

    bool dirty = !commands.empty();
    for (const EngineCommand& command : commands) {
        switch (command.type) {
        case EngineCommandType::Resize:
            if (command.width > 0 && command.height > 0) {
                core->width = command.width;
                core->height = command.height;
                core->renderer->setViewport(0, 0, command.width, command.height);
            }
            break;
        case EngineCommandType::Pointer:
            core->renderer->handlePointer(command.pointer);
            break;
        case EngineCommandType::BrushSettings:
            core->renderer->setBrushSettings(
                command.color[0], command.color[1], command.color[2], command.color[3]);
            break;
        case EngineCommandType::Save:
            if (!command.path.empty())
                core->renderer->deliverDialogResult(/*isSave=*/true, command.path);
            break;
        case EngineCommandType::Load:
            if (!command.path.empty())
                core->renderer->deliverDialogResult(/*isSave=*/false, command.path);
            break;
        }
    }

    return dirty;
}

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
    EngineCommand command{};
    command.type = EngineCommandType::Resize;
    command.width = width;
    command.height = height;
    enqueueCommand(handle, std::move(command));
}

void engine_render(EngineHandle handle, uint64_t /*frame_id*/) {
    if (!handle || !handle->renderer) return;
    bool dirty = drainCommands(handle);
    {
        std::lock_guard<std::mutex> lock(handle->commandMutex);
        dirty = dirty || handle->frameDirty;
        handle->frameDirty = false;
    }
    if (!dirty && !handle->renderer->needsContinuousRendering()) return;
    handle->renderer->render();
}

void engine_read_pixels(EngineHandle handle, void* dst, int stride) {
    if (!handle || !handle->renderer || !dst) return;
    handle->renderer->readPixels(dst, stride);
}

EngineFrameInfo engine_render_frame(EngineHandle handle, uint64_t frame_id, void* dst, int stride) {
    (void)frame_id;
    EngineFrameInfo info{};
    if (!handle || !handle->renderer || !dst) return info;

    bool dirty = drainCommands(handle);
    {
        std::lock_guard<std::mutex> lock(handle->commandMutex);
        dirty = dirty || handle->frameDirty;
        handle->frameDirty = false;
    }

    const bool shouldRender = dirty || handle->renderer->needsContinuousRendering();
    info.width = handle->width;
    info.height = handle->height;
    if (!shouldRender) return info;

    handle->renderer->render();
    handle->renderer->readPixels(dst, stride);
    info.rendered = 1;
    info.width = handle->width;
    info.height = handle->height;
    return info;
}

void engine_post_pointer(EngineHandle handle, const EnginePointerEvent* event) {
    if (!handle || !handle->renderer || !event) return;
    EngineCommand command{};
    command.type = EngineCommandType::Pointer;
    command.pointer = *event;
    enqueueCommand(handle, std::move(command));
}

void engine_post_key(EngineHandle handle, const EngineKeyEvent* event) {
    // Phase 3 custom backend will wire key events into ImGui IO fully.
    (void)handle; (void)event;
}

void engine_set_brush_color(EngineHandle handle, float r, float g, float b, float a) {
    if (!handle || !handle->renderer) return;
    EngineCommand command{};
    command.type = EngineCommandType::BrushColor;
    command.color[0] = r;
    command.color[1] = g;
    command.color[2] = b;
    command.color[3] = a;
    enqueueCommand(handle, std::move(command));
}

void engine_save(EngineHandle handle, const char* path) {
    if (!handle || !handle->renderer || !path || !*path) return;
    EngineCommand command{};
    command.type = EngineCommandType::Save;
    command.path = path;
    enqueueCommand(handle, std::move(command));
}

void engine_load(EngineHandle handle, const char* path) {
    if (!handle || !handle->renderer || !path || !*path) return;
    EngineCommand command{};
    command.type = EngineCommandType::Load;
    command.path = path;
    enqueueCommand(handle, std::move(command));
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
        EngineCommand command{};
        command.type = isSave ? EngineCommandType::Save : EngineCommandType::Load;
        command.path = std::move(pathStr);
        enqueueCommand(handle, std::move(command));
    }
}

} // extern "C"
