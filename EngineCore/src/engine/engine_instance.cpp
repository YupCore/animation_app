#include "engine/engine_instance.h"

#include "engine_api.h"
#include "platform/log.h"
#include "rendering/renderer.h"
#include "utils/utilities.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace AnimationAPP {

namespace {

struct MediaExportCapabilityPreset {
    std::uint32_t container = 0u;
    std::uint32_t codec = 0u;
    const char* hardware_encoder_id = nullptr;
    const char* hardware_encoder_name = nullptr;
    const char* software_encoder_id = nullptr;
    const char* software_encoder_name = nullptr;
};

constexpr std::array<MediaExportCapabilityPreset, 5> kMediaExportCapabilityPresets{{
    {
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_MP4),
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_H264),
        "h264_nvenc",
        "NVIDIA H.264",
        "libx264",
        "libx264",
    },
    {
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_MP4),
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_AV1),
        "av1_nvenc",
        "NVIDIA AV1",
        "libsvtav1",
        "SVT-AV1",
    },
    {
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_WEBM),
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_VP8),
        nullptr,
        nullptr,
        "libvpx",
        "libvpx",
    },
    {
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_WEBM),
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_VP9),
        "vp9_qsv",
        "Intel VP9",
        "libvpx-vp9",
        "libvpx-vp9",
    },
    {
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_WEBM),
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_AV1),
        "av1_qsv",
        "Intel AV1",
        "libaom-av1",
        "libaom-av1",
    },
}};

template <std::size_t N>
void CopyExportText(char (&destination)[N], const std::string& source)
{
    static_assert(N > 0u, "Export text buffer must be non-empty");
    std::memset(destination, 0, sizeof(destination));
    if (source.empty()) {
        return;
    }
    const std::size_t copy_count = (std::min)(source.size(), N - 1u);
    std::memcpy(destination, source.data(), copy_count);
    destination[copy_count] = '\0';
}

template <std::size_t N>
void CopyExportText(char (&destination)[N], const char* source)
{
    CopyExportText(destination, source ? std::string(source) : std::string());
}

const MediaExportCapabilityPreset* FindMediaExportCapabilityPreset(
    std::uint32_t container,
    std::uint32_t codec)
{
    for (const MediaExportCapabilityPreset& preset : kMediaExportCapabilityPresets) {
        if (preset.container == container && preset.codec == codec) {
            return &preset;
        }
    }
    return nullptr;
}

} // namespace

std::unique_ptr<EngineInstance> EngineInstance::create(const EngineInitParams* params)
{
    if (!params) {
        return nullptr;
    }

    if (params->log_callback) {
        setLogCallback(params->log_callback);
    }

    Utilities::setBasePaths(
        params->assets_path ? params->assets_path : "assets/",
        params->docs_path ? params->docs_path : "");

    auto instance = std::make_unique<EngineInstance>();
    if (!instance->m_renderer->initEngine(params)) {
        return nullptr;
    }
    return instance;
}

EngineInstance::EngineInstance()
    : m_renderer(std::make_unique<Renderer>(m_projectSession))
{
}

EngineInstance::~EngineInstance()
{
    shutdown();
}

bool EngineInstance::initEngine(const EngineInitParams* params)
{
    if (params) {
        if (params->log_callback) {
            setLogCallback(params->log_callback);
        }
        Utilities::setBasePaths(
            params->assets_path ? params->assets_path : "assets/",
            params->docs_path ? params->docs_path : "");
    }
    if (!m_renderer) {
        m_renderer = std::make_unique<Renderer>(m_projectSession);
    }
    return m_renderer->initEngine(params);
}

void EngineInstance::shutdown()
{
    if (m_renderer) {
        m_renderer->shutdown();
        m_renderer.reset();
    }
    m_projectSession = RendererProjectSession{};
    {
        std::lock_guard<std::mutex> lock(m_media_export_mutex);
        m_media_export_state = MediaExportSessionState{};
    }
}

Renderer& EngineInstance::renderer()
{
    return *m_renderer;
}

const Renderer& EngineInstance::renderer() const
{
    return *m_renderer;
}

void EngineInstance::setViewport(int x, int y, int width, int height)
{
    m_renderer->setViewport(x, y, width, height);
}

bool EngineInstance::setViewportCameraContext(const EngineViewportCameraContext& context)
{
    return m_renderer->setViewportCameraContext(context);
}

bool EngineInstance::panViewportByOutput(double output_dx, double output_dy)
{
    return m_renderer->panViewportByOutput(output_dx, output_dy);
}

bool EngineInstance::zoomViewportAtOutput(
    double anchor_output_x,
    double anchor_output_y,
    double zoom_factor)
{
    return m_renderer->zoomViewportAtOutput(
        anchor_output_x,
        anchor_output_y,
        zoom_factor);
}

bool EngineInstance::resetViewportCamera()
{
    return m_renderer->resetViewportCamera();
}

bool EngineInstance::setViewportActualSize()
{
    return m_renderer->setViewportActualSize();
}

bool EngineInstance::setViewportSamplingMode(ViewportSamplingMode mode)
{
    return m_renderer->setViewportSamplingMode(mode);
}

void EngineInstance::setTransparencyBackground(
    TransparencyBackgroundMode mode,
    float r,
    float g,
    float b)
{
    m_renderer->setTransparencyBackground(mode, r, g, b);
}

bool EngineInstance::setTransformOverlaySettings(
    const EngineTransformOverlaySettings& settings)
{
    return m_renderer->setTransformOverlaySettings(settings);
}

bool EngineInstance::getViewportCameraSnapshot(
    EngineViewportCameraSnapshot* out_snapshot) const
{
    return m_renderer->getViewportCameraSnapshot(out_snapshot);
}

bool EngineInstance::readPixels(void* dst, int stride)
{
    return m_renderer->readPixels(dst, stride);
}

bool EngineInstance::readPixels(
    void* dst,
    int stride,
    const ReadbackPboMetadata& queued_metadata,
    ReadbackPboMetadata* out_published_metadata,
    bool allow_frame_drop)
{
    return m_renderer->readPixels(
        dst,
        stride,
        queued_metadata,
        out_published_metadata,
        allow_frame_drop);
}

bool EngineInstance::presentOutputToCurrentSurface(
    int surface_width,
    int surface_height)
{
    return m_renderer->presentOutputToCurrentSurface(
        surface_width,
        surface_height);
}

void EngineInstance::setPreviewFrameDropPolicy(bool allow_frame_drop)
{
    m_renderer->setPreviewFrameDropPolicy(allow_frame_drop);
}

void EngineInstance::setPreviewPlaybackActive(bool active)
{
    m_renderer->setPreviewPlaybackActive(active);
}

int EngineInstance::viewportWidth() const
{
    return m_renderer->getViewportWidth();
}

int EngineInstance::viewportHeight() const
{
    return m_renderer->getViewportHeight();
}

std::uint32_t EngineInstance::activeCompositionId() const
{
    return m_renderer->activeCompositionId();
}

std::int64_t EngineInstance::activeFrameIndex() const
{
    return m_renderer->activeFrameIndex();
}

bool EngineInstance::activeCompositionTiming(
    EngineCompositionTiming* out_timing) const
{
    return m_renderer->activeCompositionTiming(out_timing);
}

bool EngineInstance::hasPendingPresentationReadback() const
{
    return m_renderer->hasPendingPresentationReadback();
}

bool EngineInstance::hasActiveProject() const
{
    return m_renderer->hasActiveProject();
}

bool EngineInstance::needsContinuousRendering() const
{
    return m_renderer->needsContinuousRendering();
}

RenderFrameResult EngineInstance::renderFrame(bool force_present)
{
    return m_renderer->renderFrame(force_present);
}

void EngineInstance::requestCompositionRender()
{
    m_renderer->requestCompositionRender();
}

void EngineInstance::requestOverlayRender()
{
    m_renderer->requestOverlayRender();
}

bool EngineInstance::renderRasterPayloadThumbnailRgba8(
    const EngineRasterPayloadThumbnailRequest& request,
    std::uint8_t* out_pixels,
    std::size_t out_pixel_bytes,
    EngineRasterPayloadThumbnailResult* out_result)
{
    return m_renderer->renderRasterPayloadThumbnailRgba8(
        request,
        out_pixels,
        out_pixel_bytes,
        out_result);
}

bool EngineInstance::getMediaExportCapabilities(
    EngineMediaExportCapabilities* out_capabilities,
    EngineMediaExportCapability* out_entries,
    std::uint32_t entry_capacity) const
{
    if (!out_capabilities) {
        return false;
    }

    *out_capabilities = engine_media_export_capabilities_defaults_v1();
    out_capabilities->capability_count =
        static_cast<std::uint32_t>(kMediaExportCapabilityPresets.size());
    if (!out_entries) {
        return entry_capacity == 0u;
    }
    if (entry_capacity < out_capabilities->capability_count) {
        return false;
    }

    for (std::uint32_t index = 0u; index < out_capabilities->capability_count; ++index) {
        const MediaExportCapabilityPreset& preset = kMediaExportCapabilityPresets[index];
        EngineMediaExportCapability capability =
            engine_media_export_capability_defaults_v1();
        capability.container = preset.container;
        capability.codec = preset.codec;
        capability.has_hardware_encoder =
            preset.hardware_encoder_id != nullptr ? 1u : 0u;
        capability.has_software_encoder =
            preset.software_encoder_id != nullptr ? 1u : 0u;
        if (preset.hardware_encoder_id) {
            CopyExportText(
                capability.hardware_encoder_id,
                preset.hardware_encoder_id);
            CopyExportText(
                capability.hardware_encoder_name,
                preset.hardware_encoder_name);
        }
        if (preset.software_encoder_id) {
            CopyExportText(
                capability.software_encoder_id,
                preset.software_encoder_id);
            CopyExportText(
                capability.software_encoder_name,
                preset.software_encoder_name);
        }
        out_entries[index] = capability;
    }
    return true;
}

bool EngineInstance::startMediaExport(
    const EngineMediaExportRequest& request,
    std::string* out_error)
{
    {
        std::lock_guard<std::mutex> lock(m_media_export_mutex);
        if (m_media_export_state.active) {
            if (out_error) {
                *out_error = "media export already active";
            }
            return false;
        }
    }

    const MediaExportCapabilityPreset* preset =
        FindMediaExportCapabilityPreset(request.container, request.codec);
    if (!preset) {
        if (out_error) {
            *out_error = "unsupported media export container/codec pair";
        }
        return false;
    }

    std::string resolved_encoder_id;
    std::string resolved_encoder_name;
    switch (static_cast<EngineMediaExportEncoderMode>(request.encoder_mode)) {
        case ENGINE_MEDIA_EXPORT_ENCODER_MODE_AUTO:
            if (preset->hardware_encoder_id) {
                resolved_encoder_id = preset->hardware_encoder_id;
                resolved_encoder_name = preset->hardware_encoder_name;
            } else if (preset->software_encoder_id) {
                resolved_encoder_id = preset->software_encoder_id;
                resolved_encoder_name = preset->software_encoder_name;
            }
            break;
        case ENGINE_MEDIA_EXPORT_ENCODER_MODE_HARDWARE:
            if (preset->hardware_encoder_id) {
                resolved_encoder_id = preset->hardware_encoder_id;
                resolved_encoder_name = preset->hardware_encoder_name;
            }
            break;
        case ENGINE_MEDIA_EXPORT_ENCODER_MODE_SOFTWARE:
            if (preset->software_encoder_id) {
                resolved_encoder_id = preset->software_encoder_id;
                resolved_encoder_name = preset->software_encoder_name;
            }
            break;
        default:
            break;
    }

    if (resolved_encoder_id.empty()) {
        if (out_error) {
            *out_error = "requested encoder mode is unavailable for export";
        }
        return false;
    }

    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    if (!getProjectSnapshot(&snapshot, nullptr, 0u)) {
        if (out_error) {
            *out_error = "failed to query project snapshot for media export";
        }
        return false;
    }
    if (snapshot.composition_count == 0u) {
        if (out_error) {
            *out_error = "media export requires an active project composition";
        }
        return false;
    }

    std::vector<EngineCompositionSummary> compositions(snapshot.composition_count);
    if (!getProjectSnapshot(
            &snapshot,
            compositions.data(),
            static_cast<std::uint32_t>(compositions.size()))) {
        if (out_error) {
            *out_error = "failed to read compositions for media export";
        }
        return false;
    }

    const EngineCompositionSummary* selected_composition = nullptr;
    for (const EngineCompositionSummary& composition : compositions) {
        if (composition.composition_id == request.composition_id) {
            selected_composition = &composition;
            break;
        }
    }
    if (!selected_composition) {
        if (out_error) {
            *out_error = "media export composition was not found";
        }
        return false;
    }

    MediaExportSessionState next_state;
    next_state.active = true;
    next_state.state = static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_ACTIVE);
    next_state.composition_id = request.composition_id;
    next_state.total_frames =
        static_cast<std::int64_t>(selected_composition->duration_frames);
    next_state.completed_frames = 0;
    next_state.output_path = request.output_path ? request.output_path : "";
    next_state.resolved_encoder_id = resolved_encoder_id;
    next_state.resolved_encoder_name = resolved_encoder_name;
    next_state.error_text.clear();

    {
        std::lock_guard<std::mutex> lock(m_media_export_mutex);
        if (m_media_export_state.active) {
            if (out_error) {
                *out_error = "media export already active";
            }
            return false;
        }
        m_media_export_state = std::move(next_state);
    }
    return true;
}

bool EngineInstance::pollMediaExport(EngineMediaExportProgress* out_progress) const
{
    if (!out_progress) {
        return false;
    }

    EngineMediaExportProgress progress = engine_media_export_progress_defaults_v1();
    {
        std::lock_guard<std::mutex> lock(m_media_export_mutex);
        progress.state = m_media_export_state.state;
        progress.composition_id = m_media_export_state.composition_id;
        progress.total_frames = m_media_export_state.total_frames;
        progress.completed_frames = m_media_export_state.completed_frames;
        CopyExportText(progress.output_path, m_media_export_state.output_path);
        CopyExportText(
            progress.resolved_encoder_id,
            m_media_export_state.resolved_encoder_id);
        CopyExportText(
            progress.resolved_encoder_name,
            m_media_export_state.resolved_encoder_name);
        CopyExportText(progress.error_text, m_media_export_state.error_text);
    }
    *out_progress = progress;
    return true;
}

bool EngineInstance::isMediaExportActive() const
{
    std::lock_guard<std::mutex> lock(m_media_export_mutex);
    return m_media_export_state.active;
}

bool EngineInstance::handlePointer(const EnginePointerEvent& event)
{
    return m_renderer->handlePointer(event);
}

PaintLayerRuntime* EngineInstance::getActivePaintLayerRuntime()
{
    return m_renderer->getActivePaintLayerRuntime();
}

bool EngineInstance::createProject(const CompositionCreateParams& settings)
{
    return m_projectSession.createProject(*m_renderer, settings);
}

bool EngineInstance::getProjectSnapshot(
    EngineProjectSnapshot* out_snapshot,
    EngineCompositionSummary* out_compositions,
    std::uint32_t composition_capacity) const
{
    return m_projectSession.getProjectSnapshot(
        out_snapshot,
        out_compositions,
        composition_capacity);
}

bool EngineInstance::saveProjectToFile(const std::string& path)
{
    return m_projectSession.saveProjectToFile(path);
}

bool EngineInstance::loadProjectFromFile(const std::string& path)
{
    return m_projectSession.loadProjectFromFile(*m_renderer, path);
}

bool EngineInstance::importImageToActiveRasterLayer(
    const char* path,
    bool fit_to_layer_bounds)
{
    return m_projectSession.importImageToActiveRasterLayer(
        *m_renderer,
        path,
        fit_to_layer_bounds);
}

bool EngineInstance::createComposition(
    const CompositionCreateParams& params,
    std::uint32_t* out_composition_id)
{
    return m_projectSession.createComposition(
        *m_renderer,
        params,
        out_composition_id);
}

bool EngineInstance::updateCompositionSettings(
    std::uint32_t composition_id,
    const CompositionCreateParams& settings)
{
    return m_projectSession.updateCompositionSettings(
        *m_renderer,
        composition_id,
        settings);
}

bool EngineInstance::renameComposition(
    std::uint32_t composition_id,
    const std::string& name)
{
    return m_projectSession.renameComposition(composition_id, name);
}

bool EngineInstance::deleteComposition(std::uint32_t composition_id)
{
    return m_projectSession.deleteComposition(*m_renderer, composition_id);
}

bool EngineInstance::setDefaultComposition(std::uint32_t composition_id)
{
    return m_projectSession.setDefaultComposition(*m_renderer, composition_id);
}

bool EngineInstance::createRasterLayer(
    std::uint32_t composition_id,
    ExposureCreationMode creation_mode,
    std::uint32_t label_slot,
    std::uint32_t* out_layer_id)
{
    return m_projectSession.createRasterLayer(
        *m_renderer,
        composition_id,
        creation_mode,
        label_slot,
        out_layer_id);
}

bool EngineInstance::createCompositionLayer(
    std::uint32_t parent_composition_id,
    std::uint32_t source_composition_id,
    std::uint32_t label_slot,
    std::uint32_t* out_layer_id)
{
    return m_projectSession.createCompositionLayer(
        *m_renderer,
        parent_composition_id,
        source_composition_id,
        label_slot,
        out_layer_id);
}

bool EngineInstance::importMediaFile(
    std::uint32_t composition_id,
    const std::string& path,
    ImportedMediaSource* out_source)
{
    return m_projectSession.importMediaFile(
        composition_id,
        path,
        out_source);
}

bool EngineInstance::importMediaFolder(
    std::uint32_t composition_id,
    const std::string& folder_path,
    std::vector<ImportedMediaSource>* out_sources)
{
    return m_projectSession.importMediaFolder(
        composition_id,
        folder_path,
        out_sources);
}

bool EngineInstance::getImportedMediaSources(
    std::vector<ImportedMediaSource>* out_sources) const
{
    return m_projectSession.getImportedMediaSources(out_sources);
}

bool EngineInstance::getMissingMediaLayers(
    std::vector<MissingMediaLayerSummary>* out_layers) const
{
    return m_projectSession.getMissingMediaLayers(out_layers);
}

bool EngineInstance::createMediaLayer(
    std::uint32_t composition_id,
    const ImportedMediaSource& source,
    FrameIndex start_frame,
    std::uint32_t layer_duration_frames,
    std::uint32_t label_slot,
    const std::string& name,
    std::uint32_t* out_layer_id)
{
    return m_projectSession.createMediaLayer(
        *m_renderer,
        composition_id,
        source,
        start_frame,
        layer_duration_frames,
        label_slot,
        name,
        out_layer_id);
}

bool EngineInstance::precomposeLayers(
    std::uint32_t parent_composition_id,
    const std::uint32_t* layer_ids,
    std::size_t layer_count,
    const std::string& name,
    std::uint32_t label_slot,
    std::uint32_t* out_composition_id,
    std::uint32_t* out_layer_id)
{
    return m_projectSession.precomposeLayers(
        *m_renderer,
        parent_composition_id,
        layer_ids,
        layer_count,
        name,
        label_slot,
        out_composition_id,
        out_layer_id);
}

bool EngineInstance::setActiveComposition(std::uint32_t composition_id)
{
    return m_projectSession.setActiveComposition(*m_renderer, composition_id);
}

bool EngineInstance::setActiveLayer(
    std::uint32_t composition_id,
    std::uint32_t layer_id)
{
    return m_projectSession.setActiveLayer(
        *m_renderer,
        composition_id,
        layer_id);
}

bool EngineInstance::setActiveFrame(
    std::uint32_t composition_id,
    FrameTime frame)
{
    return m_projectSession.setActiveFrame(
        *m_renderer,
        composition_id,
        frame);
}

bool EngineInstance::getCompositionLayers(
    std::uint32_t composition_id,
    EngineCompositionLayerList* out_list,
    EngineLayerSummary* out_layers,
    std::uint32_t layer_capacity) const
{
    return m_projectSession.getCompositionLayers(
        composition_id,
        out_list,
        out_layers,
        layer_capacity);
}

bool EngineInstance::getLayerEffectStack(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    EngineLayerEffectList* out_list,
    EngineLayerEffectSummary* out_effects,
    std::uint32_t effect_capacity) const
{
    return m_projectSession.getLayerEffectStack(
        composition_id,
        layer_id,
        out_list,
        out_effects,
        effect_capacity);
}

bool EngineInstance::getCompositionTimeline(
    std::uint32_t composition_id,
    EngineCompositionTimeline* out_timeline,
    EngineRasterLayerTimeline* out_layers,
    std::uint32_t layer_capacity,
    EngineExposureSpanSummary* out_exposures,
    std::uint32_t exposure_capacity,
    EngineAnimatedPropertyGroup* out_property_groups,
    std::uint32_t property_group_capacity,
    EngineAnimatedPropertyChannel* out_property_channels,
    std::uint32_t property_channel_capacity,
    EngineAnimationKeyframeSummary* out_keyframes,
    std::uint32_t keyframe_capacity) const
{
    return m_projectSession.getCompositionTimeline(
        composition_id,
        out_timeline,
        out_layers,
        layer_capacity,
        out_exposures,
        exposure_capacity,
        out_property_groups,
        property_group_capacity,
        out_property_channels,
        property_channel_capacity,
        out_keyframes,
        keyframe_capacity);
}

bool EngineInstance::renameLayer(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    const std::string& name)
{
    return m_projectSession.renameLayer(composition_id, layer_id, name);
}

bool EngineInstance::setLayerLabelSlot(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t label_slot)
{
    return m_projectSession.setLayerLabelSlot(
        composition_id,
        layer_id,
        label_slot);
}

bool EngineInstance::setLayerVisible(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    bool visible)
{
    return m_projectSession.setLayerVisible(
        *m_renderer,
        composition_id,
        layer_id,
        visible);
}

bool EngineInstance::setLayerFrameRange(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameRange frame_range)
{
    return m_projectSession.setLayerFrameRange(
        *m_renderer,
        composition_id,
        layer_id,
        frame_range);
}

bool EngineInstance::setLayerProperties(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    const LayerTransform& transform,
    float opacity)
{
    return m_projectSession.setLayerProperties(
        *m_renderer,
        composition_id,
        layer_id,
        transform,
        opacity);
}

bool EngineInstance::togglePropertyAnimation(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    PropertyDomain domain,
    std::uint32_t slot_index,
    std::uint32_t component_index)
{
    return m_projectSession.togglePropertyAnimation(
        *m_renderer,
        composition_id,
        layer_id,
        domain,
        slot_index,
        component_index);
}

bool EngineInstance::setPropertyKeyframe(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    PropertyDomain domain,
    std::uint32_t slot_index,
    std::uint32_t component_index,
    FrameTime frame,
    float value)
{
    return m_projectSession.setPropertyKeyframe(
        *m_renderer,
        composition_id,
        layer_id,
        domain,
        slot_index,
        component_index,
        frame,
        value);
}

bool EngineInstance::deletePropertyKeyframes(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    PropertyDomain domain,
    std::uint32_t slot_index,
    std::uint32_t component_index,
    const FrameTime* frames,
    std::size_t frame_count)
{
    return m_projectSession.deletePropertyKeyframes(
        *m_renderer,
        composition_id,
        layer_id,
        domain,
        slot_index,
        component_index,
        frames,
        frame_count);
}

bool EngineInstance::movePropertyKeyframes(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    PropertyDomain domain,
    std::uint32_t slot_index,
    std::uint32_t component_index,
    const FrameTime* frames,
    std::size_t frame_count,
    FrameTime frame_delta)
{
    return m_projectSession.movePropertyKeyframes(
        *m_renderer,
        composition_id,
        layer_id,
        domain,
        slot_index,
        component_index,
        frames,
        frame_count,
        frame_delta);
}

bool EngineInstance::setPropertyKeyframeInterpolation(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    PropertyDomain domain,
    std::uint32_t slot_index,
    std::uint32_t component_index,
    const FrameTime* frames,
    std::size_t frame_count,
    AnimationInterpolationMode interpolation)
{
    return m_projectSession.setPropertyKeyframeInterpolation(
        *m_renderer,
        composition_id,
        layer_id,
        domain,
        slot_index,
        component_index,
        frames,
        frame_count,
        interpolation);
}

bool EngineInstance::setPropertyKeyframeTangents(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    PropertyDomain domain,
    std::uint32_t slot_index,
    std::uint32_t component_index,
    const FrameTime* frames,
    std::size_t frame_count,
    AnimationTangentMode in_tangent_mode,
    AnimationTangentMode out_tangent_mode,
    float in_tangent_slope,
    float out_tangent_slope)
{
    return m_projectSession.setPropertyKeyframeTangents(
        *m_renderer,
        composition_id,
        layer_id,
        domain,
        slot_index,
        component_index,
        frames,
        frame_count,
        in_tangent_mode,
        out_tangent_mode,
        in_tangent_slope,
        out_tangent_slope);
}

bool EngineInstance::addLayerEffect(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    const Effect& effect,
    std::uint32_t* out_effect_index)
{
    return m_projectSession.addLayerEffect(
        *m_renderer,
        composition_id,
        layer_id,
        effect,
        out_effect_index);
}

bool EngineInstance::updateLayerEffect(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t effect_index,
    const Effect& effect)
{
    return m_projectSession.updateLayerEffect(
        *m_renderer,
        composition_id,
        layer_id,
        effect_index,
        effect);
}

bool EngineInstance::removeLayerEffect(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t effect_index)
{
    return m_projectSession.removeLayerEffect(
        *m_renderer,
        composition_id,
        layer_id,
        effect_index);
}

bool EngineInstance::setLayerEffectEnabled(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t effect_index,
    bool enabled)
{
    return m_projectSession.setLayerEffectEnabled(
        *m_renderer,
        composition_id,
        layer_id,
        effect_index,
        enabled);
}

bool EngineInstance::deleteLayer(
    std::uint32_t composition_id,
    std::uint32_t layer_id)
{
    return m_projectSession.deleteLayer(
        *m_renderer,
        composition_id,
        layer_id);
}

bool EngineInstance::deleteLayerForUndo(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::vector<std::uint8_t>* out_snapshot)
{
    return m_projectSession.deleteLayerForUndo(
        *m_renderer,
        composition_id,
        layer_id,
        out_snapshot);
}

bool EngineInstance::deleteCompositionForUndo(
    std::uint32_t composition_id,
    std::vector<std::uint8_t>* out_snapshot)
{
    return m_projectSession.deleteCompositionForUndo(
        *m_renderer,
        composition_id,
        out_snapshot);
}

bool EngineInstance::consumeBrushStrokeUndoSnapshot(
    std::vector<std::uint8_t>* out_snapshot)
{
    return m_projectSession.consumeBrushStrokeUndoSnapshot(out_snapshot);
}

bool EngineInstance::undoBrushStroke(const std::vector<std::uint8_t>& snapshot)
{
    return m_projectSession.undoBrushStroke(*m_renderer, snapshot);
}

bool EngineInstance::redoBrushStroke(const std::vector<std::uint8_t>& snapshot)
{
    return m_projectSession.redoBrushStroke(*m_renderer, snapshot);
}

bool EngineInstance::releaseBrushStrokeUndoSnapshot(
    const std::vector<std::uint8_t>& snapshot)
{
    return m_projectSession.releaseBrushStrokeUndoSnapshot(snapshot);
}

bool EngineInstance::applyNativeUndoToken(
    const std::vector<std::uint8_t>& token_payload,
    bool restore_before_state)
{
    return m_projectSession.applyNativeUndoToken(
        *m_renderer,
        token_payload,
        restore_before_state);
}

bool EngineInstance::releaseNativeUndoToken(
    const std::vector<std::uint8_t>& token_payload)
{
    return m_projectSession.releaseNativeUndoToken(token_payload);
}

bool EngineInstance::moveLayer(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t before_layer_id)
{
    return m_projectSession.moveLayer(
        *m_renderer,
        composition_id,
        layer_id,
        before_layer_id);
}

bool EngineInstance::createBlankFrame(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame)
{
    return m_projectSession.createBlankFrame(
        *m_renderer,
        composition_id,
        layer_id,
        frame);
}

bool EngineInstance::createBlankFrameForUndo(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame,
    std::vector<std::uint8_t>* out_snapshot_pair)
{
    return m_projectSession.createBlankFrameForUndo(
        *m_renderer,
        composition_id,
        layer_id,
        frame,
        out_snapshot_pair);
}

bool EngineInstance::insertHoldFrameForUndo(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame,
    std::vector<std::uint8_t>* out_token)
{
    return m_projectSession.insertHoldFrameForUndo(
        *m_renderer,
        composition_id,
        layer_id,
        frame,
        out_token);
}

bool EngineInstance::clearExposureForUndo(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame,
    std::vector<std::uint8_t>* out_token)
{
    return m_projectSession.clearExposureForUndo(
        *m_renderer,
        composition_id,
        layer_id,
        frame,
        out_token);
}

bool EngineInstance::setRasterExposureFrameRangeForUndo(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameIndex original_start,
    FrameRange frame_range,
    std::vector<std::uint8_t>* out_token)
{
    return m_projectSession.setRasterExposureFrameRangeForUndo(
        *m_renderer,
        composition_id,
        layer_id,
        original_start,
        frame_range,
        out_token);
}

bool EngineInstance::batchEditRasterExposuresForUndo(
    std::uint32_t composition_id,
    RasterCelEditOperation operation,
    const RasterCelEditSpan* spans,
    std::size_t span_count,
    std::vector<std::uint8_t>* out_token)
{
    return m_projectSession.batchEditRasterExposuresForUndo(
        *m_renderer,
        composition_id,
        operation,
        spans,
        span_count,
        out_token);
}

bool EngineInstance::duplicateDrawing(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame)
{
    return m_projectSession.duplicateDrawing(
        *m_renderer,
        composition_id,
        layer_id,
        frame);
}

bool EngineInstance::duplicateDrawingForUndo(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame,
    std::vector<std::uint8_t>* out_snapshot_pair)
{
    return m_projectSession.duplicateDrawingForUndo(
        *m_renderer,
        composition_id,
        layer_id,
        frame,
        out_snapshot_pair);
}

bool EngineInstance::createFrameReference(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame,
    DrawingId drawing_id)
{
    return m_projectSession.createFrameReference(
        *m_renderer,
        composition_id,
        layer_id,
        frame,
        drawing_id);
}

bool EngineInstance::insertHoldFrame(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame)
{
    return m_projectSession.insertHoldFrame(
        *m_renderer,
        composition_id,
        layer_id,
        frame);
}

bool EngineInstance::clearExposure(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame)
{
    return m_projectSession.clearExposure(
        *m_renderer,
        composition_id,
        layer_id,
        frame);
}

bool EngineInstance::setRasterExposureFrameRange(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameIndex original_start,
    FrameRange frame_range)
{
    return m_projectSession.setRasterExposureFrameRange(
        *m_renderer,
        composition_id,
        layer_id,
        original_start,
        frame_range);
}

bool EngineInstance::batchEditRasterExposures(
    std::uint32_t composition_id,
    RasterCelEditOperation operation,
    const RasterCelEditSpan* spans,
    std::size_t span_count)
{
    return m_projectSession.batchEditRasterExposures(
        *m_renderer,
        composition_id,
        operation,
        spans,
        span_count);
}

bool EngineInstance::getRasterPayloadLibrary(
    std::vector<RasterPayloadDescriptor>* out_payloads) const
{
    return m_projectSession.getRasterPayloadLibrary(out_payloads);
}

bool EngineInstance::deleteRasterPayloadReferences(DrawingId drawing_id)
{
    return m_projectSession.deleteRasterPayloadReferences(
        *m_renderer,
        drawing_id);
}

bool EngineInstance::deleteUnusedRasterPayloads()
{
    return m_projectSession.deleteUnusedRasterPayloads(*m_renderer);
}

bool EngineInstance::setOnionSkinSettings(
    std::uint32_t composition_id,
    const OnionSkinSettings& settings)
{
    return m_projectSession.setOnionSkinSettings(
        *m_renderer,
        composition_id,
        settings);
}

bool EngineInstance::setPaintLayerExposureOptions(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    ExposureCreationMode creation_mode,
    std::uint32_t fixed_exposure_length,
    PrePostBehavior pre_behavior,
    PrePostBehavior post_behavior)
{
    return m_projectSession.setPaintLayerExposureOptions(
        *m_renderer,
        composition_id,
        layer_id,
        creation_mode,
        fixed_exposure_length,
        pre_behavior,
        post_behavior);
}

const BrushSettings* EngineInstance::getBrushSettings() const
{
    return m_renderer->getBrushSettings();
}

void EngineInstance::setBrushSettings(const BrushSettings& settings)
{
    m_renderer->setBrushSettings(settings);
}

int EngineInstance::applyBrushSettings(const BrushSettings& settings)
{
    return m_renderer->applyBrushSettings(settings);
}

bool EngineInstance::loadBrushPreset(const std::string& preset_name)
{
    return m_renderer->loadBrushPreset(preset_name);
}

} // namespace AnimationAPP
