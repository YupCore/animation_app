#pragma once

#include "audio/audio_mixer.h"
#include "engine_api.h"
#include "io/project/raster_payload_store.h"
#include "project/project_document.h"
#include "rendering/raster/brush_tool_state.h"
#include "rendering/raster/paint_edit_session.h"
#include "rendering/raster/raster_proxy_level.h"
#include "rendering/raster/raster_layer_runtime.h"
#include "rendering/visual_transform.h"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace AnimationAPP {

class Renderer;
class RendererBrushInput;
class EngineInstance;
class EffectPackageIndex;

struct BrushStrokeHistoryEntry {
  std::uint64_t id = 0u;
  std::uint64_t generation = 0u;
  std::uint32_t composition_id = 0u;
  std::uint32_t layer_id = 0u;
  DrawingId drawing_id = kInvalidDrawingId;
  std::uint32_t layer_width = 0u;
  std::uint32_t layer_height = 0u;
  std::uint32_t brush_type = 0u;
  std::string label;
  std::vector<PaintStrokeTileChange> tiles;
};

enum class NativeUndoEntryKind : std::uint32_t {
  StructuralTimeline = 1u,
  PixelRuntime = 2u,
  BrushStroke = 3u,
};

struct NativeUndoPayloadTiles {
  RasterPayloadManifest manifest;
  std::vector<RasterPayloadTilePixels> tiles;
};

struct NativeUndoEntry {
  ProjectDocument before_document;
  ProjectDocument after_document;
  std::vector<NativeUndoPayloadTiles> before_payloads;
  std::vector<NativeUndoPayloadTiles> after_payloads;
};

struct RendererUndoEntry {
  std::uint64_t id = 0u;
  std::uint64_t generation = 0u;
  NativeUndoEntryKind kind = NativeUndoEntryKind::StructuralTimeline;
  std::string label;
  bool pending_consume = false;
  std::optional<BrushStrokeHistoryEntry> stroke;
  std::optional<NativeUndoEntry> document;
};

struct MissingMediaLayerSummary {
  std::uint32_t composition_id = 0u;
  std::uint32_t layer_id = 0u;
  std::string layer_name;
  std::string source_uri;
};

struct RendererProjectSessionMemoryStats {
  RasterRuntimeResidencyStats residency;
  RasterPayloadStoreIoStats payload_store;
};

class RendererProjectSession {
public:
  RendererProjectSession() = default;
  ~RendererProjectSession();

  RendererProjectSession(const RendererProjectSession &) = delete;
  RendererProjectSession &operator=(const RendererProjectSession &) = delete;

  RendererProjectSession(RendererProjectSession &&) = default;
  RendererProjectSession &operator=(RendererProjectSession &&) = default;

  void shutdown();

  bool hasActiveProject() const { return m_hasActiveProject; }
  ProjectDocument &document() { return m_projectDocument; }
  const ProjectDocument &document() const { return m_projectDocument; }
  RasterLayerRuntimeTable &rasterLayerRuntimes() {
    return m_rasterLayerRuntimes;
  }
  const RasterLayerRuntimeTable &rasterLayerRuntimes() const {
    return m_rasterLayerRuntimes;
  }
  BrushToolState &brushToolState() { return m_brushToolState; }
  const BrushToolState &brushToolState() const { return m_brushToolState; }
  const std::string &payloadSessionIdentity() const {
    return m_payloadSessionIdentity;
  }
  RendererProjectSessionMemoryStats memoryStats() const {
    return RendererProjectSessionMemoryStats{
        m_rasterLayerRuntimes.residencyStats(),
        m_payloadSessionStore.stats(),
    };
  }

private:
  friend class EngineInstance;
  friend class Renderer;
  friend class RendererBrushInput;

  struct SessionRestorePoint {
    ProjectDocument document;
    RasterLayerRuntimeTable runtimes;
    PaintEditSession edit_session;
    bool content_dirty = false;

    void restore(RendererProjectSession &session, Renderer &renderer) &&;
  };

  void clearUndoStore();
  void evictOldestBrushUndoEntry();
  bool prepareFreshPayloadSessionStore(
      RasterPayloadStore* out_store,
      std::string* out_session_identity) const;
  bool ensurePayloadSessionStore();
  void clearPayloadSessionStore();
  bool syncRuntimePayloadToSessionStore(DrawingId drawing_id,
                                        std::uint32_t width,
                                        std::uint32_t height);
  bool syncRuntimePayloadTilesToSessionStore(
      DrawingId drawing_id,
      std::uint32_t width,
      std::uint32_t height,
      const std::vector<RasterTileCoord> &changed_tiles);
  bool ensureRuntimePayloadHydratedFromSessionStore(
      DrawingId drawing_id,
      std::uint32_t width,
      std::uint32_t height);
  bool ensureRuntimePayloadRectHydratedFromSessionStore(
      DrawingId drawing_id,
      std::uint32_t width,
      std::uint32_t height,
      RasterIntRect layer_rect);
  bool ensureRuntimeProxyHydratedFromSessionStore(
      DrawingId drawing_id,
      std::uint32_t width,
      std::uint32_t height,
      RasterProxyLevel proxy_level);
  bool hydrateCompositionFramePayloads(
      std::uint32_t composition_id,
      FrameTime frame,
      RasterProxyLevel proxy_level = RasterProxyLevel::Full);
  bool hydrateActiveWorkspacePayloadNeighborhood();
  bool hydrateThumbnailPayload(
      DrawingId drawing_id,
      RasterProxyLevel proxy_level);
  void primeRuntimePayloadResidencyFromSessionStore();
  bool deleteRuntimePayloadFromSessionStore(DrawingId drawing_id);
  bool syncRuntimePayloadProxiesToSessionStore(
      DrawingId drawing_id,
      std::uint32_t width,
      std::uint32_t height,
      const std::vector<RasterTileCoord>* changed_tiles = nullptr);
  bool enforceMemoryBudgets();
  bool flushAndReleaseEditWorkspace(DrawingId drawing_id);
  bool releaseInactiveEditWorkspaces();
  bool rebuildRuntimeViewForDocument(
      Renderer &renderer, RasterLayerRuntimeTable *transfer_source = nullptr);
  bool finalizeCommittedBrushStroke(Renderer &renderer,
                                    PaintLayerRuntime &active_runtime);
  static void markLayerPixelsChanged(Composition &composition, Layer &layer);
  static void markTimelineStructureChanged(Composition &composition);

  bool createProject(Renderer &renderer,
                     const CompositionCreateParams &settings);
  bool getProjectSnapshot(EngineProjectSnapshot *out_snapshot,
                          EngineCompositionSummary *out_compositions,
                          std::uint32_t composition_capacity) const;
  bool getCompositionLayers(std::uint32_t composition_id,
                            EngineCompositionLayerList *out_list,
                            EngineLayerSummary *out_layers,
                            std::uint32_t layer_capacity) const;
  bool getLayerMaskSlots(std::uint32_t composition_id, std::uint32_t layer_id,
                         EngineLayerMaskList *out_list,
                         EngineLayerMaskSlotSummary *out_slots,
                         std::uint32_t slot_capacity) const;
  bool assignLayerMask(Renderer &renderer, std::uint32_t composition_id,
                       std::uint32_t target_layer_id,
                       std::uint32_t source_layer_id,
                       std::uint64_t preferred_slot_id);
  bool removeLayerMask(Renderer &renderer, std::uint32_t composition_id,
                       std::uint32_t target_layer_id, std::uint64_t slot_id);
  bool setLayerMaskEnabled(Renderer &renderer, std::uint32_t composition_id,
                           std::uint32_t target_layer_id, std::uint64_t slot_id,
                           bool enabled);
  bool setLayerMaskInverted(Renderer &renderer, std::uint32_t composition_id,
                            std::uint32_t target_layer_id,
                            std::uint64_t slot_id, bool inverted);
  bool setLayerMaskMode(Renderer &renderer, std::uint32_t composition_id,
                        std::uint32_t target_layer_id, std::uint64_t slot_id,
                        LayerMaskMode mode);
  bool setLayerMaskOpacity(Renderer &renderer, std::uint32_t composition_id,
                           std::uint32_t target_layer_id, std::uint64_t slot_id,
                           float opacity);
  bool setLayerMaskFeather(Renderer &renderer, std::uint32_t composition_id,
                           std::uint32_t target_layer_id, std::uint64_t slot_id,
                           float feather_radius);
  bool reorderLayerMask(Renderer &renderer, std::uint32_t composition_id,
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
  bool updateCompositionSettings(Renderer &renderer,
                                 std::uint32_t composition_id,
                                 const CompositionCreateParams &settings);
  bool createComposition(Renderer &renderer,
                         const CompositionCreateParams &params,
                         std::uint32_t *out_composition_id);
  bool renameComposition(std::uint32_t composition_id, const std::string &name);
  bool deleteComposition(Renderer &renderer, std::uint32_t composition_id);
  bool setDefaultComposition(Renderer &renderer, std::uint32_t composition_id);
  bool createRasterLayer(Renderer &renderer, std::uint32_t composition_id,
                         ExposureCreationMode creation_mode,
                         std::uint32_t label_slot, std::uint32_t *out_layer_id);
  bool createCompositionLayer(Renderer &renderer,
                              std::uint32_t parent_composition_id,
                              std::uint32_t source_composition_id,
                              std::uint32_t label_slot,
                              std::uint32_t *out_layer_id);
  bool createAdjustmentLayer(Renderer &renderer, std::uint32_t composition_id,
                             std::uint32_t label_slot,
                             std::uint32_t *out_layer_id);
  bool createSolidLayer(Renderer &renderer, std::uint32_t composition_id,
                        std::array<float, 4> rgba,
                        std::uint32_t label_slot, const std::string &name,
                        std::uint32_t *out_layer_id);
  bool setLayerSolidColor(Renderer &renderer, std::uint32_t composition_id,
                          std::uint32_t layer_id, std::array<float, 4> rgba);
  bool importMediaFile(std::uint32_t composition_id, const std::string &path,
                       std::vector<ImportedMediaSource> *out_sources);
  bool importMediaFiles(std::uint32_t composition_id,
                        const std::vector<std::string> &paths,
                        std::vector<ImportedMediaSource> *out_sources);
  bool importMediaFolder(std::uint32_t composition_id,
                         const std::string &folder_path,
                         std::vector<ImportedMediaSource> *out_sources);
  bool removeImportedMedia(Renderer &renderer, const MediaLayerContent &content,
                           bool match_source_type);
  bool importStillAsPaintLayer(Renderer &renderer, std::uint32_t composition_id,
                               const std::string &path, FrameIndex start_frame,
                               std::uint32_t label_slot,
                               std::uint32_t *out_layer_id);
  bool importSequenceFolderAsPaintLayer(Renderer &renderer,
                                        std::uint32_t composition_id,
                                        const std::string &folder_path,
                                        FrameIndex start_frame,
                                        std::uint32_t label_slot,
                                        std::uint32_t *out_layer_id);
  bool
  getImportedMediaSources(std::vector<ImportedMediaSource> *out_sources) const;
  bool getMissingMediaLayers(
      std::vector<MissingMediaLayerSummary> *out_layers) const;

public:
  bool getAudioLayerMixItems(std::uint32_t composition_id,
                             std::vector<AudioLayerMixItem> *out_items) const;
  bool getTransform(std::uint32_t composition_id, std::uint32_t layer_id,
                    TransformTargetKind target_kind,
                    std::uint64_t source_instance_id,
                    LayerTransform *out_transform) const;
  bool setTransform(Renderer &renderer, std::uint32_t composition_id,
                    std::uint32_t layer_id, TransformTargetKind target_kind,
                    std::uint64_t source_instance_id,
                    const LayerTransform &transform);
  bool resetTransform(Renderer &renderer, std::uint32_t composition_id,
                      std::uint32_t layer_id, TransformTargetKind target_kind,
                      std::uint64_t source_instance_id);
  bool createMediaLayer(Renderer &renderer, std::uint32_t composition_id,
                        const ImportedMediaSource &source,
                        FrameIndex start_frame,
                        std::uint32_t layer_duration_frames,
                        std::uint32_t label_slot, const std::string &name,
                        std::uint32_t *out_layer_id);
  bool createAudioLayer(Renderer &renderer, std::uint32_t composition_id,
                        const AudioLayerContent &content, bool audio_enabled,
                        FrameIndex start_frame,
                        std::uint32_t layer_duration_frames,
                        std::uint32_t label_slot, const std::string &name,
                        std::uint32_t *out_layer_id);
  bool precomposeLayers(Renderer &renderer, std::uint32_t parent_composition_id,
                        const std::uint32_t *layer_ids, std::size_t layer_count,
                        const std::string &name, std::uint32_t label_slot,
                        std::uint32_t *out_composition_id,
                        std::uint32_t *out_layer_id);
  bool setActiveComposition(Renderer &renderer, std::uint32_t composition_id);
  bool setActiveLayer(Renderer &renderer, std::uint32_t composition_id,
                      std::uint32_t layer_id);
  bool renameLayer(std::uint32_t composition_id, std::uint32_t layer_id,
                   const std::string &name);
  bool setLayerLabelSlot(std::uint32_t composition_id, std::uint32_t layer_id,
                         std::uint32_t label_slot);
  bool setLayerVisible(Renderer &renderer, std::uint32_t composition_id,
                       std::uint32_t layer_id, bool visible);
  bool setLayerAudioEnabled(Renderer &renderer, std::uint32_t composition_id,
                            std::uint32_t layer_id, bool audio_enabled);
  bool setLayerFrameRange(Renderer &renderer, std::uint32_t composition_id,
                          std::uint32_t layer_id, FrameRange frame_range);
  bool getAudioLayerProperties(std::uint32_t composition_id,
                               std::uint32_t layer_id,
                               AudioLayerContent *out_content,
                               bool *out_audio_enabled = nullptr) const;
  bool setAudioLayerProperties(Renderer &renderer, std::uint32_t composition_id,
                               std::uint32_t layer_id, float gain, float pan,
                               bool audio_enabled, bool solo);
  bool setLayerBlendMode(Renderer &renderer, std::uint32_t composition_id,
                         std::uint32_t layer_id, BlendMode blend_mode);
  bool addLayerEffect(Renderer &renderer, std::uint32_t composition_id,
                      std::uint32_t layer_id, const Effect &effect,
                      std::uint64_t *out_effect_instance_id);
  bool updateLayerEffect(Renderer &renderer, std::uint32_t composition_id,
                         std::uint32_t layer_id,
                         std::uint64_t effect_instance_id,
                         const EffectParameterMap &parameters);
  bool removeLayerEffect(Renderer &renderer, std::uint32_t composition_id,
                         std::uint32_t layer_id,
                         std::uint64_t effect_instance_id);
  bool reorderLayerEffect(Renderer &renderer, std::uint32_t composition_id,
                           std::uint32_t layer_id,
                           std::uint64_t effect_instance_id,
                           std::uint32_t to_effect_index);
  bool setLayerEffectEnabled(Renderer &renderer, std::uint32_t composition_id,
                              std::uint32_t layer_id,
                              std::uint64_t effect_instance_id, bool enabled);
  bool getLayerEffectStack(std::uint32_t composition_id,
                           std::uint32_t layer_id,
                           std::vector<Effect> *out_effects) const;

private:
  bool setLayerProperties(Renderer &renderer, std::uint32_t composition_id,
                          std::uint32_t layer_id,
                          const LayerTransform &transform, float opacity);
  bool togglePropertyAnimation(Renderer &renderer, std::uint32_t composition_id,
                               std::uint32_t layer_id, PropertyDomain domain,
                               std::uint32_t slot_index,
                               std::uint32_t component_index,
                               std::uint64_t effect_instance_id = 0u,
                               std::string_view effect_parameter_id = {});
  bool setPropertyKeyframe(Renderer &renderer, std::uint32_t composition_id,
                           std::uint32_t layer_id, PropertyDomain domain,
                           std::uint32_t slot_index,
                           std::uint32_t component_index, FrameTime frame,
                           float value,
                           std::uint64_t effect_instance_id = 0u,
                           std::string_view effect_parameter_id = {});
  bool deletePropertyKeyframes(Renderer &renderer, std::uint32_t composition_id,
                               std::uint32_t layer_id, PropertyDomain domain,
                               std::uint32_t slot_index,
                               std::uint32_t component_index,
                               const FrameTime *frames,
                               std::size_t frame_count,
                               std::uint64_t effect_instance_id = 0u,
                               std::string_view effect_parameter_id = {});
  bool movePropertyKeyframes(Renderer &renderer, std::uint32_t composition_id,
                             std::uint32_t layer_id, PropertyDomain domain,
                             std::uint32_t slot_index,
                             std::uint32_t component_index,
                             const FrameTime *frames, std::size_t frame_count,
                             FrameTime frame_delta,
                             std::uint64_t effect_instance_id = 0u,
                             std::string_view effect_parameter_id = {});
  bool setPropertyKeyframeInterpolation(
      Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
      PropertyDomain domain, std::uint32_t slot_index,
      std::uint32_t component_index, const FrameTime *frames,
      std::size_t frame_count, AnimationInterpolationMode interpolation,
      std::uint64_t effect_instance_id = 0u,
      std::string_view effect_parameter_id = {});
  bool setPropertyKeyframeTangents(
      Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
      PropertyDomain domain, std::uint32_t slot_index,
      std::uint32_t component_index, const FrameTime *frames,
      std::size_t frame_count, AnimationTangentMode in_tangent_mode,
      AnimationTangentMode out_tangent_mode, float in_tangent_slope,
      float out_tangent_slope, float in_tangent_frame_delta,
      float out_tangent_frame_delta, std::uint64_t effect_instance_id = 0u,
      std::string_view effect_parameter_id = {});
  bool deleteLayer(Renderer &renderer, std::uint32_t composition_id,
                   std::uint32_t layer_id);
  bool deleteLayerForUndo(Renderer &renderer, std::uint32_t composition_id,
                          std::uint32_t layer_id,
                          std::vector<std::uint8_t> *out_snapshot);
  bool deleteCompositionForUndo(Renderer &renderer,
                                std::uint32_t composition_id,
                                std::vector<std::uint8_t> *out_snapshot);
  bool consumeBrushStrokeUndoSnapshot(std::vector<std::uint8_t> *out_snapshot);
  bool undoBrushStroke(Renderer &renderer,
                       const std::vector<std::uint8_t> &snapshot);
  bool redoBrushStroke(Renderer &renderer,
                       const std::vector<std::uint8_t> &snapshot);
  bool
  releaseBrushStrokeUndoSnapshot(const std::vector<std::uint8_t> &snapshot);
  bool applyUndoEntry(Renderer &renderer,
                      const std::vector<std::uint8_t> &token_payload,
                      bool restore_before_state);
  bool releaseUndoEntry(const std::vector<std::uint8_t> &token_payload);
  bool applyNativeUndoToken(Renderer &renderer,
                            const std::vector<std::uint8_t> &token_payload,
                            bool restore_before_state);
  bool releaseNativeUndoToken(const std::vector<std::uint8_t> &token_payload);
  bool captureStructuralUndoToken(std::vector<std::uint8_t> *out_token);
  bool moveLayer(Renderer &renderer, std::uint32_t composition_id,
                 std::uint32_t layer_id, std::uint32_t before_layer_id);
  bool setActiveFrame(Renderer &renderer, std::uint32_t composition_id,
                      FrameTime frame);
  bool createBlankFrame(Renderer &renderer, std::uint32_t composition_id,
                        std::uint32_t layer_id, FrameTime frame);
  bool createBlankFrameForUndo(Renderer &renderer, std::uint32_t composition_id,
                               std::uint32_t layer_id, FrameTime frame,
                               std::vector<std::uint8_t> *out_snapshot_pair);
  bool insertHoldFrameForUndo(Renderer &renderer, std::uint32_t composition_id,
                              std::uint32_t layer_id, FrameTime frame,
                              std::vector<std::uint8_t> *out_token);
  bool clearExposureForUndo(Renderer &renderer, std::uint32_t composition_id,
                            std::uint32_t layer_id, FrameTime frame,
                            std::vector<std::uint8_t> *out_token);
  bool setRasterExposureFrameRangeForUndo(Renderer &renderer,
                                          std::uint32_t composition_id,
                                          std::uint32_t layer_id,
                                          FrameIndex original_start,
                                          FrameRange frame_range,
                                          std::vector<std::uint8_t> *out_token);
  bool batchEditRasterExposuresForUndo(Renderer &renderer,
                                       std::uint32_t composition_id,
                                       RasterCelEditOperation operation,
                                       const RasterCelEditSpan *spans,
                                       std::size_t span_count,
                                       std::vector<std::uint8_t> *out_token);
  bool duplicateDrawing(Renderer &renderer, std::uint32_t composition_id,
                        std::uint32_t layer_id, FrameTime frame);
  bool duplicateDrawingForUndo(Renderer &renderer, std::uint32_t composition_id,
                               std::uint32_t layer_id, FrameTime frame,
                               std::vector<std::uint8_t> *out_snapshot_pair);
  bool createFrameReference(Renderer &renderer, std::uint32_t composition_id,
                            std::uint32_t layer_id, FrameTime frame,
                            DrawingId drawing_id);
  bool insertHoldFrame(Renderer &renderer, std::uint32_t composition_id,
                       std::uint32_t layer_id, FrameTime frame);
  bool clearExposure(Renderer &renderer, std::uint32_t composition_id,
                     std::uint32_t layer_id, FrameTime frame);
  bool setRasterExposureFrameRange(Renderer &renderer,
                                   std::uint32_t composition_id,
                                   std::uint32_t layer_id,
                                   FrameIndex original_start,
                                   FrameRange frame_range);
  bool batchEditRasterExposures(Renderer &renderer,
                                std::uint32_t composition_id,
                                RasterCelEditOperation operation,
                                const RasterCelEditSpan *spans,
                                std::size_t span_count);
  bool getRasterPayloadLibrary(
      std::vector<RasterPayloadDescriptor> *out_payloads) const;
  bool deleteRasterPayloadReferences(Renderer &renderer, DrawingId drawing_id);
  bool deleteUnusedRasterPayloads(Renderer &renderer);
  bool setOnionSkinSettings(Renderer &renderer, std::uint32_t composition_id,
                            const OnionSkinSettings &settings);
  bool setPaintLayerExposureOptions(
      Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
      ExposureCreationMode creation_mode, std::uint32_t fixed_exposure_length,
      PrePostBehavior pre_behavior, PrePostBehavior post_behavior);
  bool saveProjectToFile(const std::string &path);
  bool loadProjectFromFile(Renderer &renderer,
                           const std::string &path,
                           const EffectPackageIndex &effect_package_index);
  bool captureCommittedBrushStrokeUndo(
      Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
      DrawingId drawing_id, std::vector<PaintStrokeTileChange> &changes);
  bool
  captureStructuralTimelineUndoToken(const char *debug_label,
                                     const ProjectDocument &before_document,
                                     std::vector<std::uint8_t> *out_token);
  bool capturePixelRuntimeUndoToken(
      const char *debug_label, const ProjectDocument &before_document,
      std::vector<NativeUndoPayloadTiles> after_payloads,
      std::vector<std::uint8_t> *out_token);

public:
  bool applyProjectDocumentForUndo(
      Renderer &renderer, const ProjectDocument &document,
      const std::vector<NativeUndoPayloadTiles> *payloads = nullptr);

private:
  RasterLayerRuntimeTable m_rasterLayerRuntimes;
  RasterPayloadStore m_payloadSessionStore;
  ProjectDocument m_projectDocument;
  BrushToolState m_brushToolState;
  bool m_hasActiveProject = false;
  std::string m_payloadSessionIdentity;
  std::unordered_map<std::uint64_t, RendererUndoEntry> m_undoEntries;
  std::uint64_t m_nextUndoEntryId = 1u;
  std::uint64_t m_nextUndoEntryGeneration = 1u;
};

} // namespace AnimationAPP
