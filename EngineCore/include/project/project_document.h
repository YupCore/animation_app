#pragma once

#include "common/engine_defaults.h"
#include "project/composition.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

struct RasterPayloadDescriptor {
  friend zpp::serializer::access;

  DrawingId drawing_id = kInvalidDrawingId;
  std::uint32_t width = 0u;
  std::uint32_t height = 0u;

  template <typename Archive, typename Self>
  static void serialize(Archive &archive, Self &self) {
    archive(self.drawing_id, self.width, self.height);
  }
};

struct ImportedMediaSource {
  friend zpp::serializer::access;

  std::uint64_t source_id = 0u;
  MediaLayerContent content;
  std::string display_name;
  std::uint32_t default_layer_duration_frames = 0u;
  bool has_video = false;
  bool has_audio = false;
  std::uint32_t audio_stream_index = 0u;
  std::uint32_t audio_sample_rate = 0u;
  std::uint32_t audio_channel_count = 0u;
  double audio_duration_seconds = 0.0;
  bool can_create_media_layer = false;
  bool can_create_audio_layer = false;

  template <typename Archive, typename Self>
  static void serialize(Archive &archive, Self &self) {
    archive(self.source_id, self.content, self.display_name,
            self.default_layer_duration_frames, self.has_video, self.has_audio,
            self.audio_stream_index, self.audio_sample_rate,
            self.audio_channel_count, self.audio_duration_seconds,
            self.can_create_media_layer, self.can_create_audio_layer);
  }
};

struct ProjectDocument {
  friend zpp::serializer::access;

  std::vector<Composition> compositions;
  std::uint32_t default_composition_id = 0u;
  std::uint32_t active_composition_id = 0u;
  std::vector<ImportedMediaSource> imported_media;
  std::vector<RasterPayloadDescriptor> raster_payloads;
  std::uint64_t next_effect_instance_id = 1u;

  template <typename Archive, typename Self>
  static void serialize(Archive &archive, Self &self) {
    archive(self.compositions, self.default_composition_id,
            self.active_composition_id, self.imported_media,
            self.raster_payloads, self.next_effect_instance_id);
  }
};

struct CompositionCreateParams {
  std::uint32_t width = EngineDefaults::kCompositionWidth;
  std::uint32_t height = EngineDefaults::kCompositionHeight;
  std::uint32_t fps_num = EngineDefaults::kCompositionFpsNumerator;
  std::uint32_t fps_den = EngineDefaults::kCompositionFpsDenominator;
  std::uint32_t duration_frames = EngineDefaults::kCompositionDurationFrames;
  std::array<float, 4> bg_rgba = EngineDefaults::kProjectBackgroundRgba;
};

struct RasterRuntimeRemap {
  std::uint32_t old_composition_id = 0u;
  std::uint32_t old_layer_id = 0u;
  DrawingId old_drawing_id = kInvalidDrawingId;
  std::uint32_t new_composition_id = 0u;
  std::uint32_t new_layer_id = 0u;
  DrawingId new_drawing_id = kInvalidDrawingId;
};

struct PrecomposeLayersResult {
  std::uint32_t composition_id = 0u;
  std::uint32_t layer_id = 0u;
  std::vector<RasterRuntimeRemap> raster_runtime_remaps;
};

enum class RasterCelEditOperation : std::uint8_t {
  Move = 0u,
  PasteReference = 1u,
  Delete = 2u,
};

struct RasterCelEditSpan {
  std::uint32_t source_layer_id = 0u;
  FrameIndex source_start = 0;
  FrameIndex source_length = 1;
  DrawingId drawing_id = kInvalidDrawingId;
  std::uint32_t target_layer_id = 0u;
  FrameIndex target_start = 0;
  FrameIndex target_length = 1;
};

ProjectDocument make_project_document(const CompositionCreateParams &params);
ProjectDocument make_default_project_document();
Composition *find_composition_by_id(ProjectDocument &document,
                                    std::uint32_t id);
const Composition *find_composition_by_id(const ProjectDocument &document,
                                          std::uint32_t id);
Composition *find_default_composition(ProjectDocument &document);
const Composition *find_default_composition(const ProjectDocument &document);
Layer *find_layer_by_id(Composition &composition, std::uint32_t id);
const Layer *find_layer_by_id(const Composition &composition, std::uint32_t id);
RasterLayer *find_raster_layer_by_layer_id(Composition &composition,
                                           std::uint32_t layer_id);
const RasterLayer *find_raster_layer_by_layer_id(const Composition &composition,
                                                 std::uint32_t layer_id);
RasterLayer *find_editable_raster_layer(ProjectDocument &document,
                                        std::uint32_t composition_id,
                                        std::uint32_t layer_id);
std::uint32_t next_composition_id(const ProjectDocument &document);
std::uint32_t next_layer_id(const Composition &composition);
DrawingId next_raster_drawing_id(const ProjectDocument &document,
                                 std::uint32_t composition_id,
                                 std::uint32_t layer_id);
std::uint64_t allocate_effect_instance_id(ProjectDocument &document);
bool collect_raster_drawing_ids(const RasterLayer &raster_layer,
                                std::vector<DrawingId> *out_drawing_ids);
bool collect_raster_payload_descriptors(
    const ProjectDocument &document,
    std::vector<RasterPayloadDescriptor> *out_payloads);
bool raster_payload_is_referenced(const ProjectDocument &document,
                                  DrawingId drawing_id);
bool delete_unused_raster_payloads(
    ProjectDocument &document, std::vector<DrawingId> *out_deleted_payloads);
Composition *create_composition(ProjectDocument &document,
                                const CompositionCreateParams &params);
bool set_default_composition(ProjectDocument &document,
                             std::uint32_t composition_id);
bool rename_composition(ProjectDocument &document, std::uint32_t composition_id,
                        const std::string &name);
bool delete_composition(ProjectDocument &document,
                        std::uint32_t composition_id);
bool rename_layer(ProjectDocument &document, std::uint32_t composition_id,
                  std::uint32_t layer_id, const std::string &name);
bool set_layer_label_slot(ProjectDocument &document,
                          std::uint32_t composition_id, std::uint32_t layer_id,
                          std::uint32_t label_slot);
bool set_layer_visible(ProjectDocument &document, std::uint32_t composition_id,
                       std::uint32_t layer_id, bool visible);
bool set_layer_audio_enabled(ProjectDocument &document,
                             std::uint32_t composition_id,
                             std::uint32_t layer_id, bool audio_enabled);
bool set_layer_frame_range(ProjectDocument &document,
                           std::uint32_t composition_id, std::uint32_t layer_id,
                           FrameRange frame_range);
bool set_layer_properties(ProjectDocument &document,
                          std::uint32_t composition_id, std::uint32_t layer_id,
                          const LayerTransform &transform, float opacity);
bool set_layer_blend_mode(ProjectDocument &document,
                          std::uint32_t composition_id, std::uint32_t layer_id,
                          BlendMode blend_mode);
bool set_layer_solid_color(ProjectDocument &document,
                           std::uint32_t composition_id,
                           std::uint32_t layer_id,
                           std::array<float, 4> rgba);
bool set_audio_layer_properties(ProjectDocument &document,
                                std::uint32_t composition_id,
                                std::uint32_t layer_id, float gain, float pan,
                                bool audio_enabled, bool solo);
bool toggle_layer_property_animation(ProjectDocument &document,
                                     std::uint32_t composition_id,
                                     std::uint32_t layer_id,
                                     PropertyDomain domain,
                                     std::uint32_t slot_index,
                                     std::uint32_t component_index,
                                     std::uint64_t effect_instance_id = 0u,
                                     std::string_view effect_parameter_id = {});
bool set_layer_property_keyframe(ProjectDocument &document,
                                 std::uint32_t composition_id,
                                 std::uint32_t layer_id, PropertyDomain domain,
                                 std::uint32_t slot_index,
                                 std::uint32_t component_index, FrameTime frame,
                                 float value,
                                 std::uint64_t effect_instance_id = 0u,
                                 std::string_view effect_parameter_id = {});
bool delete_layer_property_keyframes(
    ProjectDocument &document, std::uint32_t composition_id,
    std::uint32_t layer_id, PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, const FrameTime *frames,
    std::size_t frame_count, std::uint64_t effect_instance_id = 0u,
    std::string_view effect_parameter_id = {});
bool move_layer_property_keyframes(
    ProjectDocument &document, std::uint32_t composition_id,
    std::uint32_t layer_id, PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, const FrameTime *frames,
    std::size_t frame_count, FrameTime frame_delta,
    std::uint64_t effect_instance_id = 0u,
    std::string_view effect_parameter_id = {});
bool set_layer_property_keyframe_interpolation(
    ProjectDocument &document, std::uint32_t composition_id,
    std::uint32_t layer_id, PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, const FrameTime *frames,
    std::size_t frame_count, AnimationInterpolationMode interpolation,
    std::uint64_t effect_instance_id = 0u,
    std::string_view effect_parameter_id = {});
bool set_layer_property_keyframe_tangents(
    ProjectDocument &document, std::uint32_t composition_id,
    std::uint32_t layer_id, PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, const FrameTime *frames,
    std::size_t frame_count, AnimationTangentMode in_tangent_mode,
    AnimationTangentMode out_tangent_mode, float in_tangent_slope,
    float out_tangent_slope, float in_tangent_frame_delta,
    float out_tangent_frame_delta, std::uint64_t effect_instance_id = 0u,
    std::string_view effect_parameter_id = {});
bool upsert_animation_keyframe(AnimationChannel &channel, FrameTime frame,
                               float value, bool *out_changed = nullptr);
std::uint32_t
effect_parameter_component_count(const EffectParameterValue &value);
std::optional<float>
effect_parameter_component_value(const EffectParameterValue &value,
                                 std::uint32_t component_index);
bool set_effect_parameter_component_value(EffectParameterValue *value,
                                          std::uint32_t component_index,
                                          float scalar);
AnimationChannel *ensure_animation_channel(
    LayerAnimation &animation, PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, std::uint64_t effect_instance_id = 0u,
    std::string_view effect_parameter_id = {});
void mark_layer_animation_changed(Composition &composition, Layer &layer,
                                  PropertyDomain domain);
bool delete_layer(ProjectDocument &document, std::uint32_t composition_id,
                  std::uint32_t layer_id);
bool move_layer(ProjectDocument &document, std::uint32_t composition_id,
                std::uint32_t layer_id, std::uint32_t before_layer_id);
Layer *create_raster_layer(ProjectDocument &document,
                           std::uint32_t composition_id,
                           ExposureCreationMode creation_mode,
                           std::uint32_t label_slot = 0u);
Layer *create_composition_layer(ProjectDocument &document,
                                std::uint32_t parent_composition_id,
                                std::uint32_t source_composition_id,
                                std::uint32_t label_slot = 0u);
Layer *create_adjustment_layer(ProjectDocument &document,
                               std::uint32_t composition_id,
                               std::uint32_t label_slot = 0u);
Layer *create_solid_layer(ProjectDocument &document,
                          std::uint32_t composition_id,
                          std::array<float, 4> rgba,
                          std::uint32_t label_slot = 0u,
                          const std::string &name = std::string());
Layer *create_media_layer(ProjectDocument &document,
                          std::uint32_t composition_id,
                          const MediaLayerContent &content,
                          FrameRange frame_range, std::uint32_t label_slot = 0u,
                          const std::string &name = std::string());
Layer *create_audio_layer(ProjectDocument &document,
                          std::uint32_t composition_id,
                          const AudioLayerContent &content,
                          FrameRange frame_range, std::uint32_t label_slot = 0u,
                          const std::string &name = std::string());
bool precompose_layers(ProjectDocument &document,
                       std::uint32_t parent_composition_id,
                       const std::uint32_t *layer_ids, std::size_t layer_count,
                       const std::string &name,
                       PrecomposeLayersResult *out_result,
                       std::uint32_t label_slot = 0u);
bool composition_reference_would_cycle(const ProjectDocument &document,
                                       std::uint32_t parent_composition_id,
                                       std::uint32_t source_composition_id);
bool resolve_raster_drawing_for_frame(const RasterLayer &raster_layer,
                                      FrameTime frame,
                                      DrawingId *out_drawing_id);
const LayerTransform *
find_layer_source_instance_transform(const Layer &layer,
                                     std::uint64_t source_instance_id);
bool get_layer_source_instance_transform(const ProjectDocument &document,
                                         std::uint32_t composition_id,
                                         std::uint32_t layer_id,
                                         std::uint64_t source_instance_id,
                                         LayerTransform *out_transform);
bool set_layer_source_instance_transform(ProjectDocument &document,
                                         std::uint32_t composition_id,
                                         std::uint32_t layer_id,
                                         std::uint64_t source_instance_id,
                                         const LayerTransform &transform);
bool reset_layer_source_instance_transform(ProjectDocument &document,
                                           std::uint32_t composition_id,
                                           std::uint32_t layer_id,
                                           std::uint64_t source_instance_id);
bool resolve_raster_drawing_for_onion_skin(const RasterLayer &raster_layer,
                                           FrameTime frame,
                                           DrawingId *out_drawing_id);
bool collect_raster_drawings_for_onion_skin(
    const RasterLayer &raster_layer, FrameTime frame,
    std::int64_t duration_frames, const OnionSkinSettings &settings,
    std::vector<DrawingId> *out_previous_drawings,
    std::vector<DrawingId> *out_next_drawings);
bool ensure_raster_drawing_for_edit(ProjectDocument &document,
                                    std::uint32_t composition_id,
                                    std::uint32_t layer_id, FrameTime frame,
                                    DrawingId *out_drawing_id);
bool create_blank_frame(ProjectDocument &document, std::uint32_t composition_id,
                        std::uint32_t layer_id, FrameTime frame,
                        DrawingId *out_drawing_id);
bool duplicate_drawing_at_frame(ProjectDocument &document,
                                std::uint32_t composition_id,
                                std::uint32_t layer_id, FrameTime frame,
                                DrawingId *out_source_drawing_id,
                                DrawingId *out_new_drawing_id);
bool create_frame_reference_at_frame(ProjectDocument &document,
                                     std::uint32_t composition_id,
                                     std::uint32_t layer_id, FrameTime frame,
                                     DrawingId drawing_id);
bool delete_raster_payload_references(
    ProjectDocument &document, DrawingId drawing_id,
    std::vector<std::uint32_t> *out_changed_composition_ids);
bool insert_hold_frame(ProjectDocument &document, std::uint32_t composition_id,
                       std::uint32_t layer_id, FrameTime frame);
bool clear_exposure_at_frame(ProjectDocument &document,
                             std::uint32_t composition_id,
                             std::uint32_t layer_id, FrameTime frame);
bool set_raster_exposure_frame_range(ProjectDocument &document,
                                     std::uint32_t composition_id,
                                     std::uint32_t layer_id,
                                     FrameIndex original_start,
                                     FrameRange frame_range);
bool batch_edit_raster_exposures(ProjectDocument &document,
                                 std::uint32_t composition_id,
                                 RasterCelEditOperation operation,
                                 const RasterCelEditSpan *spans,
                                 std::size_t span_count);
bool validate_raster_layer_schema(const ProjectDocument &document);

// Mask ownership helpers. Phase 2 enforces single-slot semantics and a
// one-to-one source/target ownership rule. Phase 8 lifts the size cap to
// an ordered stack with stable slot identity. See
// docs/mask_system_phase1_seams.md and docs/mask_system_implementation_plan.md.
bool add_layer_mask(ProjectDocument &document, std::uint32_t composition_id,
                    std::uint32_t target_layer_id,
                    std::uint32_t source_layer_id,
                    std::uint64_t preferred_slot_id = 0u,
                    LayerMaskSlot *out_slot = nullptr);
bool remove_layer_mask(ProjectDocument &document, std::uint32_t composition_id,
                       std::uint32_t target_layer_id, std::uint64_t slot_id);
bool set_layer_mask_enabled(ProjectDocument &document,
                            std::uint32_t composition_id,
                            std::uint32_t target_layer_id,
                            std::uint64_t slot_id, bool enabled);
bool set_layer_mask_inverted(ProjectDocument &document,
                             std::uint32_t composition_id,
                             std::uint32_t target_layer_id,
                             std::uint64_t slot_id, bool inverted);
bool set_layer_mask_mode(ProjectDocument &document,
                         std::uint32_t composition_id,
                         std::uint32_t target_layer_id,
                         std::uint64_t slot_id, LayerMaskMode mode);
bool set_layer_mask_opacity(ProjectDocument &document,
                            std::uint32_t composition_id,
                            std::uint32_t target_layer_id,
                            std::uint64_t slot_id, float opacity);
bool set_layer_mask_feather(ProjectDocument &document,
                            std::uint32_t composition_id,
                            std::uint32_t target_layer_id,
                            std::uint64_t slot_id, float feather_radius);
bool reorder_layer_mask(ProjectDocument &document, std::uint32_t composition_id,
                        std::uint32_t target_layer_id, std::uint64_t slot_id,
                        std::uint64_t before_slot_id);
const LayerMaskSlot *get_layer_mask_slot(const ProjectDocument &document,
                                         std::uint32_t composition_id,
                                         std::uint32_t target_layer_id,
                                         std::uint64_t slot_id);

} // namespace AnimationAPP
