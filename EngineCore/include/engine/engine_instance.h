#pragma once

#include "audio/audio_preview_player.h"
#include "engine_api.h"
#include "io/media/codec_capability_probe.h"
#include "io/media/hardware_capability_cache.h"
#include "io/media/media_export_session.h"
#include "project/effect_package_index.h"
#include "project/renderer_project_session.h"
#include "rendering/renderer.h"

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace AnimationAPP {

class Renderer;

class EngineInstance {
public:
  static std::unique_ptr<EngineInstance> create(const EngineInitParams *params);

  EngineInstance();
  ~EngineInstance();

  EngineInstance(const EngineInstance &) = delete;
  EngineInstance &operator=(const EngineInstance &) = delete;

  EngineInstance(EngineInstance &&) = delete;
  EngineInstance &operator=(EngineInstance &&) = delete;

  bool initEngine(const EngineInitParams *params);
  void shutdown();
  media::HardwareCapsStartupResult
  initializeHardwareCapabilities(bool manual_reset_requested);

  Renderer &renderer();
  const Renderer &renderer() const;
  RendererProjectSession &projectSession() { return m_projectSession; }
  const RendererProjectSession &projectSession() const {
    return m_projectSession;
  }

  void setViewport(int x, int y, int width, int height);
  bool setViewportCameraContext(const EngineViewportCameraContext &context);
  bool panViewportByOutput(double output_dx, double output_dy);
  bool zoomViewportAtOutput(double anchor_output_x, double anchor_output_y,
                            double zoom_factor);
  bool resetViewportCamera();
  bool setViewportActualSize();
  bool setViewportSamplingMode(ViewportSamplingMode mode);
  bool setViewportProxyLevel(RasterProxyLevel level);
  void setTransparencyBackground(TransparencyBackgroundMode mode, float r,
                                 float g, float b);
  bool
  setTransformOverlaySettings(const EngineTransformOverlaySettings &settings);
  bool
  pickViewportTransformTarget(float x, float y,
                              EngineViewportTransformPickResult *out_result);
  bool
  getViewportCameraSnapshot(EngineViewportCameraSnapshot *out_snapshot) const;
  bool readPixels(void *dst, int stride);
  bool readPixels(void *dst, int stride,
                  const ReadbackPboMetadata &queued_metadata,
                  ReadbackPboMetadata *out_published_metadata,
                  bool allow_frame_drop = false);
  bool presentOutputToCurrentSurface(int surface_width, int surface_height);
  void setPreviewFrameDropPolicy(bool allow_frame_drop);
  void setPreviewPlaybackActive(bool active);
  int viewportWidth() const;
  int viewportHeight() const;
  std::uint32_t activeCompositionId() const;
  std::int64_t activeFrameIndex() const;
  bool
  activeCompositionFrameIntervalUs(std::uint64_t *out_frame_interval_us) const;
  bool hasPendingPresentationReadback() const;
  bool hasActiveProject() const;
  bool needsContinuousRendering() const;
  RenderFrameResult renderFrame(bool force_present = true);
  void requestCompositionRender();
  void requestOverlayRender();
  bool renderRasterPayloadThumbnailRgba8(
      const EngineRasterPayloadThumbnailRequest &request,
      std::uint8_t *out_pixels, std::size_t out_pixel_bytes,
      EngineRasterPayloadThumbnailResult *out_result);
  bool
  getMediaExportCapabilities(EngineMediaExportCapabilities *out_capabilities,
                             EngineMediaExportCapability *out_entries,
                             std::uint32_t entry_capacity) const;
  const media::HardwareCapabilities *hardwareCapabilities() const;
  std::optional<media::HardwareCapabilities>
  hardwareCapabilitiesSnapshot() const;
  void setHardwareCapabilities(media::HardwareCapabilities caps);
  media::HardwareCapsStartupResult reprobeHardwareCapabilities();
  bool pollHardwareCapsProgress(EngineHardwareCapsProgress *out_progress) const;
  bool startMediaExport(const EngineMediaExportRequest &request,
                        std::string *out_error);
  bool pollMediaExport(EngineMediaExportProgress *out_progress);
  bool isMediaExportActive() const;
  bool isDocumentMutationAllowed() const { return !isMediaExportActive(); }
  bool initializeAudioPlayback();
  void shutdownAudioPlayback();
  bool startPreviewAudioIfAudible(bool *out_started);
  void playAudioFrom(double timeline_seconds);
  void pauseAudio();
  void stopAudio();
  void seekAudio(double timeline_seconds);
  AudioPlaybackStatus queryAudioPlaybackStatus() const;
  bool syncPreviewFrameToAudioClock(bool *out_frame_changed);
  bool advancePlaybackFrames(std::uint32_t frame_count);
  bool renderFrameToCurrentSurface(int force_present);
  bool handlePointer(const EnginePointerEvent &event);
  PaintLayerRuntime *getActivePaintLayerRuntime();

  bool createProject(const CompositionCreateParams &settings);
  bool getProjectSnapshot(EngineProjectSnapshot *out_snapshot,
                          EngineCompositionSummary *out_compositions,
                          std::uint32_t composition_capacity) const;
  bool saveProjectToFile(const std::string &path);
  bool loadProjectFromFile(const std::string &path);
  bool createComposition(const CompositionCreateParams &params,
                         std::uint32_t *out_composition_id);
  bool updateCompositionSettings(std::uint32_t composition_id,
                                 const CompositionCreateParams &settings);
  bool renameComposition(std::uint32_t composition_id, const std::string &name);
  bool deleteComposition(std::uint32_t composition_id);
  bool setDefaultComposition(std::uint32_t composition_id);
  bool createRasterLayer(std::uint32_t composition_id,
                         ExposureCreationMode creation_mode,
                         std::uint32_t label_slot, std::uint32_t *out_layer_id);
  bool createCompositionLayer(std::uint32_t parent_composition_id,
                              std::uint32_t source_composition_id,
                              std::uint32_t label_slot,
                              std::uint32_t *out_layer_id);
  bool createAdjustmentLayer(std::uint32_t composition_id,
                             std::uint32_t label_slot,
                             std::uint32_t *out_layer_id);
  bool createSolidLayer(std::uint32_t composition_id,
                        std::array<float, 4> rgba,
                        std::uint32_t label_slot, const std::string &name,
                        std::uint32_t *out_layer_id);
  bool setLayerSolidColor(std::uint32_t composition_id, std::uint32_t layer_id,
                          std::array<float, 4> rgba);
  bool importMediaFile(std::uint32_t composition_id, const std::string &path,
                       std::vector<ImportedMediaSource> *out_sources);
  bool importMediaFolder(std::uint32_t composition_id,
                         const std::string &folder_path,
                         std::vector<ImportedMediaSource> *out_sources);
  bool importMediaFiles(std::uint32_t composition_id,
                        const std::vector<std::string> &paths,
                        std::vector<ImportedMediaSource> *out_sources);
  bool removeImportedMedia(const MediaLayerContent &content,
                           bool match_source_type);
  bool importStillAsPaintLayer(std::uint32_t composition_id,
                               const std::string &path, FrameIndex start_frame,
                               std::uint32_t label_slot,
                               std::uint32_t *out_layer_id);
  bool importSequenceFolderAsPaintLayer(std::uint32_t composition_id,
                                        const std::string &folder_path,
                                        FrameIndex start_frame,
                                        std::uint32_t label_slot,
                                        std::uint32_t *out_layer_id);
  bool
  getImportedMediaSources(std::vector<ImportedMediaSource> *out_sources) const;
  bool getMissingMediaLayers(
      std::vector<MissingMediaLayerSummary> *out_layers) const;
  bool getTransform(std::uint32_t composition_id, std::uint32_t layer_id,
                    TransformTargetKind target_kind,
                    std::uint64_t source_instance_id,
                    LayerTransform *out_transform) const;
  bool setTransform(std::uint32_t composition_id, std::uint32_t layer_id,
                    TransformTargetKind target_kind,
                    std::uint64_t source_instance_id,
                    const LayerTransform &transform);
  bool resetTransform(std::uint32_t composition_id, std::uint32_t layer_id,
                      TransformTargetKind target_kind,
                      std::uint64_t source_instance_id);
  bool createMediaLayer(std::uint32_t composition_id,
                        const ImportedMediaSource &source,
                        FrameIndex start_frame,
                        std::uint32_t layer_duration_frames,
                        std::uint32_t label_slot, const std::string &name,
                        std::uint32_t *out_layer_id);
  bool createAudioLayer(std::uint32_t composition_id,
                        const AudioLayerContent &content, bool audio_enabled,
                        FrameIndex start_frame,
                        std::uint32_t layer_duration_frames,
                        std::uint32_t label_slot, const std::string &name,
                        std::uint32_t *out_layer_id);
  bool precomposeLayers(std::uint32_t parent_composition_id,
                        const std::uint32_t *layer_ids, std::size_t layer_count,
                        const std::string &name, std::uint32_t label_slot,
                        std::uint32_t *out_composition_id,
                        std::uint32_t *out_layer_id);
  bool setActiveComposition(std::uint32_t composition_id);
  bool setActiveLayer(std::uint32_t composition_id, std::uint32_t layer_id);
  bool setActiveFrame(std::uint32_t composition_id, FrameTime frame);
  bool getCompositionLayers(std::uint32_t composition_id,
                            EngineCompositionLayerList *out_list,
                            EngineLayerSummary *out_layers,
                            std::uint32_t layer_capacity) const;
  bool getLayerMaskSlots(std::uint32_t composition_id, std::uint32_t layer_id,
                         EngineLayerMaskList *out_list,
                         EngineLayerMaskSlotSummary *out_slots,
                         std::uint32_t slot_capacity) const;
  bool assignLayerMask(std::uint32_t composition_id,
                       std::uint32_t target_layer_id,
                       std::uint32_t source_layer_id,
                       std::uint64_t preferred_slot_id);
  bool removeLayerMask(std::uint32_t composition_id,
                       std::uint32_t target_layer_id, std::uint64_t slot_id);
  bool setLayerMaskEnabled(std::uint32_t composition_id,
                           std::uint32_t target_layer_id, std::uint64_t slot_id,
                           bool enabled);
  bool setLayerMaskInverted(std::uint32_t composition_id,
                            std::uint32_t target_layer_id,
                            std::uint64_t slot_id, bool inverted);
  bool setLayerMaskMode(std::uint32_t composition_id,
                        std::uint32_t target_layer_id, std::uint64_t slot_id,
                        LayerMaskMode mode);
  bool setLayerMaskOpacity(std::uint32_t composition_id,
                           std::uint32_t target_layer_id, std::uint64_t slot_id,
                           float opacity);
  bool setLayerMaskFeather(std::uint32_t composition_id,
                           std::uint32_t target_layer_id, std::uint64_t slot_id,
                           float feather_radius);
  bool reorderLayerMask(std::uint32_t composition_id,
                        std::uint32_t target_layer_id, std::uint64_t slot_id,
                        std::uint64_t before_slot_id);
  bool getCompositionTimeline(
      std::uint32_t composition_id, EngineCompositionTimeline *out_timeline,
      EngineRasterLayerTimeline *out_layers, std::uint32_t layer_capacity,
      EngineExposureSpanSummary *out_exposures, std::uint32_t exposure_capacity,
      EngineAnimatedPropertyGroup *out_property_groups,
      std::uint32_t property_group_capacity,
      EngineAnimatedPropertyChannel *out_property_channels,
      std::uint32_t property_channel_capacity,
      EngineAnimationKeyframeSummary *out_keyframes,
      std::uint32_t keyframe_capacity) const;
  bool renameLayer(std::uint32_t composition_id, std::uint32_t layer_id,
                   const std::string &name);
  bool setLayerLabelSlot(std::uint32_t composition_id, std::uint32_t layer_id,
                         std::uint32_t label_slot);
  bool setLayerVisible(std::uint32_t composition_id, std::uint32_t layer_id,
                       bool visible);
  bool setLayerAudioEnabled(std::uint32_t composition_id,
                            std::uint32_t layer_id, bool audio_enabled);
  bool setLayerFrameRange(std::uint32_t composition_id, std::uint32_t layer_id,
                          FrameRange frame_range);
  bool getAudioLayerProperties(std::uint32_t composition_id,
                               std::uint32_t layer_id,
                               AudioLayerContent *out_content,
                               bool *out_audio_enabled = nullptr) const;
  bool setAudioLayerProperties(std::uint32_t composition_id,
                               std::uint32_t layer_id, float gain, float pan,
                               bool audio_enabled, bool solo);
  bool setLayerBlendMode(std::uint32_t composition_id, std::uint32_t layer_id,
                         BlendMode blend_mode);
  bool addLayerEffect(std::uint32_t composition_id, std::uint32_t layer_id,
                      const std::string &package_id,
                      const std::string &version,
                      const std::string &parameters_json, bool enabled,
                      std::uint64_t *out_effect_instance_id,
                      std::string *out_error = nullptr);
  bool updateLayerEffect(std::uint32_t composition_id,
                         std::uint32_t layer_id,
                         std::uint64_t effect_instance_id,
                         const std::string &parameters_json,
                         std::string *out_error = nullptr);
  bool removeLayerEffect(std::uint32_t composition_id,
                         std::uint32_t layer_id,
                         std::uint64_t effect_instance_id);
  bool reorderLayerEffect(std::uint32_t composition_id,
                          std::uint32_t layer_id,
                          std::uint64_t effect_instance_id,
                          std::uint32_t to_effect_index);
  bool setLayerEffectEnabled(std::uint32_t composition_id,
                             std::uint32_t layer_id,
                             std::uint64_t effect_instance_id, bool enabled);
  std::optional<std::string>
  getLayerEffectStackJson(std::uint32_t composition_id,
                          std::uint32_t layer_id) const;
  std::optional<std::string> effectPackageListJson() const;
  std::optional<std::string> effectDiagnosticsJson() const;
  bool setLayerProperties(std::uint32_t composition_id, std::uint32_t layer_id,
                          const LayerTransform &transform, float opacity);
  bool togglePropertyAnimation(std::uint32_t composition_id,
                               std::uint32_t layer_id, PropertyDomain domain,
                               std::uint32_t slot_index,
                               std::uint32_t component_index,
                               std::uint64_t effect_instance_id = 0u,
                               std::string_view effect_parameter_id = {});
  bool setPropertyKeyframe(std::uint32_t composition_id, std::uint32_t layer_id,
                           PropertyDomain domain, std::uint32_t slot_index,
                           std::uint32_t component_index, FrameTime frame,
                           float value,
                           std::uint64_t effect_instance_id = 0u,
                           std::string_view effect_parameter_id = {});
  bool deletePropertyKeyframes(std::uint32_t composition_id,
                               std::uint32_t layer_id, PropertyDomain domain,
                               std::uint32_t slot_index,
                               std::uint32_t component_index,
                               const FrameTime *frames,
                               std::size_t frame_count,
                               std::uint64_t effect_instance_id = 0u,
                               std::string_view effect_parameter_id = {});
  bool movePropertyKeyframes(std::uint32_t composition_id,
                             std::uint32_t layer_id, PropertyDomain domain,
                             std::uint32_t slot_index,
                             std::uint32_t component_index,
                             const FrameTime *frames, std::size_t frame_count,
                             FrameTime frame_delta,
                             std::uint64_t effect_instance_id = 0u,
                             std::string_view effect_parameter_id = {});
  bool setPropertyKeyframeInterpolation(
      std::uint32_t composition_id, std::uint32_t layer_id,
      PropertyDomain domain, std::uint32_t slot_index,
      std::uint32_t component_index, const FrameTime *frames,
      std::size_t frame_count, AnimationInterpolationMode interpolation,
      std::uint64_t effect_instance_id = 0u,
      std::string_view effect_parameter_id = {});
  bool setPropertyKeyframeTangents(
      std::uint32_t composition_id, std::uint32_t layer_id,
      PropertyDomain domain, std::uint32_t slot_index,
      std::uint32_t component_index, const FrameTime *frames,
      std::size_t frame_count, AnimationTangentMode in_tangent_mode,
      AnimationTangentMode out_tangent_mode, float in_tangent_slope,
      float out_tangent_slope, float in_tangent_frame_delta,
      float out_tangent_frame_delta, std::uint64_t effect_instance_id = 0u,
      std::string_view effect_parameter_id = {});
  bool deleteLayer(std::uint32_t composition_id, std::uint32_t layer_id);
  bool deleteLayerForUndo(std::uint32_t composition_id, std::uint32_t layer_id,
                          std::vector<std::uint8_t> *out_snapshot);
  bool deleteCompositionForUndo(std::uint32_t composition_id,
                                std::vector<std::uint8_t> *out_snapshot);
  bool consumeBrushStrokeUndoSnapshot(std::vector<std::uint8_t> *out_snapshot);
  bool undoBrushStroke(const std::vector<std::uint8_t> &snapshot);
  bool redoBrushStroke(const std::vector<std::uint8_t> &snapshot);
  bool
  releaseBrushStrokeUndoSnapshot(const std::vector<std::uint8_t> &snapshot);
  bool applyUndoEntry(const std::vector<std::uint8_t> &token_payload,
                      bool restore_before_state);
  bool releaseUndoEntry(const std::vector<std::uint8_t> &token_payload);
  bool applyNativeUndoToken(const std::vector<std::uint8_t> &token_payload,
                            bool restore_before_state);
  bool releaseNativeUndoToken(const std::vector<std::uint8_t> &token_payload);
  bool captureStructuralUndoToken(std::vector<std::uint8_t> *out_token);
  bool moveLayer(std::uint32_t composition_id, std::uint32_t layer_id,
                 std::uint32_t before_layer_id);
  bool createBlankFrame(std::uint32_t composition_id, std::uint32_t layer_id,
                        FrameTime frame);
  bool createBlankFrameForUndo(std::uint32_t composition_id,
                               std::uint32_t layer_id, FrameTime frame,
                               std::vector<std::uint8_t> *out_snapshot_pair);
  bool insertHoldFrameForUndo(std::uint32_t composition_id,
                              std::uint32_t layer_id, FrameTime frame,
                              std::vector<std::uint8_t> *out_token);
  bool clearExposureForUndo(std::uint32_t composition_id,
                            std::uint32_t layer_id, FrameTime frame,
                            std::vector<std::uint8_t> *out_token);
  bool setRasterExposureFrameRangeForUndo(std::uint32_t composition_id,
                                          std::uint32_t layer_id,
                                          FrameIndex original_start,
                                          FrameRange frame_range,
                                          std::vector<std::uint8_t> *out_token);
  bool batchEditRasterExposuresForUndo(std::uint32_t composition_id,
                                       RasterCelEditOperation operation,
                                       const RasterCelEditSpan *spans,
                                       std::size_t span_count,
                                       std::vector<std::uint8_t> *out_token);
  bool duplicateDrawing(std::uint32_t composition_id, std::uint32_t layer_id,
                        FrameTime frame);
  bool duplicateDrawingForUndo(std::uint32_t composition_id,
                               std::uint32_t layer_id, FrameTime frame,
                               std::vector<std::uint8_t> *out_snapshot_pair);
  bool createFrameReference(std::uint32_t composition_id,
                            std::uint32_t layer_id, FrameTime frame,
                            DrawingId drawing_id);
  bool insertHoldFrame(std::uint32_t composition_id, std::uint32_t layer_id,
                       FrameTime frame);
  bool clearExposure(std::uint32_t composition_id, std::uint32_t layer_id,
                     FrameTime frame);
  bool setRasterExposureFrameRange(std::uint32_t composition_id,
                                   std::uint32_t layer_id,
                                   FrameIndex original_start,
                                   FrameRange frame_range);
  bool batchEditRasterExposures(std::uint32_t composition_id,
                                RasterCelEditOperation operation,
                                const RasterCelEditSpan *spans,
                                std::size_t span_count);
  bool getRasterPayloadLibrary(
      std::vector<RasterPayloadDescriptor> *out_payloads) const;
  bool deleteRasterPayloadReferences(DrawingId drawing_id);
  bool deleteUnusedRasterPayloads();
  bool setOnionSkinSettings(std::uint32_t composition_id,
                            const OnionSkinSettings &settings);
  bool setPaintLayerExposureOptions(std::uint32_t composition_id,
                                    std::uint32_t layer_id,
                                    ExposureCreationMode creation_mode,
                                    std::uint32_t fixed_exposure_length,
                                    PrePostBehavior pre_behavior,
                                    PrePostBehavior post_behavior);
  const BrushSettings *getBrushSettings() const;
  void setBrushSettings(const BrushSettings &settings);
  int applyBrushSettings(const BrushSettings &settings);
  bool loadBrushPreset(const std::string &preset_name);

private:
  bool syncAudioPreviewState();

  RendererProjectSession m_projectSession;
  EffectPackageIndex m_effectPackageIndex;
  std::unique_ptr<Renderer> m_renderer;
  MediaExportSession m_media_export_session;
  AudioPreviewPlayer m_audio_preview_player;
  mutable std::mutex m_hardwareCapsMutex;
  std::optional<media::HardwareCapabilities> m_hardwareCaps;
  EngineHardwareCapsProgress m_hardwareCapsProgress =
      engine_hardware_caps_progress_defaults_v1();
  std::string m_hardwareCapsTestMediaDir;
  std::filesystem::path m_userEffectsPath;
};

} // namespace AnimationAPP
