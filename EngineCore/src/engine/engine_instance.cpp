#include "engine/engine_instance.h"

#include "common/log.h"
#include "common/utilities.h"
#include "gpu/dxgi_factory.h"
#include "io/media/hardware_capability_cache.h"
#include "project/effect_instance_utils.h"
#include "project/project_document.h"
#include "rendering/renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <utility>

namespace AnimationAPP {
namespace {
#ifdef _WIN32
std::string adapter_luid_to_hex_string(const LUID &luid) {
  char buffer[17] = {};
  std::snprintf(
      buffer, sizeof(buffer), "%08x%08x",
      static_cast<unsigned>(static_cast<std::uint32_t>(luid.HighPart)),
      static_cast<unsigned>(luid.LowPart));
  return std::string(buffer);
}

media::GpuIdentity to_media_gpu_identity(const gpu::GpuAdapter &adapter) {
  media::GpuIdentity identity;
  identity.adapter_luid = adapter_luid_to_hex_string(adapter.adapter_luid);
  identity.name = adapter.name;
  identity.vendor_id = adapter.vendor_id;
  identity.device_id = adapter.device_id;
  identity.subsys_id = adapter.subsys_id;
  identity.revision = adapter.revision;
  identity.dedicated_vram = adapter.dedicated_video_memory;
  identity.driver_version = adapter.driver_version;
  identity.d3d11_device_created = adapter.d3d11_device_created;
  return identity;
}
#endif

std::vector<media::GpuIdentity> collect_gpu_identities() {
  std::vector<media::GpuIdentity> identities;
#ifdef _WIN32
  const std::vector<gpu::GpuAdapter> adapters = gpu::enumerate_gpu_adapters();
  identities.reserve(adapters.size());
  for (const gpu::GpuAdapter &adapter : adapters) {
    identities.push_back(to_media_gpu_identity(adapter));
  }
#endif
  return identities;
}

std::int64_t wrap_frame_units_to_duration(std::int64_t frame_units,
                                          std::uint32_t duration_frames) {
  if (duration_frames == 0u) {
    return 0;
  }
  const std::int64_t duration_units =
      static_cast<std::int64_t>(duration_frames) *
      static_cast<std::int64_t>(FrameTime::kSubframeResolution);
  if (duration_units <= 0) {
    return 0;
  }
  std::int64_t wrapped = frame_units % duration_units;
  if (wrapped < 0) {
    wrapped += duration_units;
  }
  return wrapped;
}

bool read_float_array(const nlohmann::json &json, std::size_t count,
                      std::vector<float> *out_values) {
  if (!out_values || !json.is_array() || json.size() != count) {
    return false;
  }
  out_values->clear();
  out_values->reserve(count);
  for (const nlohmann::json &entry : json) {
    if (!entry.is_number()) {
      return false;
    }
    out_values->push_back(entry.get<float>());
  }
  return true;
}

bool parse_plain_effect_parameter_value(const nlohmann::json &json,
                                        const EffectParameter &parameter,
                                        EffectParameterValue *out_value) {
  if (!out_value) {
    return false;
  }
  switch (parameter.type) {
  case EffectParameterType::Float:
  case EffectParameterType::Angle:
    if (!json.is_number()) {
      return false;
    }
    *out_value = json.get<float>();
    return true;
  case EffectParameterType::Percent:
    if (!json.is_number()) {
      return false;
    }
    *out_value = EffectPercentValue{json.get<float>()};
    return true;
  case EffectParameterType::Int:
    if (!json.is_number_integer()) {
      return false;
    }
    *out_value = json.get<std::int32_t>();
    return true;
  case EffectParameterType::Bool:
    if (!json.is_boolean()) {
      return false;
    }
    *out_value = json.get<bool>();
    return true;
  case EffectParameterType::Enum:
    if (json.is_number_integer()) {
      *out_value = EffectEnumValue{json.get<std::int32_t>()};
      return true;
    }
    if (json.is_string()) {
      const std::string text = json.get<std::string>();
      for (std::size_t index = 0; index < parameter.choices.size(); ++index) {
        const EffectEnumChoice &choice = parameter.choices[index];
        if (choice.value == text || choice.label == text) {
          *out_value = EffectEnumValue{static_cast<std::int32_t>(index)};
          return true;
        }
      }
    }
    return false;
  case EffectParameterType::Color: {
    std::vector<float> values;
    if (!read_float_array(json, 4u, &values)) {
      return false;
    }
    *out_value = glm::vec4(values[0], values[1], values[2], values[3]);
    return true;
  }
  case EffectParameterType::Vec2: {
    std::vector<float> values;
    if (!read_float_array(json, 2u, &values)) {
      return false;
    }
    *out_value = glm::vec2(values[0], values[1]);
    return true;
  }
  }
  return false;
}

bool parse_effect_parameter_map_json(const EffectPackage &package,
                                     const std::string &parameters_json,
                                     EffectParameterMap *out_parameters,
                                     std::string *out_error) {
  if (!out_parameters) {
    if (out_error) {
      *out_error = "null output parameter map";
    }
    return false;
  }
  out_parameters->clear();
  if (parameters_json.empty()) {
    return true;
  }
  const nlohmann::json root =
      nlohmann::json::parse(parameters_json, nullptr, false);
  if (!root.is_object()) {
    if (out_error) {
      *out_error = "parameters must be a JSON object";
    }
    return false;
  }
  for (auto it = root.begin(); it != root.end(); ++it) {
    const EffectParameter *parameter = find_effect_parameter(package, it.key());
    if (!parameter) {
      if (out_error) {
        *out_error = "unknown effect parameter: " + it.key();
      }
      return false;
    }
    EffectParameterValue value;
    if (!deserialize_effect_parameter_value(it.value(), &value) &&
        !parse_plain_effect_parameter_value(it.value(), *parameter, &value)) {
      if (out_error) {
        *out_error = "invalid value for effect parameter: " + it.key();
      }
      return false;
    }
    out_parameters->emplace(it.key(), std::move(value));
  }
  return true;
}

nlohmann::json effect_parameter_map_to_json(const EffectParameterMap &map) {
  nlohmann::json parameters = nlohmann::json::object();
  for (const auto &entry : map) {
    parameters[entry.first] = serialize_effect_parameter_value(entry.second);
  }
  return parameters;
}

} // namespace

std::unique_ptr<EngineInstance>
EngineInstance::create(const EngineInitParams *params) {
  if (!params) {
    return nullptr;
  }

  if (params->log_callback) {
    setLogCallback(params->log_callback);
  }

  Utilities::setBasePaths(params->assets_path ? params->assets_path : "assets/",
                          params->docs_path ? params->docs_path : "");

  auto instance = std::make_unique<EngineInstance>();
  if (!instance->initEngine(params)) {
    return nullptr;
  }
  return instance;
}

EngineInstance::EngineInstance()
    : m_renderer(
          std::make_unique<Renderer>(
              m_projectSession,
              &m_effectPackageIndex)) {}

EngineInstance::~EngineInstance() { shutdown(); }

bool EngineInstance::initEngine(const EngineInitParams *params) {
  if (params) {
    if (params->log_callback) {
      setLogCallback(params->log_callback);
    }
    Utilities::setBasePaths(params->assets_path ? params->assets_path
                                                : "assets/",
                            params->docs_path ? params->docs_path : "");
    m_hardwareCapsTestMediaDir =
        (std::filesystem::path(params->assets_path
                                   ? params->assets_path
                                   : Utilities::getAssetsBasePath()) /
         "test_media")
            .string();
    if (params->user_effects_path != nullptr &&
        params->user_effects_path[0] != '\0') {
      m_userEffectsPath = params->user_effects_path;
    } else {
      m_userEffectsPath =
          std::filesystem::path(Utilities::getAssetsBasePath()) / "effects" /
          "user";
    }
  }
  if (!m_renderer) {
    m_renderer = std::make_unique<Renderer>(
        m_projectSession,
        &m_effectPackageIndex);
  }
  if (!m_renderer->initEngine(params)) {
    return false;
  }
  m_effectPackageIndex.rebuild(
      std::filesystem::path(Utilities::getAssetsBasePath()) / "effects",
      m_userEffectsPath);
  return true;
}

media::HardwareCapsStartupResult
EngineInstance::initializeHardwareCapabilities(bool manual_reset_requested) {
  {
    std::lock_guard<std::mutex> lock(m_hardwareCapsMutex);
    m_hardwareCapsProgress = engine_hardware_caps_progress_defaults_v1();
  }

  const std::string test_media_dir =
      m_hardwareCapsTestMediaDir.empty()
          ? (std::filesystem::path(Utilities::getAssetsBasePath()) /
             "test_media")
                .string()
          : m_hardwareCapsTestMediaDir;
  const std::vector<media::GpuIdentity> gpus = collect_gpu_identities();
  media::HardwareCapsStartupResult startup = media::load_or_probe_hardware_caps(
      test_media_dir, gpus, manual_reset_requested, [this](double progress) {
        std::lock_guard<std::mutex> lock(m_hardwareCapsMutex);
        m_hardwareCapsProgress.value = progress;
      });
  if (startup.success) {
    setHardwareCapabilities(std::move(startup.caps));
    ENGINE_LOG("hardware_caps: cache_used=%d reprobed=%d reason=%s",
               startup.cache_used ? 1 : 0, startup.reprobed ? 1 : 0,
               startup.reason.c_str());
    return startup;
  }

  ENGINE_LOG_ERROR("hardware_caps: startup failed reason=%s",
                   startup.reason.c_str());
  return startup;
}

media::HardwareCapsStartupResult EngineInstance::reprobeHardwareCapabilities() {
  std::string delete_error;
  const bool deleted_cache = media::delete_hardware_caps_cache(&delete_error);

  const std::string test_media_dir =
      m_hardwareCapsTestMediaDir.empty()
          ? (std::filesystem::path(Utilities::getAssetsBasePath()) /
             "test_media")
                .string()
          : m_hardwareCapsTestMediaDir;
  const std::vector<media::GpuIdentity> gpus = collect_gpu_identities();
  media::HardwareCapsStartupResult startup =
      media::load_or_probe_hardware_caps(test_media_dir, gpus, true);

  if (!deleted_cache && !delete_error.empty()) {
    if (!startup.reason.empty()) {
      startup.reason += "; ";
    }
    startup.reason += "cache delete failed: " + delete_error;
  }

  if (startup.success) {
    setHardwareCapabilities(startup.caps);
    ENGINE_LOG(
        "hardware_caps: manual reset cache_used=%d reprobed=%d reason=%s",
        startup.cache_used ? 1 : 0, startup.reprobed ? 1 : 0,
        startup.reason.c_str());
  } else {
    ENGINE_LOG_ERROR("hardware_caps: manual reset failed reason=%s",
                     startup.reason.c_str());
  }

  return startup;
}

void EngineInstance::shutdown() {
  m_media_export_session.cancelActiveExport();
  m_audio_preview_player.shutdown();
  {
    std::lock_guard<std::mutex> lock(m_hardwareCapsMutex);
    m_hardwareCaps.reset();
    m_hardwareCapsProgress = engine_hardware_caps_progress_defaults_v1();
  }
  m_hardwareCapsTestMediaDir.clear();
  if (m_renderer) {
    m_renderer->shutdown();
    m_renderer.reset();
  }
  m_projectSession = RendererProjectSession{};
}

Renderer &EngineInstance::renderer() { return *m_renderer; }

const Renderer &EngineInstance::renderer() const { return *m_renderer; }

void EngineInstance::setViewport(int x, int y, int width, int height) {
  m_renderer->setViewport(x, y, width, height);
}

bool EngineInstance::setViewportCameraContext(
    const EngineViewportCameraContext &context) {
  return m_renderer->setViewportCameraContext(context);
}

bool EngineInstance::panViewportByOutput(double output_dx, double output_dy) {
  return m_renderer->panViewportByOutput(output_dx, output_dy);
}

bool EngineInstance::zoomViewportAtOutput(double anchor_output_x,
                                          double anchor_output_y,
                                          double zoom_factor) {
  return m_renderer->zoomViewportAtOutput(anchor_output_x, anchor_output_y,
                                          zoom_factor);
}

bool EngineInstance::resetViewportCamera() {
  return m_renderer->resetViewportCamera();
}

bool EngineInstance::setViewportActualSize() {
  return m_renderer->setViewportActualSize();
}

bool EngineInstance::setViewportSamplingMode(ViewportSamplingMode mode) {
  return m_renderer->setViewportSamplingMode(mode);
}

bool EngineInstance::setViewportProxyLevel(RasterProxyLevel level) {
  return m_renderer->setViewportProxyLevel(level);
}

void EngineInstance::setTransparencyBackground(TransparencyBackgroundMode mode,
                                               float r, float g, float b) {
  m_renderer->setTransparencyBackground(mode, r, g, b);
}

bool EngineInstance::setTransformOverlaySettings(
    const EngineTransformOverlaySettings &settings) {
  return m_renderer->setTransformOverlaySettings(settings);
}

bool EngineInstance::pickViewportTransformTarget(
    float x, float y, EngineViewportTransformPickResult *out_result) {
  return m_renderer->pickViewportTransformTarget(x, y, out_result);
}

bool EngineInstance::getViewportCameraSnapshot(
    EngineViewportCameraSnapshot *out_snapshot) const {
  return m_renderer->getViewportCameraSnapshot(out_snapshot);
}

bool EngineInstance::readPixels(void *dst, int stride) {
  return m_renderer->readPixels(dst, stride);
}

bool EngineInstance::readPixels(void *dst, int stride,
                                const ReadbackPboMetadata &queued_metadata,
                                ReadbackPboMetadata *out_published_metadata,
                                bool allow_frame_drop) {
  return m_renderer->readPixels(dst, stride, queued_metadata,
                                out_published_metadata, allow_frame_drop);
}

bool EngineInstance::presentOutputToCurrentSurface(int surface_width,
                                                   int surface_height) {
  return m_renderer->presentOutputToCurrentSurface(surface_width,
                                                   surface_height);
}

void EngineInstance::setPreviewFrameDropPolicy(bool allow_frame_drop) {
  m_renderer->setPreviewFrameDropPolicy(allow_frame_drop);
}

void EngineInstance::setPreviewPlaybackActive(bool active) {
  m_renderer->setPreviewPlaybackActive(active);
}

int EngineInstance::viewportWidth() const {
  return m_renderer->getViewportWidth();
}

int EngineInstance::viewportHeight() const {
  return m_renderer->getViewportHeight();
}

std::uint32_t EngineInstance::activeCompositionId() const {
  return m_renderer->activeCompositionId();
}

std::int64_t EngineInstance::activeFrameIndex() const {
  return m_renderer->activeFrameIndex();
}

bool EngineInstance::activeCompositionFrameIntervalUs(
    std::uint64_t *out_frame_interval_us) const {
  return m_renderer->activeCompositionFrameIntervalUs(out_frame_interval_us);
}

bool EngineInstance::hasPendingPresentationReadback() const {
  return m_renderer->hasPendingPresentationReadback();
}

bool EngineInstance::hasActiveProject() const {
  return m_renderer->hasActiveProject();
}

bool EngineInstance::needsContinuousRendering() const {
  return m_renderer->needsContinuousRendering();
}

RenderFrameResult EngineInstance::renderFrame(bool force_present) {
  return m_renderer->renderFrame(force_present);
}

void EngineInstance::requestCompositionRender() {
  m_renderer->requestCompositionRender();
}

void EngineInstance::requestOverlayRender() {
  m_renderer->requestOverlayRender();
}

bool EngineInstance::renderRasterPayloadThumbnailRgba8(
    const EngineRasterPayloadThumbnailRequest &request,
    std::uint8_t *out_pixels, std::size_t out_pixel_bytes,
    EngineRasterPayloadThumbnailResult *out_result) {
  return m_renderer->renderRasterPayloadThumbnailRgba8(
      request, out_pixels, out_pixel_bytes, out_result);
}

bool EngineInstance::getMediaExportCapabilities(
    EngineMediaExportCapabilities *out_capabilities,
    EngineMediaExportCapability *out_entries,
    std::uint32_t entry_capacity) const {
  const std::optional<media::HardwareCapabilities> caps =
      hardwareCapabilitiesSnapshot();
  return m_media_export_session.getCapabilities(
      out_capabilities, out_entries, entry_capacity, caps ? &*caps : nullptr);
}

const media::HardwareCapabilities *
EngineInstance::hardwareCapabilities() const {
  return m_hardwareCaps ? &*m_hardwareCaps : nullptr;
}

std::optional<media::HardwareCapabilities>
EngineInstance::hardwareCapabilitiesSnapshot() const {
  std::lock_guard<std::mutex> lock(m_hardwareCapsMutex);
  return m_hardwareCaps;
}

void EngineInstance::setHardwareCapabilities(media::HardwareCapabilities caps) {
  std::optional<media::HardwareCapabilities> renderer_caps;
  {
    std::lock_guard<std::mutex> lock(m_hardwareCapsMutex);
    m_hardwareCaps = std::move(caps);
    renderer_caps = m_hardwareCaps;
  }
  if (m_renderer) {
    m_renderer->setHardwareCapabilities(renderer_caps ? &*renderer_caps
                                                      : nullptr);
  }
}

bool EngineInstance::pollHardwareCapsProgress(
    EngineHardwareCapsProgress *out_progress) const {
  if (!out_progress ||
      out_progress->struct_size != sizeof(EngineHardwareCapsProgress) ||
      out_progress->version != ENGINE_HARDWARE_CAPS_PROGRESS_VERSION_1) {
    return false;
  }

  std::lock_guard<std::mutex> lock(m_hardwareCapsMutex);
  *out_progress = m_hardwareCapsProgress;
  return true;
}

bool EngineInstance::startMediaExport(const EngineMediaExportRequest &request,
                                      std::string *out_error) {
  return m_media_export_session.start(m_projectSession, request, out_error);
}

bool EngineInstance::pollMediaExport(EngineMediaExportProgress *out_progress) {
  return m_media_export_session.poll(m_projectSession, out_progress);
}

bool EngineInstance::isMediaExportActive() const {
  return m_media_export_session.isActive();
}

bool EngineInstance::initializeAudioPlayback() {
  (void)syncAudioPreviewState();
  return m_audio_preview_player.initialize();
}

void EngineInstance::shutdownAudioPlayback() {
  m_audio_preview_player.shutdown();
}

bool EngineInstance::startPreviewAudioIfAudible(bool *out_started) {
  if (out_started) {
    *out_started = false;
  }
  const bool has_audible_audio = syncAudioPreviewState();
  if (!has_audible_audio) {
    m_audio_preview_player.stop();
    return true;
  }
  if (!m_audio_preview_player.initialize()) {
    return false;
  }

  double timeline_seconds = 0.0;
  if (hasActiveProject()) {
    const ProjectDocument &document = m_projectSession.document();
    const Composition *composition =
        find_composition_by_id(document, document.active_composition_id);
    if (composition) {
      timeline_seconds = composition->active_frame.to_seconds(
          composition->fps_num, composition->fps_den);
    }
  }
  m_audio_preview_player.playFrom(timeline_seconds);
  if (out_started) {
    *out_started = true;
  }
  return true;
}

void EngineInstance::playAudioFrom(double timeline_seconds) {
  (void)syncAudioPreviewState();
  m_audio_preview_player.playFrom(timeline_seconds);
}

void EngineInstance::pauseAudio() { m_audio_preview_player.pause(); }

void EngineInstance::stopAudio() { m_audio_preview_player.stop(); }

void EngineInstance::seekAudio(double timeline_seconds) {
  m_audio_preview_player.seek(timeline_seconds);
}

AudioPlaybackStatus EngineInstance::queryAudioPlaybackStatus() const {
  return m_audio_preview_player.queryStatus();
}

bool EngineInstance::syncPreviewFrameToAudioClock(bool *out_frame_changed) {
  if (out_frame_changed) {
    *out_frame_changed = false;
  }
  if (!hasActiveProject() || !m_audio_preview_player.hasAudibleMixItems()) {
    return false;
  }
  AudioPlaybackStatus status = m_audio_preview_player.queryStatus();
  if (!status.device_ready || status.state != AudioPlaybackState::Playing ||
      status.timeline_sample_cursor < 0) {
    return false;
  }

  ProjectDocument &document = m_projectSession.document();
  Composition *composition =
      find_composition_by_id(document, document.active_composition_id);
  if (!composition || composition->duration_frames == 0u ||
      composition->fps_num == 0u || composition->fps_den == 0u) {
    return false;
  }

  const double duration_seconds =
      static_cast<double>(composition->duration_frames) *
      static_cast<double>(composition->fps_den) /
      static_cast<double>(composition->fps_num);
  const std::int64_t duration_samples =
      duration_seconds > 0.0
          ? static_cast<std::int64_t>(
                std::llround(duration_seconds *
                             static_cast<double>(kAudioPreviewSampleRate)))
          : 0;
  std::int64_t timeline_sample = status.timeline_sample_cursor;
  if (duration_samples > 0 && timeline_sample >= duration_samples) {
    timeline_sample %= duration_samples;
    m_audio_preview_player.seek(static_cast<double>(timeline_sample) /
                                static_cast<double>(kAudioPreviewSampleRate));
    status.timeline_seconds = static_cast<double>(timeline_sample) /
                              static_cast<double>(kAudioPreviewSampleRate);
  }

  const FrameTime audio_frame = FrameTime::from_seconds(
      status.timeline_seconds, composition->fps_num, composition->fps_den);
  const std::int64_t target_units = wrap_frame_units_to_duration(
      audio_frame.to_frame_units(), composition->duration_frames);
  const FrameTime target_frame = FrameTime::from_frame_units(target_units);
  if (target_frame.to_frame_units() ==
      composition->active_frame.to_frame_units()) {
    return true;
  }
  const bool changed = setActiveFrame(composition->id, target_frame);
  if (out_frame_changed) {
    *out_frame_changed = changed;
  }
  return true;
}

bool EngineInstance::syncAudioPreviewState() {
  std::vector<ImportedMediaSource> sources;
  if (!m_projectSession.getImportedMediaSources(&sources)) {
    sources.clear();
  }
  m_audio_preview_player.syncImportedSources(sources);
  if (!hasActiveProject()) {
    m_audio_preview_player.publishMixItems({});
    return false;
  }
  std::vector<AudioLayerMixItem> mix_items;
  if (!m_projectSession.getAudioLayerMixItems(
          m_projectSession.document().active_composition_id, &mix_items)) {
    mix_items.clear();
  }
  m_audio_preview_player.publishMixItems(std::move(mix_items));
  return m_audio_preview_player.hasAudibleMixItems();
}

bool EngineInstance::advancePlaybackFrames(std::uint32_t frame_count) {
  if (!hasActiveProject() || frame_count == 0u) {
    return false;
  }
  ProjectDocument &document = m_projectSession.document();
  Composition *composition =
      find_composition_by_id(document, document.active_composition_id);
  if (!composition || composition->duration_frames == 0u) {
    return false;
  }
  const std::int64_t duration =
      static_cast<std::int64_t>(composition->duration_frames);
  std::int64_t current_frame = composition->active_frame.frame_index;
  if (current_frame < 0) {
    current_frame = 0;
  } else if (current_frame >= duration) {
    current_frame %= duration;
  }
  const std::int64_t frame_advance = static_cast<std::int64_t>(frame_count);
  const std::int64_t advanced_frame = current_frame + frame_advance;
  std::int64_t next_frame = advanced_frame % duration;
  if (next_frame < 0) {
    next_frame = 0;
  }
  if (advanced_frame >= duration) {
    // Loop restart needs audio seek too, or preview sound runs off the end
    // of the composition while video wraps back to frame 0.
    m_audio_preview_player.seek(
        FrameTime(next_frame)
            .to_seconds(composition->fps_num, composition->fps_den));
  }
  if (next_frame == composition->active_frame.frame_index) {
    return false;
  }
  return setActiveFrame(composition->id, FrameTime(next_frame));
}

bool EngineInstance::renderFrameToCurrentSurface(int force_present) {
  if (!hasActiveProject()) {
    return true;
  }
  const bool should_render = force_present != 0 || needsContinuousRendering();
  RenderFrameResult frame_result = RenderFrameResult::kUnchanged;
  if (should_render) {
    frame_result = renderFrame(force_present != 0);
  }
  if (frame_result.failed()) {
    return false;
  }
  return presentOutputToCurrentSurface(viewportWidth(), viewportHeight());
}

bool EngineInstance::handlePointer(const EnginePointerEvent &event) {
  return m_renderer->handlePointer(event);
}

PaintLayerRuntime *EngineInstance::getActivePaintLayerRuntime() {
  return m_renderer->getActivePaintLayerRuntime();
}

bool EngineInstance::createProject(const CompositionCreateParams &settings) {
  const bool created = m_projectSession.createProject(*m_renderer, settings);
  if (created) {
    syncAudioPreviewState();
  }
  return created;
}

bool EngineInstance::getProjectSnapshot(
    EngineProjectSnapshot *out_snapshot,
    EngineCompositionSummary *out_compositions,
    std::uint32_t composition_capacity) const {
  return m_projectSession.getProjectSnapshot(out_snapshot, out_compositions,
                                             composition_capacity);
}

bool EngineInstance::saveProjectToFile(const std::string &path) {
  return m_projectSession.saveProjectToFile(path);
}

bool EngineInstance::loadProjectFromFile(const std::string &path) {
  const bool loaded = m_projectSession.loadProjectFromFile(
      *m_renderer, path, m_effectPackageIndex);
  if (loaded) {
    syncAudioPreviewState();
  }
  return loaded;
}

bool EngineInstance::createComposition(const CompositionCreateParams &params,
                                       std::uint32_t *out_composition_id) {
  return m_projectSession.createComposition(*m_renderer, params,
                                            out_composition_id);
}

bool EngineInstance::updateCompositionSettings(
    std::uint32_t composition_id, const CompositionCreateParams &settings) {
  const bool updated = m_projectSession.updateCompositionSettings(
      *m_renderer, composition_id, settings);
  if (updated && hasActiveProject() &&
      m_projectSession.document().active_composition_id == composition_id) {
    syncAudioPreviewState();
  }
  return updated;
}

bool EngineInstance::renameComposition(std::uint32_t composition_id,
                                       const std::string &name) {
  return m_projectSession.renameComposition(composition_id, name);
}

bool EngineInstance::deleteComposition(std::uint32_t composition_id) {
  const bool deleted =
      m_projectSession.deleteComposition(*m_renderer, composition_id);
  if (deleted) {
    syncAudioPreviewState();
  }
  return deleted;
}

bool EngineInstance::setDefaultComposition(std::uint32_t composition_id) {
  return m_projectSession.setDefaultComposition(*m_renderer, composition_id);
}

bool EngineInstance::createRasterLayer(std::uint32_t composition_id,
                                       ExposureCreationMode creation_mode,
                                       std::uint32_t label_slot,
                                       std::uint32_t *out_layer_id) {
  return m_projectSession.createRasterLayer(
      *m_renderer, composition_id, creation_mode, label_slot, out_layer_id);
}

bool EngineInstance::createCompositionLayer(std::uint32_t parent_composition_id,
                                            std::uint32_t source_composition_id,
                                            std::uint32_t label_slot,
                                            std::uint32_t *out_layer_id) {
  return m_projectSession.createCompositionLayer(
      *m_renderer, parent_composition_id, source_composition_id, label_slot,
      out_layer_id);
}

bool EngineInstance::createAdjustmentLayer(std::uint32_t composition_id,
                                           std::uint32_t label_slot,
                                           std::uint32_t *out_layer_id) {
  return m_projectSession.createAdjustmentLayer(
      *m_renderer, composition_id, label_slot, out_layer_id);
}

bool EngineInstance::createSolidLayer(std::uint32_t composition_id,
                                      std::array<float, 4> rgba,
                                      std::uint32_t label_slot,
                                      const std::string &name,
                                      std::uint32_t *out_layer_id) {
  return m_projectSession.createSolidLayer(*m_renderer, composition_id, rgba,
                                           label_slot, name, out_layer_id);
}

bool EngineInstance::setLayerSolidColor(std::uint32_t composition_id,
                                        std::uint32_t layer_id,
                                        std::array<float, 4> rgba) {
  return m_projectSession.setLayerSolidColor(*m_renderer, composition_id,
                                              layer_id, rgba);
}

bool EngineInstance::importMediaFile(
    std::uint32_t composition_id, const std::string &path,
    std::vector<ImportedMediaSource> *out_sources) {
  const bool imported =
      m_projectSession.importMediaFile(composition_id, path, out_sources);
  if (imported) {
    syncAudioPreviewState();
  }
  return imported;
}

bool EngineInstance::importMediaFolder(
    std::uint32_t composition_id, const std::string &folder_path,
    std::vector<ImportedMediaSource> *out_sources) {
  const bool imported = m_projectSession.importMediaFolder(
      composition_id, folder_path, out_sources);
  if (imported) {
    syncAudioPreviewState();
  }
  return imported;
}

bool EngineInstance::importMediaFiles(
    std::uint32_t composition_id, const std::vector<std::string> &paths,
    std::vector<ImportedMediaSource> *out_sources) {
  const bool imported =
      m_projectSession.importMediaFiles(composition_id, paths, out_sources);
  if (imported) {
    syncAudioPreviewState();
  }
  return imported;
}

bool EngineInstance::removeImportedMedia(const MediaLayerContent &content,
                                         bool match_source_type) {
  const bool removed = m_projectSession.removeImportedMedia(
      *m_renderer, content, match_source_type);
  if (removed) {
    syncAudioPreviewState();
  }
  return removed;
}

bool EngineInstance::importStillAsPaintLayer(std::uint32_t composition_id,
                                             const std::string &path,
                                             FrameIndex start_frame,
                                             std::uint32_t label_slot,
                                             std::uint32_t *out_layer_id) {
  return m_projectSession.importStillAsPaintLayer(
      *m_renderer, composition_id, path, start_frame, label_slot, out_layer_id);
}

bool EngineInstance::importSequenceFolderAsPaintLayer(
    std::uint32_t composition_id, const std::string &folder_path,
    FrameIndex start_frame, std::uint32_t label_slot,
    std::uint32_t *out_layer_id) {
  return m_projectSession.importSequenceFolderAsPaintLayer(
      *m_renderer, composition_id, folder_path, start_frame, label_slot,
      out_layer_id);
}

bool EngineInstance::getImportedMediaSources(
    std::vector<ImportedMediaSource> *out_sources) const {
  return m_projectSession.getImportedMediaSources(out_sources);
}

bool EngineInstance::getMissingMediaLayers(
    std::vector<MissingMediaLayerSummary> *out_layers) const {
  return m_projectSession.getMissingMediaLayers(out_layers);
}

bool EngineInstance::getTransform(std::uint32_t composition_id,
                                  std::uint32_t layer_id,
                                  TransformTargetKind target_kind,
                                  std::uint64_t source_instance_id,
                                  LayerTransform *out_transform) const {
  return m_projectSession.getTransform(composition_id, layer_id, target_kind,
                                       source_instance_id, out_transform);
}

bool EngineInstance::setTransform(std::uint32_t composition_id,
                                  std::uint32_t layer_id,
                                  TransformTargetKind target_kind,
                                  std::uint64_t source_instance_id,
                                  const LayerTransform &transform) {
  return m_projectSession.setTransform(*m_renderer, composition_id, layer_id,
                                       target_kind, source_instance_id,
                                       transform);
}

bool EngineInstance::resetTransform(std::uint32_t composition_id,
                                    std::uint32_t layer_id,
                                    TransformTargetKind target_kind,
                                    std::uint64_t source_instance_id) {
  return m_projectSession.resetTransform(*m_renderer, composition_id, layer_id,
                                         target_kind, source_instance_id);
}

bool EngineInstance::createMediaLayer(std::uint32_t composition_id,
                                      const ImportedMediaSource &source,
                                      FrameIndex start_frame,
                                      std::uint32_t layer_duration_frames,
                                      std::uint32_t label_slot,
                                      const std::string &name,
                                      std::uint32_t *out_layer_id) {
  const bool created = m_projectSession.createMediaLayer(
      *m_renderer, composition_id, source, start_frame, layer_duration_frames,
      label_slot, name, out_layer_id);
  if (created) {
    syncAudioPreviewState();
  }
  return created;
}

bool EngineInstance::createAudioLayer(
    std::uint32_t composition_id, const AudioLayerContent &content,
    bool audio_enabled, FrameIndex start_frame,
    std::uint32_t layer_duration_frames, std::uint32_t label_slot,
    const std::string &name, std::uint32_t *out_layer_id) {
  const bool created = m_projectSession.createAudioLayer(
      *m_renderer, composition_id, content, audio_enabled, start_frame,
      layer_duration_frames, label_slot, name, out_layer_id);
  if (created) {
    syncAudioPreviewState();
  }
  return created;
}

bool EngineInstance::precomposeLayers(
    std::uint32_t parent_composition_id, const std::uint32_t *layer_ids,
    std::size_t layer_count, const std::string &name, std::uint32_t label_slot,
    std::uint32_t *out_composition_id, std::uint32_t *out_layer_id) {
  return m_projectSession.precomposeLayers(
      *m_renderer, parent_composition_id, layer_ids, layer_count, name,
      label_slot, out_composition_id, out_layer_id);
}

bool EngineInstance::setActiveComposition(std::uint32_t composition_id) {
  const bool changed =
      m_projectSession.setActiveComposition(*m_renderer, composition_id);
  if (changed) {
    syncAudioPreviewState();
  }
  return changed;
}

bool EngineInstance::setActiveLayer(std::uint32_t composition_id,
                                    std::uint32_t layer_id) {
  return m_projectSession.setActiveLayer(*m_renderer, composition_id, layer_id);
}

bool EngineInstance::setActiveFrame(std::uint32_t composition_id,
                                    FrameTime frame) {
  const bool changed =
      m_projectSession.setActiveFrame(*m_renderer, composition_id, frame);
  if (changed && hasActiveProject() &&
      m_projectSession.document().active_composition_id == composition_id) {
    syncAudioPreviewState();
  }
  return changed;
}

bool EngineInstance::getCompositionLayers(std::uint32_t composition_id,
                                          EngineCompositionLayerList *out_list,
                                          EngineLayerSummary *out_layers,
                                          std::uint32_t layer_capacity) const {
  return m_projectSession.getCompositionLayers(composition_id, out_list,
                                               out_layers, layer_capacity);
}

bool EngineInstance::getLayerMaskSlots(std::uint32_t composition_id,
                                       std::uint32_t layer_id,
                                       EngineLayerMaskList *out_list,
                                       EngineLayerMaskSlotSummary *out_slots,
                                       std::uint32_t slot_capacity) const {
  if (!out_list) {
    return false;
  }
  *out_list = engine_layer_mask_list_defaults_v1();
  out_list->composition_id = composition_id;
  out_list->target_layer_id = layer_id;
  return m_projectSession.getLayerMaskSlots(composition_id, layer_id, out_list,
                                            out_slots, slot_capacity);
}

bool EngineInstance::assignLayerMask(std::uint32_t composition_id,
                                     std::uint32_t target_layer_id,
                                     std::uint32_t source_layer_id,
                                     std::uint64_t preferred_slot_id) {
  return m_projectSession.assignLayerMask(*m_renderer, composition_id,
                                          target_layer_id, source_layer_id,
                                          preferred_slot_id);
}

bool EngineInstance::removeLayerMask(std::uint32_t composition_id,
                                     std::uint32_t target_layer_id,
                                     std::uint64_t slot_id) {
  return m_projectSession.removeLayerMask(*m_renderer, composition_id,
                                          target_layer_id, slot_id);
}

bool EngineInstance::setLayerMaskEnabled(std::uint32_t composition_id,
                                         std::uint32_t target_layer_id,
                                         std::uint64_t slot_id, bool enabled) {
  return m_projectSession.setLayerMaskEnabled(
      *m_renderer, composition_id, target_layer_id, slot_id, enabled);
}

bool EngineInstance::setLayerMaskInverted(std::uint32_t composition_id,
                                          std::uint32_t target_layer_id,
                                          std::uint64_t slot_id,
                                          bool inverted) {
  return m_projectSession.setLayerMaskInverted(
      *m_renderer, composition_id, target_layer_id, slot_id, inverted);
}

bool EngineInstance::setLayerMaskMode(std::uint32_t composition_id,
                                      std::uint32_t target_layer_id,
                                      std::uint64_t slot_id,
                                      LayerMaskMode mode) {
  return m_projectSession.setLayerMaskMode(
      *m_renderer, composition_id, target_layer_id, slot_id, mode);
}

bool EngineInstance::setLayerMaskOpacity(std::uint32_t composition_id,
                                         std::uint32_t target_layer_id,
                                         std::uint64_t slot_id, float opacity) {
  return m_projectSession.setLayerMaskOpacity(
      *m_renderer, composition_id, target_layer_id, slot_id, opacity);
}

bool EngineInstance::setLayerMaskFeather(std::uint32_t composition_id,
                                         std::uint32_t target_layer_id,
                                         std::uint64_t slot_id,
                                         float feather_radius) {
  return m_projectSession.setLayerMaskFeather(
      *m_renderer, composition_id, target_layer_id, slot_id, feather_radius);
}

bool EngineInstance::reorderLayerMask(std::uint32_t composition_id,
                                      std::uint32_t target_layer_id,
                                      std::uint64_t slot_id,
                                      std::uint64_t before_slot_id) {
  return m_projectSession.reorderLayerMask(
      *m_renderer, composition_id, target_layer_id, slot_id, before_slot_id);
}

bool EngineInstance::getCompositionTimeline(
    std::uint32_t composition_id, EngineCompositionTimeline *out_timeline,
    EngineRasterLayerTimeline *out_layers, std::uint32_t layer_capacity,
    EngineExposureSpanSummary *out_exposures, std::uint32_t exposure_capacity,
    EngineAnimatedPropertyGroup *out_property_groups,
    std::uint32_t property_group_capacity,
    EngineAnimatedPropertyChannel *out_property_channels,
    std::uint32_t property_channel_capacity,
    EngineAnimationKeyframeSummary *out_keyframes,
    std::uint32_t keyframe_capacity) const {
  return m_projectSession.getCompositionTimeline(
      composition_id, out_timeline, out_layers, layer_capacity, out_exposures,
      exposure_capacity, out_property_groups, property_group_capacity,
      out_property_channels, property_channel_capacity, out_keyframes,
      keyframe_capacity);
}

bool EngineInstance::renameLayer(std::uint32_t composition_id,
                                 std::uint32_t layer_id,
                                 const std::string &name) {
  return m_projectSession.renameLayer(composition_id, layer_id, name);
}

bool EngineInstance::setLayerLabelSlot(std::uint32_t composition_id,
                                       std::uint32_t layer_id,
                                       std::uint32_t label_slot) {
  return m_projectSession.setLayerLabelSlot(composition_id, layer_id,
                                            label_slot);
}

bool EngineInstance::setLayerVisible(std::uint32_t composition_id,
                                     std::uint32_t layer_id, bool visible) {
  const bool changed = m_projectSession.setLayerVisible(
      *m_renderer, composition_id, layer_id, visible);
  if (changed && hasActiveProject() &&
      m_projectSession.document().active_composition_id == composition_id) {
    syncAudioPreviewState();
  }
  return changed;
}

bool EngineInstance::setLayerAudioEnabled(std::uint32_t composition_id,
                                          std::uint32_t layer_id,
                                          bool audio_enabled) {
  const bool changed = m_projectSession.setLayerAudioEnabled(
      *m_renderer, composition_id, layer_id, audio_enabled);
  if (changed && hasActiveProject() &&
      m_projectSession.document().active_composition_id == composition_id) {
    syncAudioPreviewState();
  }
  return changed;
}

bool EngineInstance::setLayerFrameRange(std::uint32_t composition_id,
                                        std::uint32_t layer_id,
                                        FrameRange frame_range) {
  const bool changed = m_projectSession.setLayerFrameRange(
      *m_renderer, composition_id, layer_id, frame_range);
  if (changed && hasActiveProject() &&
      m_projectSession.document().active_composition_id == composition_id) {
    syncAudioPreviewState();
  }
  return changed;
}

bool EngineInstance::getAudioLayerProperties(std::uint32_t composition_id,
                                             std::uint32_t layer_id,
                                             AudioLayerContent *out_content,
                                             bool *out_audio_enabled) const {
  return m_projectSession.getAudioLayerProperties(
      composition_id, layer_id, out_content, out_audio_enabled);
}

bool EngineInstance::setAudioLayerProperties(std::uint32_t composition_id,
                                             std::uint32_t layer_id, float gain,
                                             float pan, bool audio_enabled,
                                             bool solo) {
  const bool changed = m_projectSession.setAudioLayerProperties(
      *m_renderer, composition_id, layer_id, gain, pan, audio_enabled, solo);
  if (changed && hasActiveProject() &&
      m_projectSession.document().active_composition_id == composition_id) {
    syncAudioPreviewState();
  }
  return changed;
}

bool EngineInstance::setLayerBlendMode(std::uint32_t composition_id,
                                       std::uint32_t layer_id,
                                       BlendMode blend_mode) {
  return m_projectSession.setLayerBlendMode(*m_renderer, composition_id,
                                            layer_id, blend_mode);
}

bool EngineInstance::addLayerEffect(std::uint32_t composition_id,
                                    std::uint32_t layer_id,
                                    const std::string &package_id,
                                    const std::string &version,
                                    const std::string &parameters_json,
                                    bool enabled,
                                    std::uint64_t *out_effect_instance_id,
                                    std::string *out_error) {
  const EffectPackage *package = m_effectPackageIndex.find_by_id(package_id);
  if (!package) {
    if (out_error) {
      *out_error = "unknown effect package: " + package_id;
    }
    return false;
  }
  EffectParameterMap overrides;
  if (!parse_effect_parameter_map_json(*package, parameters_json, &overrides,
                                       out_error)) {
    return false;
  }
  Effect effect = instantiate_effect_from_package(
      *package, overrides, enabled,
      version.empty() ? std::nullopt : std::optional<std::string>(version));
  return m_projectSession.addLayerEffect(*m_renderer, composition_id, layer_id,
                                         effect, out_effect_instance_id);
}

bool EngineInstance::updateLayerEffect(std::uint32_t composition_id,
                                       std::uint32_t layer_id,
                                       std::uint64_t effect_instance_id,
                                       const std::string &parameters_json,
                                       std::string *out_error) {
  std::vector<Effect> effects;
  if (!m_projectSession.getLayerEffectStack(composition_id, layer_id,
                                            &effects)) {
    if (out_error) {
      *out_error = "unknown layer effect";
    }
    return false;
  }
  const auto effect_it = std::find_if(
      effects.begin(),
      effects.end(),
      [effect_instance_id](const Effect &effect) {
        return effect.instance_id == effect_instance_id;
      });
  if (effect_it == effects.end()) {
    if (out_error) {
      *out_error = "unknown layer effect";
    }
    return false;
  }
  const EffectPackage *package =
      m_effectPackageIndex.find_by_id(effect_it->effect_id);
  if (!package) {
    if (out_error) {
      *out_error = "unknown effect package: " + effect_it->effect_id;
    }
    return false;
  }
  EffectParameterMap next_parameters;
  if (!parse_effect_parameter_map_json(*package, parameters_json,
                                       &next_parameters, out_error)) {
    return false;
  }
  return m_projectSession.updateLayerEffect(
      *m_renderer,
      composition_id,
      layer_id,
      effect_instance_id,
      next_parameters);
}

bool EngineInstance::removeLayerEffect(std::uint32_t composition_id,
                                       std::uint32_t layer_id,
                                       std::uint64_t effect_instance_id) {
  return m_projectSession.removeLayerEffect(*m_renderer, composition_id,
                                            layer_id, effect_instance_id);
}

bool EngineInstance::reorderLayerEffect(std::uint32_t composition_id,
                                        std::uint32_t layer_id,
                                        std::uint64_t effect_instance_id,
                                        std::uint32_t to_effect_index) {
  return m_projectSession.reorderLayerEffect(*m_renderer, composition_id,
                                             layer_id, effect_instance_id,
                                             to_effect_index);
}

bool EngineInstance::setLayerEffectEnabled(std::uint32_t composition_id,
                                           std::uint32_t layer_id,
                                           std::uint64_t effect_instance_id,
                                           bool enabled) {
  return m_projectSession.setLayerEffectEnabled(
      *m_renderer, composition_id, layer_id, effect_instance_id, enabled);
}

std::optional<std::string> EngineInstance::getLayerEffectStackJson(
    std::uint32_t composition_id, std::uint32_t layer_id) const {
  std::vector<Effect> effects;
  if (!m_projectSession.getLayerEffectStack(composition_id, layer_id,
                                            &effects)) {
    return std::nullopt;
  }
  nlohmann::json payload = {
      {"compositionId", composition_id},
      {"layerId", layer_id},
      {"effectCount", static_cast<std::uint32_t>(effects.size())},
      {"effects", nlohmann::json::array()},
  };
  for (std::size_t index = 0; index < effects.size(); ++index) {
    const Effect &effect = effects[index];
    payload["effects"].push_back({
        {"compositionId", composition_id},
        {"layerId", layer_id},
        {"effectInstanceId", effect.instance_id},
        {"orderIndex", static_cast<std::uint32_t>(index)},
        {"effectId", effect.effect_id},
        {"effectVersion", effect.version},
        {"enabled", effect.enabled},
        {"parameters", effect_parameter_map_to_json(effect.parameters)},
    });
  }
  return payload.dump();
}

std::optional<std::string> EngineInstance::effectPackageListJson() const {
  return m_effectPackageIndex.package_list_json();
}

std::optional<std::string> EngineInstance::effectDiagnosticsJson() const {
  return m_effectPackageIndex.diagnostics_json();
}

bool EngineInstance::setLayerProperties(std::uint32_t composition_id,
                                        std::uint32_t layer_id,
                                        const LayerTransform &transform,
                                        float opacity) {
  return m_projectSession.setLayerProperties(*m_renderer, composition_id,
                                             layer_id, transform, opacity);
}

bool EngineInstance::togglePropertyAnimation(std::uint32_t composition_id,
                                             std::uint32_t layer_id,
                                             PropertyDomain domain,
                                             std::uint32_t slot_index,
                                             std::uint32_t component_index,
                                             std::uint64_t effect_instance_id,
                                             std::string_view effect_parameter_id) {
  const bool changed = m_projectSession.togglePropertyAnimation(
      *m_renderer, composition_id, layer_id, domain, slot_index,
      component_index, effect_instance_id, effect_parameter_id);
  if (changed && domain == PropertyDomain::LayerAudio) {
    syncAudioPreviewState();
  }
  return changed;
}

bool EngineInstance::setPropertyKeyframe(std::uint32_t composition_id,
                                         std::uint32_t layer_id,
                                         PropertyDomain domain,
                                         std::uint32_t slot_index,
                                         std::uint32_t component_index,
                                         FrameTime frame, float value,
                                         std::uint64_t effect_instance_id,
                                         std::string_view effect_parameter_id) {
  const bool changed = m_projectSession.setPropertyKeyframe(
      *m_renderer, composition_id, layer_id, domain, slot_index,
      component_index, frame, value, effect_instance_id,
      effect_parameter_id);
  if (changed && domain == PropertyDomain::LayerAudio) {
    syncAudioPreviewState();
  }
  return changed;
}

bool EngineInstance::deletePropertyKeyframes(
    std::uint32_t composition_id, std::uint32_t layer_id, PropertyDomain domain,
    std::uint32_t slot_index, std::uint32_t component_index,
    const FrameTime *frames, std::size_t frame_count,
    std::uint64_t effect_instance_id, std::string_view effect_parameter_id) {
  const bool changed = m_projectSession.deletePropertyKeyframes(
      *m_renderer, composition_id, layer_id, domain, slot_index,
      component_index, frames, frame_count, effect_instance_id,
      effect_parameter_id);
  if (changed && domain == PropertyDomain::LayerAudio) {
    syncAudioPreviewState();
  }
  return changed;
}

bool EngineInstance::movePropertyKeyframes(
    std::uint32_t composition_id, std::uint32_t layer_id, PropertyDomain domain,
    std::uint32_t slot_index, std::uint32_t component_index,
    const FrameTime *frames, std::size_t frame_count, FrameTime frame_delta,
    std::uint64_t effect_instance_id, std::string_view effect_parameter_id) {
  const bool changed = m_projectSession.movePropertyKeyframes(
      *m_renderer, composition_id, layer_id, domain, slot_index,
      component_index, frames, frame_count, frame_delta, effect_instance_id,
      effect_parameter_id);
  if (changed && domain == PropertyDomain::LayerAudio) {
    syncAudioPreviewState();
  }
  return changed;
}

bool EngineInstance::setPropertyKeyframeInterpolation(
    std::uint32_t composition_id, std::uint32_t layer_id, PropertyDomain domain,
    std::uint32_t slot_index, std::uint32_t component_index,
    const FrameTime *frames, std::size_t frame_count,
    AnimationInterpolationMode interpolation, std::uint64_t effect_instance_id,
    std::string_view effect_parameter_id) {
  const bool changed = m_projectSession.setPropertyKeyframeInterpolation(
      *m_renderer, composition_id, layer_id, domain, slot_index,
      component_index, frames, frame_count, interpolation,
      effect_instance_id, effect_parameter_id);
  if (changed && domain == PropertyDomain::LayerAudio) {
    syncAudioPreviewState();
  }
  return changed;
}

bool EngineInstance::setPropertyKeyframeTangents(
    std::uint32_t composition_id, std::uint32_t layer_id, PropertyDomain domain,
    std::uint32_t slot_index, std::uint32_t component_index,
    const FrameTime *frames, std::size_t frame_count,
    AnimationTangentMode in_tangent_mode, AnimationTangentMode out_tangent_mode,
    float in_tangent_slope, float out_tangent_slope,
    float in_tangent_frame_delta, float out_tangent_frame_delta,
    std::uint64_t effect_instance_id, std::string_view effect_parameter_id) {
  const bool changed = m_projectSession.setPropertyKeyframeTangents(
      *m_renderer, composition_id, layer_id, domain, slot_index,
      component_index, frames, frame_count, in_tangent_mode, out_tangent_mode,
      in_tangent_slope, out_tangent_slope, in_tangent_frame_delta,
      out_tangent_frame_delta, effect_instance_id, effect_parameter_id);
  if (changed && domain == PropertyDomain::LayerAudio) {
    syncAudioPreviewState();
  }
  return changed;
}

bool EngineInstance::deleteLayer(std::uint32_t composition_id,
                                 std::uint32_t layer_id) {
  const bool deleted =
      m_projectSession.deleteLayer(*m_renderer, composition_id, layer_id);
  if (deleted && hasActiveProject() &&
      m_projectSession.document().active_composition_id == composition_id) {
    syncAudioPreviewState();
  }
  return deleted;
}

bool EngineInstance::deleteLayerForUndo(
    std::uint32_t composition_id, std::uint32_t layer_id,
    std::vector<std::uint8_t> *out_snapshot) {
  return m_projectSession.deleteLayerForUndo(*m_renderer, composition_id,
                                             layer_id, out_snapshot);
}

bool EngineInstance::deleteCompositionForUndo(
    std::uint32_t composition_id, std::vector<std::uint8_t> *out_snapshot) {
  return m_projectSession.deleteCompositionForUndo(*m_renderer, composition_id,
                                                   out_snapshot);
}

bool EngineInstance::consumeBrushStrokeUndoSnapshot(
    std::vector<std::uint8_t> *out_snapshot) {
  return m_projectSession.consumeBrushStrokeUndoSnapshot(out_snapshot);
}

bool EngineInstance::undoBrushStroke(
    const std::vector<std::uint8_t> &snapshot) {
  return applyUndoEntry(snapshot, true);
}

bool EngineInstance::redoBrushStroke(
    const std::vector<std::uint8_t> &snapshot) {
  return applyUndoEntry(snapshot, false);
}

bool EngineInstance::releaseBrushStrokeUndoSnapshot(
    const std::vector<std::uint8_t> &snapshot) {
  return releaseUndoEntry(snapshot);
}

bool EngineInstance::applyUndoEntry(
    const std::vector<std::uint8_t> &token_payload, bool restore_before_state) {
  return m_projectSession.applyUndoEntry(*m_renderer, token_payload,
                                         restore_before_state);
}

bool EngineInstance::releaseUndoEntry(
    const std::vector<std::uint8_t> &token_payload) {
  return m_projectSession.releaseUndoEntry(token_payload);
}

bool EngineInstance::applyNativeUndoToken(
    const std::vector<std::uint8_t> &token_payload, bool restore_before_state) {
  return applyUndoEntry(token_payload, restore_before_state);
}

bool EngineInstance::releaseNativeUndoToken(
    const std::vector<std::uint8_t> &token_payload) {
  return releaseUndoEntry(token_payload);
}

bool EngineInstance::captureStructuralUndoToken(
    std::vector<std::uint8_t> *out_token) {
  return m_projectSession.captureStructuralUndoToken(out_token);
}

bool EngineInstance::moveLayer(std::uint32_t composition_id,
                               std::uint32_t layer_id,
                               std::uint32_t before_layer_id) {
  return m_projectSession.moveLayer(*m_renderer, composition_id, layer_id,
                                    before_layer_id);
}

bool EngineInstance::createBlankFrame(std::uint32_t composition_id,
                                      std::uint32_t layer_id, FrameTime frame) {
  return m_projectSession.createBlankFrame(*m_renderer, composition_id,
                                           layer_id, frame);
}

bool EngineInstance::createBlankFrameForUndo(
    std::uint32_t composition_id, std::uint32_t layer_id, FrameTime frame,
    std::vector<std::uint8_t> *out_snapshot_pair) {
  return m_projectSession.createBlankFrameForUndo(
      *m_renderer, composition_id, layer_id, frame, out_snapshot_pair);
}

bool EngineInstance::insertHoldFrameForUndo(
    std::uint32_t composition_id, std::uint32_t layer_id, FrameTime frame,
    std::vector<std::uint8_t> *out_token) {
  return m_projectSession.insertHoldFrameForUndo(*m_renderer, composition_id,
                                                 layer_id, frame, out_token);
}

bool EngineInstance::clearExposureForUndo(
    std::uint32_t composition_id, std::uint32_t layer_id, FrameTime frame,
    std::vector<std::uint8_t> *out_token) {
  return m_projectSession.clearExposureForUndo(*m_renderer, composition_id,
                                               layer_id, frame, out_token);
}

bool EngineInstance::setRasterExposureFrameRangeForUndo(
    std::uint32_t composition_id, std::uint32_t layer_id,
    FrameIndex original_start, FrameRange frame_range,
    std::vector<std::uint8_t> *out_token) {
  return m_projectSession.setRasterExposureFrameRangeForUndo(
      *m_renderer, composition_id, layer_id, original_start, frame_range,
      out_token);
}

bool EngineInstance::batchEditRasterExposuresForUndo(
    std::uint32_t composition_id, RasterCelEditOperation operation,
    const RasterCelEditSpan *spans, std::size_t span_count,
    std::vector<std::uint8_t> *out_token) {
  return m_projectSession.batchEditRasterExposuresForUndo(
      *m_renderer, composition_id, operation, spans, span_count, out_token);
}

bool EngineInstance::duplicateDrawing(std::uint32_t composition_id,
                                      std::uint32_t layer_id, FrameTime frame) {
  return m_projectSession.duplicateDrawing(*m_renderer, composition_id,
                                           layer_id, frame);
}

bool EngineInstance::duplicateDrawingForUndo(
    std::uint32_t composition_id, std::uint32_t layer_id, FrameTime frame,
    std::vector<std::uint8_t> *out_snapshot_pair) {
  return m_projectSession.duplicateDrawingForUndo(
      *m_renderer, composition_id, layer_id, frame, out_snapshot_pair);
}

bool EngineInstance::createFrameReference(std::uint32_t composition_id,
                                          std::uint32_t layer_id,
                                          FrameTime frame,
                                          DrawingId drawing_id) {
  return m_projectSession.createFrameReference(*m_renderer, composition_id,
                                               layer_id, frame, drawing_id);
}

bool EngineInstance::insertHoldFrame(std::uint32_t composition_id,
                                     std::uint32_t layer_id, FrameTime frame) {
  return m_projectSession.insertHoldFrame(*m_renderer, composition_id, layer_id,
                                          frame);
}

bool EngineInstance::clearExposure(std::uint32_t composition_id,
                                   std::uint32_t layer_id, FrameTime frame) {
  return m_projectSession.clearExposure(*m_renderer, composition_id, layer_id,
                                        frame);
}

bool EngineInstance::setRasterExposureFrameRange(std::uint32_t composition_id,
                                                 std::uint32_t layer_id,
                                                 FrameIndex original_start,
                                                 FrameRange frame_range) {
  return m_projectSession.setRasterExposureFrameRange(
      *m_renderer, composition_id, layer_id, original_start, frame_range);
}

bool EngineInstance::batchEditRasterExposures(std::uint32_t composition_id,
                                              RasterCelEditOperation operation,
                                              const RasterCelEditSpan *spans,
                                              std::size_t span_count) {
  return m_projectSession.batchEditRasterExposures(
      *m_renderer, composition_id, operation, spans, span_count);
}

bool EngineInstance::getRasterPayloadLibrary(
    std::vector<RasterPayloadDescriptor> *out_payloads) const {
  return m_projectSession.getRasterPayloadLibrary(out_payloads);
}

bool EngineInstance::deleteRasterPayloadReferences(DrawingId drawing_id) {
  return m_projectSession.deleteRasterPayloadReferences(*m_renderer,
                                                        drawing_id);
}

bool EngineInstance::deleteUnusedRasterPayloads() {
  return m_projectSession.deleteUnusedRasterPayloads(*m_renderer);
}

bool EngineInstance::setOnionSkinSettings(std::uint32_t composition_id,
                                          const OnionSkinSettings &settings) {
  return m_projectSession.setOnionSkinSettings(*m_renderer, composition_id,
                                               settings);
}

bool EngineInstance::setPaintLayerExposureOptions(
    std::uint32_t composition_id, std::uint32_t layer_id,
    ExposureCreationMode creation_mode, std::uint32_t fixed_exposure_length,
    PrePostBehavior pre_behavior, PrePostBehavior post_behavior) {
  return m_projectSession.setPaintLayerExposureOptions(
      *m_renderer, composition_id, layer_id, creation_mode,
      fixed_exposure_length, pre_behavior, post_behavior);
}

const BrushSettings *EngineInstance::getBrushSettings() const {
  return m_renderer->getBrushSettings();
}

void EngineInstance::setBrushSettings(const BrushSettings &settings) {
  m_renderer->setBrushSettings(settings);
}

int EngineInstance::applyBrushSettings(const BrushSettings &settings) {
  return m_renderer->applyBrushSettings(settings);
}

bool EngineInstance::loadBrushPreset(const std::string &preset_name) {
  return m_renderer->loadBrushPreset(preset_name);
}

} // namespace AnimationAPP
