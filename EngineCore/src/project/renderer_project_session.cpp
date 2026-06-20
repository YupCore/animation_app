#include "project/renderer_project_session.h"

#include "common/utilities.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>

namespace AnimationAPP
{

namespace {

std::string normalize_path(std::filesystem::path path) {
    std::string normalized = path.string();
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    return normalized;
}

std::string make_payload_session_identity() {
    static std::atomic<std::uint64_t> counter{1u};
    const auto now_ns = static_cast<std::uint64_t>(
        std::chrono::system_clock::now().time_since_epoch().count());
    return std::to_string(now_ns) + "_" + std::to_string(counter.fetch_add(1u));
}

std::string payload_sessions_root_path() {
    std::string root = Utilities::getPrefDir("sessions/");
    if (!root.empty()) {
        return root;
    }
    return normalize_path(
        std::filesystem::path(Utilities::getTempPath()) /
        "AnimationAPP" /
        "sessions");
}

} // namespace

RendererProjectSession::~RendererProjectSession()
{
    shutdown();
}

bool RendererProjectSession::prepareFreshPayloadSessionStore(
    RasterPayloadStore* out_store,
    std::string* out_session_identity) const
{
    if (!out_store || !out_session_identity) {
        return false;
    }

    const std::string session_identity = make_payload_session_identity();
    const std::filesystem::path root_path =
        std::filesystem::path(payload_sessions_root_path()) /
        ("session_" + session_identity) /
        "payloads";

    RasterPayloadStore store(normalize_path(root_path));
    if (!store.ensureRootExists()) {
        return false;
    }

    *out_store = std::move(store);
    *out_session_identity = session_identity;
    return true;
}

bool RendererProjectSession::ensurePayloadSessionStore()
{
    if (!m_payloadSessionIdentity.empty() &&
        !m_payloadSessionStore.rootPath().empty() &&
        m_payloadSessionStore.ensureRootExists()) {
        return true;
    }

    RasterPayloadStore new_store;
    std::string new_identity;
    if (!prepareFreshPayloadSessionStore(&new_store, &new_identity)) {
        return false;
    }

    m_payloadSessionStore = std::move(new_store);
    m_payloadSessionIdentity = std::move(new_identity);
    return true;
}

void RendererProjectSession::clearPayloadSessionStore()
{
    (void)m_payloadSessionStore.clear();
    m_payloadSessionStore.setRootPath({});
    m_payloadSessionIdentity.clear();
}

bool RendererProjectSession::syncRuntimePayloadToSessionStore(
    DrawingId drawing_id,
    std::uint32_t width,
    std::uint32_t height) {
    if (!m_hasActiveProject ||
        drawing_id == kInvalidDrawingId ||
        width == 0u ||
        height == 0u ||
        !ensurePayloadSessionStore() ||
        !m_rasterLayerRuntimes.ensurePayloadRuntime(drawing_id, width, height)) {
        return false;
    }

    RasterLayerRuntimeState* runtime =
        m_rasterLayerRuntimes.findByDrawingId(drawing_id);
    if (!runtime) {
        return false;
    }

    LinearRgba16Image image;
    image.width = static_cast<int>(width);
    image.height = static_cast<int>(height);
    return export_raster_runtime_linear_rgba16f(*runtime, &image.pixels) &&
        m_payloadSessionStore.writePayload(drawing_id, image);
}

bool RendererProjectSession::deleteRuntimePayloadFromSessionStore(
    DrawingId drawing_id) {
    return drawing_id != kInvalidDrawingId &&
        ensurePayloadSessionStore() &&
        m_payloadSessionStore.deletePayload(drawing_id);
}

void RendererProjectSession::shutdown()
{
    m_undoEntries.clear();
    clearPayloadSessionStore();
    m_rasterLayerRuntimes.shutdown();
    m_projectDocument = ProjectDocument{};
    m_hasActiveProject = false;
}

} // namespace AnimationAPP
