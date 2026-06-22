#include "project/project_document.h"

#include "common/log.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <set>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace AnimationAPP {

namespace {

constexpr std::uint32_t kRootCompositionId = 1u;

bool onion_skin_project_debug_enabled() {
  static const bool enabled =
      envTruthy(std::getenv("ANIMATIONAPP_ONION_SKIN_DEBUG"));
  return enabled;
}

std::string drawing_id_list_for_debug(const std::vector<DrawingId> &drawings) {
  std::ostringstream stream;
  stream << "[";
  for (std::size_t index = 0u; index < drawings.size(); ++index) {
    if (index != 0u) {
      stream << ",";
    }
    stream << static_cast<unsigned long long>(drawings[index]);
  }
  stream << "]";
  return stream.str();
}

const char *exposure_resolve_state_name(ExposureResolveState state) {
  switch (state) {
  case ExposureResolveState::InRange:
    return "in_range";
  case ExposureResolveState::BeforeRange:
    return "before_range";
  case ExposureResolveState::AfterRange:
    return "after_range";
  case ExposureResolveState::NoExposure:
    return "no_exposure";
  }
  return "unknown";
}

template <typename ItemContainer>
auto find_by_id(ItemContainer &items, std::uint32_t id)
    -> decltype(&items.front()) {
  for (auto &item : items) {
    if (item.id == id) {
      return &item;
    }
  }
  return nullptr;
}

template <typename ItemContainer>
std::uint32_t next_id_after_max(const ItemContainer &items,
                                std::uint32_t first_id) {
  std::uint32_t next_id = first_id;
  for (const auto &item : items) {
    if (item.id >= next_id) {
      next_id = item.id + 1u;
    }
  }
  return next_id;
}

bool composition_params_valid(const CompositionCreateParams &params) {
  return params.width > 0u && params.height > 0u && params.fps_num > 0u &&
         params.fps_den > 0u && params.duration_frames > 0u;
}

bool composition_name_valid(const std::string &name) {
  if (name.empty()) {
    return false;
  }
  for (unsigned char ch : name) {
    if (!std::isspace(ch)) {
      return true;
    }
  }
  return false;
}

bool layer_transform_is_finite(const LayerTransform &transform) {
  return std::isfinite(transform.position[0]) &&
         std::isfinite(transform.position[1]) &&
         std::isfinite(transform.scale[0]) &&
         std::isfinite(transform.scale[1]) &&
         std::isfinite(transform.rotation_radians) &&
         std::isfinite(transform.anchor[0]) &&
         std::isfinite(transform.anchor[1]);
}

bool has_composition_id(const ProjectDocument &document,
                        std::uint32_t composition_id) {
  return find_composition_by_id(document, composition_id) != nullptr;
}

const RasterPayloadDescriptor *
find_raster_payload_descriptor(const ProjectDocument &document,
                               DrawingId drawing_id) {
  if (drawing_id == kInvalidDrawingId) {
    return nullptr;
  }
  for (const RasterPayloadDescriptor &payload : document.raster_payloads) {
    if (payload.drawing_id == drawing_id) {
      return &payload;
    }
  }
  return nullptr;
}

bool register_raster_payload(ProjectDocument &document, DrawingId drawing_id,
                             std::uint32_t width, std::uint32_t height) {
  if (drawing_id == kInvalidDrawingId || width == 0u || height == 0u) {
    return false;
  }
  for (RasterPayloadDescriptor &payload : document.raster_payloads) {
    if (payload.drawing_id != drawing_id) {
      continue;
    }
    if (payload.width != width || payload.height != height) {
      return false;
    }
    return true;
  }
  document.raster_payloads.push_back({drawing_id, width, height});
  return true;
}

bool drawing_id_exists(const ProjectDocument &document,
                       std::uint32_t composition_id, std::uint32_t layer_id,
                       DrawingId drawing_id) {
  if (drawing_id == kInvalidDrawingId) {
    return true;
  }
  if (find_raster_payload_descriptor(document, drawing_id)) {
    return true;
  }
  (void)composition_id;
  (void)layer_id;
  for (const Composition &composition : document.compositions) {
    for (const Layer &layer : composition.layers) {
      const RasterLayer *raster = raster_content(layer);
      if (!raster) {
        continue;
      }
      for (const ExposureSpan &exposure : raster->exposures) {
        if (exposure.drawing_id == drawing_id) {
          return true;
        }
      }
    }
  }
  return false;
}

FrameIndex span_end_exclusive(const ExposureSpan &span) {
  return span.start + span.length;
}

bool frame_in_composition_range(const Composition &composition,
                                FrameTime frame) {
  return composition.duration_frames > 0u && frame.to_frame_units() >= 0 &&
         frame.to_frame_units() <
             static_cast<std::int64_t>(composition.duration_frames) *
                 static_cast<std::int64_t>(FrameTime::kSubframeResolution);
}

bool find_raster_frame_target(ProjectDocument &document,
                              std::uint32_t composition_id,
                              std::uint32_t layer_id, FrameTime frame,
                              Composition **out_composition, Layer **out_layer,
                              RasterLayer **out_raster) {
  if (!out_composition || !out_layer || !out_raster) {
    return false;
  }
  *out_composition = nullptr;
  *out_layer = nullptr;
  *out_raster = nullptr;

  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition || !frame_in_composition_range(*composition, frame)) {
    return false;
  }
  Layer *layer = find_layer_by_id(*composition, layer_id);
  RasterLayer *raster = layer ? raster_content(*layer) : nullptr;
  if (!layer || !raster || !layer->frame_range.contains(frame)) {
    return false;
  }
  if (raster->width == 0u || raster->height == 0u) {
    return false;
  }

  *out_composition = composition;
  *out_layer = layer;
  *out_raster = raster;
  return true;
}

bool raster_layer_contains_drawing_id(const RasterLayer &raster_layer,
                                      DrawingId drawing_id);

void coalesce_exposure_spans(RasterLayer &raster);

bool replace_exposure_range(RasterLayer &raster, FrameIndex start,
                            FrameIndex length, DrawingId drawing_id) {
  if (length <= 0) {
    return false;
  }
  const FrameIndex end = start + length;
  if (end <= start) {
    return false;
  }

  std::vector<ExposureSpan> next;
  next.reserve(raster.exposures.size() + 2u);
  bool inserted = false;
  for (const ExposureSpan &exposure : raster.exposures) {
    const FrameIndex exposure_end = span_end_exclusive(exposure);
    if (exposure_end <= start) {
      next.push_back(exposure);
      continue;
    }
    if (exposure.start >= end) {
      if (!inserted) {
        next.push_back({start, length, drawing_id});
        inserted = true;
      }
      next.push_back(exposure);
      continue;
    }

    if (exposure.start < start) {
      next.push_back(
          {exposure.start, start - exposure.start, exposure.drawing_id});
    }
    if (exposure_end > end) {
      if (!inserted) {
        next.push_back({start, length, drawing_id});
        inserted = true;
      }
      next.push_back({end, exposure_end - end, exposure.drawing_id});
    }
  }
  if (!inserted) {
    next.push_back({start, length, drawing_id});
  }

  std::sort(next.begin(), next.end(),
            [](const ExposureSpan &lhs, const ExposureSpan &rhs) {
              return lhs.start < rhs.start;
            });
  raster.exposures = std::move(next);
  coalesce_exposure_spans(raster);
  return true;
}

void coalesce_exposure_spans(RasterLayer &raster) {
  if (raster.exposures.size() < 2u) {
    return;
  }
  std::sort(raster.exposures.begin(), raster.exposures.end(),
            [](const ExposureSpan &lhs, const ExposureSpan &rhs) {
              return lhs.start < rhs.start;
            });

  std::vector<ExposureSpan> merged;
  merged.reserve(raster.exposures.size());
  for (const ExposureSpan &exposure : raster.exposures) {
    if (exposure.length <= 0) {
      continue;
    }
    if (!merged.empty()) {
      ExposureSpan &previous = merged.back();
      if (previous.drawing_id == exposure.drawing_id &&
          span_end_exclusive(previous) == exposure.start) {
        previous.length += exposure.length;
        continue;
      }
    }
    merged.push_back(exposure);
  }
  raster.exposures = std::move(merged);
}

const ExposureSpan *exposure_containing_frame(const RasterLayer &raster,
                                              FrameIndex frame) {
  for (const ExposureSpan &exposure : raster.exposures) {
    if (exposure.start <= frame && frame < span_end_exclusive(exposure)) {
      return &exposure;
    }
  }
  return nullptr;
}

FrameIndex next_exposure_start_after(const RasterLayer &raster,
                                     FrameIndex frame, FrameIndex fallback) {
  FrameIndex next_start = fallback;
  for (const ExposureSpan &exposure : raster.exposures) {
    if (exposure.start > frame && exposure.start < next_start) {
      next_start = exposure.start;
    }
  }
  return next_start;
}

FrameIndex raster_layer_edit_end(const Composition &composition,
                                 const Layer &layer) {
  return std::min<FrameIndex>(
      static_cast<FrameIndex>(composition.duration_frames),
      layer.frame_range.end_frame_exclusive);
}

void assign_normalized_exposures(RasterLayer &raster,
                                 std::vector<ExposureSpan> exposures,
                                 FrameIndex layer_end) {
  std::sort(exposures.begin(), exposures.end(),
            [](const ExposureSpan &lhs, const ExposureSpan &rhs) {
              return lhs.start < rhs.start;
            });

  std::vector<ExposureSpan> trimmed;
  trimmed.reserve(exposures.size());
  for (ExposureSpan exposure : exposures) {
    if (exposure.start >= layer_end) {
      continue;
    }
    const FrameIndex exposure_end =
        std::min(span_end_exclusive(exposure), layer_end);
    if (exposure_end <= exposure.start) {
      continue;
    }
    exposure.length = exposure_end - exposure.start;
    trimmed.push_back(exposure);
  }
  raster.exposures = std::move(trimmed);
  coalesce_exposure_spans(raster);
}

bool shift_insert_exposure_span(RasterLayer &raster, FrameIndex frame,
                                FrameIndex length, DrawingId drawing_id,
                                FrameIndex layer_end) {
  if (frame < 0 || frame >= layer_end || length <= 0 ||
      frame + length > layer_end) {
    return false;
  }

  for (const ExposureSpan &exposure : raster.exposures) {
    const FrameIndex exposure_end = span_end_exclusive(exposure);
    if (exposure_end <= frame) {
      continue;
    }
    if (exposure.start < frame && frame < exposure_end) {
      if (exposure_end + length > layer_end) {
        return false;
      }
      continue;
    }
    if (exposure_end + length > layer_end) {
      return false;
    }
  }

  std::vector<ExposureSpan> next;
  next.reserve(raster.exposures.size() + 2u);
  for (const ExposureSpan &exposure : raster.exposures) {
    const FrameIndex exposure_end = span_end_exclusive(exposure);
    if (exposure_end <= frame) {
      next.push_back(exposure);
      continue;
    }
    if (exposure.start < frame && frame < exposure_end) {
      next.push_back(
          {exposure.start, frame - exposure.start, exposure.drawing_id});
      next.push_back(
          {frame + length, exposure_end - frame, exposure.drawing_id});
      continue;
    }
    next.push_back(
        {exposure.start + length, exposure.length, exposure.drawing_id});
  }
  next.push_back({frame, length, drawing_id});
  assign_normalized_exposures(raster, std::move(next), layer_end);
  return true;
}

bool apply_creation_mode_exposure(RasterLayer &raster, FrameIndex frame,
                                  FrameIndex layer_end, DrawingId drawing_id) {
  if (frame < 0 || frame >= layer_end) {
    return false;
  }

  switch (raster.creation_mode) {
  case ExposureCreationMode::SingleFrame:
    return replace_exposure_range(raster, frame, 1, drawing_id);

  case ExposureCreationMode::FixedExposure: {
    const FrameIndex requested_length =
        std::min<FrameIndex>(static_cast<FrameIndex>(std::max<std::uint32_t>(
                                 1u, raster.fixed_exposure_length)),
                             layer_end - frame);
    FrameIndex end = frame + requested_length;
    for (const ExposureSpan &exposure : raster.exposures) {
      const FrameIndex exposure_end = span_end_exclusive(exposure);
      if (exposure_end <= frame || exposure.start >= end) {
        continue;
      }
      if (frame <= exposure.start && end >= exposure_end) {
        end = std::min(end, exposure_end - 1);
      }
    }
    if (end <= frame) {
      return false;
    }
    return replace_exposure_range(raster, frame, end - frame, drawing_id);
  }

  case ExposureCreationMode::ShiftReplace: {
    const ExposureSpan *current = exposure_containing_frame(raster, frame);
    const FrameIndex length =
        current ? span_end_exclusive(*current) - frame : 1;
    return shift_insert_exposure_span(raster, frame, length, drawing_id,
                                      layer_end);
  }

  case ExposureCreationMode::HoldUntilNext:
  default: {
    const ExposureSpan *current = exposure_containing_frame(raster, frame);
    const FrameIndex next_start =
        next_exposure_start_after(raster, frame, layer_end);
    if (current && current->start == frame) {
      const FrameIndex preserve_end = next_start;
      const FrameIndex preserve_start = preserve_end - 1;
      if (preserve_start <= frame || preserve_start >= preserve_end) {
        const FrameIndex end = std::max(frame + 1, next_start);
        return replace_exposure_range(raster, frame, end - frame, drawing_id);
      }
      const DrawingId preserved_drawing_id = current->drawing_id;
      if (!replace_exposure_range(raster, frame, preserve_start - frame,
                                  drawing_id)) {
        return false;
      }
      return replace_exposure_range(raster, preserve_start, 1,
                                    preserved_drawing_id);
    }
    const FrameIndex end = std::max(frame + 1, next_start);
    return replace_exposure_range(raster, frame, end - frame, drawing_id);
  }
  }
}

void mark_raster_exposure_changed(Composition &composition, Layer &layer,
                                  RasterLayer &raster) {
  ++raster.drawing_token;
  ++layer.render_revision;
  ++layer.content_revision;
  ++composition.render_revision;
  ++composition.structure_revision;
}

bool insert_exposure_span(RasterLayer &raster, ExposureSpan span) {
  if (span.length <= 0) {
    return false;
  }
  auto it = std::lower_bound(
      raster.exposures.begin(), raster.exposures.end(), span.start,
      [](const ExposureSpan &exposure, FrameIndex start) {
        return exposure.start < start;
      });
  if (it != raster.exposures.begin()) {
    const ExposureSpan &previous = *(it - 1);
    if (span.start < span_end_exclusive(previous)) {
      return false;
    }
  }
  if (it != raster.exposures.end() && span_end_exclusive(span) > it->start) {
    return false;
  }
  raster.exposures.insert(it, span);
  return true;
}

bool composition_reaches(const ProjectDocument &document,
                         std::uint32_t current_id, std::uint32_t target_id,
                         std::vector<std::uint32_t> *stack) {
  if (current_id == target_id) {
    return true;
  }
  if (!stack) {
    return false;
  }
  if (std::find(stack->begin(), stack->end(), current_id) != stack->end()) {
    return false;
  }
  stack->push_back(current_id);

  const Composition *current = find_composition_by_id(document, current_id);
  if (!current) {
    stack->pop_back();
    return false;
  }
  for (const Layer &layer : current->layers) {
    const CompositionLayerContent *content = composition_content(layer);
    if (!content || content->source_composition_id == 0u) {
      continue;
    }
    if (composition_reaches(document, content->source_composition_id, target_id,
                            stack)) {
      stack->pop_back();
      return true;
    }
  }
  stack->pop_back();
  return false;
}

} // namespace

bool upsert_animation_keyframe(AnimationChannel &channel, FrameTime frame,
                               float value, bool *out_changed) {
  if (out_changed) {
    *out_changed = false;
  }
  const std::int64_t target_time_units = frame.to_frame_units();
  for (AnimationKeyframe &keyframe : channel.keyframes) {
    if (keyframe.frame.to_frame_units() != target_time_units) {
      continue;
    }
    if (keyframe.value == value) {
      return true;
    }
    keyframe.value = value;
    if (out_changed) {
      *out_changed = true;
    }
    return true;
  }

  AnimationKeyframe keyframe;
  keyframe.frame = frame;
  keyframe.value = value;
  auto it = std::lower_bound(
      channel.keyframes.begin(), channel.keyframes.end(), target_time_units,
      [](const AnimationKeyframe &lhs, std::int64_t rhs) {
        return lhs.frame.to_frame_units() < rhs;
      });
  channel.keyframes.insert(it, keyframe);
  if (out_changed) {
    *out_changed = true;
  }
  return true;
}

bool write_animated_or_static_property(Layer &layer, FrameTime frame,
                                       LayerAnimationChannelId channel_id,
                                       float value, float *fallback_value) {
  if (!fallback_value) {
    return false;
  }
  AnimationChannel *channel = find_animation_channel(
      layer.animation, layer_animation_channel_domain(channel_id),
      layer_animation_channel_slot_index(channel_id),
      layer_animation_channel_component_index(channel_id));
  if (!channel || channel->keyframes.empty()) {
    *fallback_value = value;
    return true;
  }
  return upsert_animation_keyframe(*channel, frame, value);
}

bool resolve_supported_layer_animation_channel(
    PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, LayerAnimationChannelId *out_channel_id) {
  return try_get_layer_animation_channel_id(domain, slot_index, component_index,
                                            out_channel_id);
}

std::uint32_t effect_parameter_component_count(
    const EffectParameterValue& value) {
  return std::visit(
      [](const auto& typed_value) -> std::uint32_t {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, glm::vec2>) {
          return 2u;
        } else if constexpr (std::is_same_v<T, glm::vec4>) {
          return 4u;
        } else if constexpr (std::is_same_v<T, std::string>) {
          return 0u;
        } else {
          return 1u;
        }
      },
      value);
}

std::optional<float> effect_parameter_component_value(
    const EffectParameterValue& value,
    std::uint32_t component_index) {
  return std::visit(
      [component_index](const auto& typed_value) -> std::optional<float> {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, bool>) {
          return component_index == 0u
              ? std::optional<float>(typed_value ? 1.0f : 0.0f)
              : std::nullopt;
        } else if constexpr (std::is_same_v<T, std::int32_t>) {
          return component_index == 0u
              ? std::optional<float>(static_cast<float>(typed_value))
              : std::nullopt;
        } else if constexpr (std::is_same_v<T, float>) {
          return component_index == 0u ? std::optional<float>(typed_value)
                                       : std::nullopt;
        } else if constexpr (std::is_same_v<T, glm::vec2>) {
          return component_index < 2u
              ? std::optional<float>(typed_value[component_index])
              : std::nullopt;
        } else if constexpr (std::is_same_v<T, glm::vec4>) {
          return component_index < 4u
              ? std::optional<float>(typed_value[component_index])
              : std::nullopt;
        } else if constexpr (std::is_same_v<T, EffectEnumValue>) {
          return component_index == 0u
              ? std::optional<float>(static_cast<float>(typed_value.value))
              : std::nullopt;
        } else if constexpr (std::is_same_v<T, EffectPercentValue>) {
          return component_index == 0u ? std::optional<float>(typed_value.value)
                                       : std::nullopt;
        } else {
          return std::nullopt;
        }
      },
      value);
}

bool set_effect_parameter_component_value(EffectParameterValue* value,
                                          std::uint32_t component_index,
                                          float scalar) {
  if (!value) {
    return false;
  }
  return std::visit(
      [component_index, scalar](auto& typed_value) -> bool {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, bool>) {
          if (component_index != 0u) {
            return false;
          }
          typed_value = scalar >= 0.5f;
          return true;
        } else if constexpr (std::is_same_v<T, std::int32_t>) {
          if (component_index != 0u) {
            return false;
          }
          typed_value = static_cast<std::int32_t>(scalar);
          return true;
        } else if constexpr (std::is_same_v<T, float>) {
          if (component_index != 0u) {
            return false;
          }
          typed_value = scalar;
          return true;
        } else if constexpr (std::is_same_v<T, glm::vec2>) {
          if (component_index >= 2u) {
            return false;
          }
          typed_value[component_index] = scalar;
          return true;
        } else if constexpr (std::is_same_v<T, glm::vec4>) {
          if (component_index >= 4u) {
            return false;
          }
          typed_value[component_index] = scalar;
          return true;
        } else if constexpr (std::is_same_v<T, EffectEnumValue>) {
          if (component_index != 0u) {
            return false;
          }
          typed_value.value = static_cast<std::int32_t>(scalar);
          return true;
        } else if constexpr (std::is_same_v<T, EffectPercentValue>) {
          if (component_index != 0u) {
            return false;
          }
          typed_value.value = scalar;
          return true;
        } else {
          return false;
        }
      },
      *value);
}

bool layer_supports_property_channel(const Layer &layer, PropertyDomain domain,
                                     std::uint32_t slot_index,
                                     std::uint32_t component_index,
                                     std::uint64_t effect_instance_id = 0u,
                                     std::string_view effect_parameter_id = {}) {
  if (find_animation_channel(layer.animation, domain, slot_index,
                             component_index, effect_instance_id,
                             effect_parameter_id)) {
    return true;
  }
  if (domain == PropertyDomain::LayerEffect) {
    if (effect_instance_id == 0u || effect_parameter_id.empty()) {
      return false;
    }
    const Effect* effect = layer.effect_stack.find_by_instance_id(
        effect_instance_id);
    if (!effect) {
      return false;
    }
    const auto parameter_it = effect->parameters.find(effect_parameter_id);
    if (parameter_it == effect->parameters.end()) {
      return false;
    }
    return component_index <
           effect_parameter_component_count(parameter_it->second);
  }
  if (domain == PropertyDomain::LayerMask) {
    return slot_index < layer.masks.size() && component_index < 2u;
  }
  return is_supported_layer_animation_property_address(domain, slot_index,
                                                       component_index);
}

AnimationChannel *ensure_animation_channel(LayerAnimation &animation,
                                           PropertyDomain domain,
                                           std::uint32_t slot_index,
                                           std::uint32_t component_index,
                                           std::uint64_t effect_instance_id,
                                           std::string_view effect_parameter_id) {
  if (AnimationChannel *existing = find_animation_channel(
          animation, domain, slot_index, component_index, effect_instance_id,
          effect_parameter_id)) {
    return existing;
  }

  AnimationChannel channel;
  channel.domain = domain;
  // For LayerEffect, slot_index carries the descriptor's slot_index from
  // the caller (Flutter) and is preserved as the stable channel key. The
  // channel is still identified at lookup time by (effect_instance_id,
  // parameter_id) — see find_animation_channel — so the forced-zero path
  // here was only masking the caller's intent and broke snapshot reads.
  channel.slot_index = slot_index;
  channel.component_index = component_index;
  channel.effect_instance_id = effect_instance_id;
  channel.parameter_id = std::string(effect_parameter_id);
  auto it = std::lower_bound(
      animation.channels.begin(), animation.channels.end(), channel,
      [](const AnimationChannel &lhs, const AnimationChannel &rhs) {
        if (lhs.domain != rhs.domain) {
          return static_cast<std::uint8_t>(lhs.domain) <
                 static_cast<std::uint8_t>(rhs.domain);
        }
        if (lhs.effect_instance_id != rhs.effect_instance_id) {
          return lhs.effect_instance_id < rhs.effect_instance_id;
        }
        if (lhs.parameter_id != rhs.parameter_id) {
          return lhs.parameter_id < rhs.parameter_id;
        }
        if (lhs.domain == PropertyDomain::LayerEffect) {
          return lhs.component_index < rhs.component_index;
        }
        if (lhs.slot_index != rhs.slot_index) {
          return lhs.slot_index < rhs.slot_index;
        }
        return lhs.component_index < rhs.component_index;
      });
  it = animation.channels.insert(it, channel);
  return &(*it);
}

Layer *find_editable_layer_for_animation(ProjectDocument &document,
                                         std::uint32_t composition_id,
                                         std::uint32_t layer_id,
                                         Composition **out_composition) {
  if (out_composition) {
    *out_composition = nullptr;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition || composition->duration_frames == 0u) {
    return nullptr;
  }
  Layer *layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return nullptr;
  }
  if (out_composition) {
    *out_composition = composition;
  }
  return layer;
}

float evaluated_layer_channel_value(const Layer &layer, FrameTime frame,
                                    PropertyDomain domain,
                                    std::uint32_t slot_index,
                                    std::uint32_t component_index,
                                    std::uint64_t effect_instance_id = 0u,
                                    std::string_view effect_parameter_id = {}) {
  if (domain == PropertyDomain::LayerEffect) {
    const std::vector<Effect> effects = evaluate_layer_effects(layer, frame);
    for (const Effect& effect : effects) {
      if (effect.instance_id != effect_instance_id) {
        continue;
      }
      const auto parameter_it = effect.parameters.find(effect_parameter_id);
      if (parameter_it == effect.parameters.end()) {
        return 0.0f;
      }
      const std::optional<float> value = effect_parameter_component_value(
          parameter_it->second, component_index);
      return value.value_or(0.0f);
    }
    return 0.0f;
  }
  if (domain == PropertyDomain::LayerMask) {
    const std::vector<LayerMaskSlot> slots =
        evaluate_layer_mask_slots(layer, frame);
    if (slot_index >= slots.size()) {
      return 0.0f;
    }
    switch (component_index) {
    case 0u:
      return slots[slot_index].opacity;
    case 1u:
      return slots[slot_index].feather_radius;
    default:
      return 0.0f;
    }
  }
  LayerAnimationChannelId channel_id;
  if (!resolve_supported_layer_animation_channel(
          domain, slot_index, component_index, &channel_id)) {
    return 0.0f;
  }
  const EvaluatedLayerProperties properties =
      evaluate_layer_properties(layer, frame);
  switch (channel_id) {
  case LayerAnimationChannelId::AnchorX:
    return properties.transform.anchor[0];
  case LayerAnimationChannelId::AnchorY:
    return properties.transform.anchor[1];
  case LayerAnimationChannelId::PositionX:
    return properties.transform.position[0];
  case LayerAnimationChannelId::PositionY:
    return properties.transform.position[1];
  case LayerAnimationChannelId::ScaleX:
    return properties.transform.scale[0];
  case LayerAnimationChannelId::ScaleY:
    return properties.transform.scale[1];
  case LayerAnimationChannelId::Rotation:
    return properties.transform.rotation_radians;
  case LayerAnimationChannelId::Opacity:
    return properties.opacity;
  }
  return 0.0f;
}

void mark_layer_animation_changed(Composition &composition, Layer &layer,
                                  PropertyDomain domain) {
  if (domain == PropertyDomain::LayerMask) {
    ++layer.content_revision;
  } else if (domain == PropertyDomain::LayerEffect) {
    ++layer.effect_stack.revision;
  } else {
    ++layer.transform_revision;
  }
  ++layer.render_revision;
  ++composition.render_revision;
}

namespace {

// Forward-declared mask helpers. Definitions live in the trailing
// anonymous namespace block at the end of the file.
void remove_masks_referencing_source(Composition &composition,
                                     std::uint32_t source_layer_id);

} // namespace

const ExposureSpan *find_exposure_span(const RasterLayer &layer,
                                       FrameTime frame) {
  for (const ExposureSpan &exposure : layer.exposures) {
    if (exposure.contains(frame)) {
      return &exposure;
    }
  }
  return nullptr;
}

const ExposureSpan *find_raster_exposure(const RasterLayer &layer,
                                         FrameTime frame) {
  return find_exposure_span(layer, frame);
}

bool resolve_drawing_for_frame(const RasterLayer &raster_layer, FrameTime frame,
                               RasterDrawingResolveResult *out_result) {
  if (!out_result) {
    return false;
  }
  *out_result = RasterDrawingResolveResult{};
  if (raster_layer.exposures.empty()) {
    return false;
  }

  const FrameIndex resolved_frame = frame.frame_index;
  ExposureResolveState state = ExposureResolveState::InRange;
  const FrameIndex first_start = raster_layer.exposures.front().start;
  const FrameIndex last_end = span_end_exclusive(raster_layer.exposures.back());
  if (frame.frame_index < first_start) {
    state = ExposureResolveState::BeforeRange;
    out_result->state = state;
    return false;
  } else if (frame.frame_index >= last_end) {
    state = ExposureResolveState::AfterRange;
    out_result->state = state;
    return false;
  }

  for (std::size_t index = 0u; index < raster_layer.exposures.size(); ++index) {
    const ExposureSpan &exposure = raster_layer.exposures[index];
    if (resolved_frame >= exposure.start &&
        resolved_frame < span_end_exclusive(exposure)) {
      out_result->drawing_id = exposure.drawing_id;
      out_result->span_index = index;
      out_result->state = state;
      return true;
    }
  }

  out_result->state = ExposureResolveState::NoExposure;
  return false;
}

ProjectDocument make_project_document(const CompositionCreateParams &params) {
  ProjectDocument document;
  if (!composition_params_valid(params)) {
    return document;
  }

  Composition composition;
  composition.id = kRootCompositionId;
  composition.name = "Composition " + std::to_string(kRootCompositionId);
  composition.width = params.width;
  composition.height = params.height;
  composition.fps_num = params.fps_num;
  composition.fps_den = params.fps_den;
  composition.duration_frames = params.duration_frames;
  composition.bg_rgba = params.bg_rgba;
  composition.active_frame.frame_index = 0;
  composition.active_layer_id = 0u;
  composition.render_revision = 1u;
  composition.structure_revision = 1u;

  document.compositions.push_back(composition);
  document.default_composition_id = kRootCompositionId;
  document.active_composition_id = kRootCompositionId;
  return document;
}

ProjectDocument make_default_project_document() {
  CompositionCreateParams params;
  return make_project_document(params);
}

Composition *find_composition_by_id(ProjectDocument &document,
                                    std::uint32_t id) {
  return find_by_id(document.compositions, id);
}

const Composition *find_composition_by_id(const ProjectDocument &document,
                                          std::uint32_t id) {
  return find_by_id(document.compositions, id);
}

Composition *find_default_composition(ProjectDocument &document) {
  return find_composition_by_id(document, document.default_composition_id);
}

const Composition *find_default_composition(const ProjectDocument &document) {
  return find_composition_by_id(document, document.default_composition_id);
}

Layer *find_layer_by_id(Composition &composition, std::uint32_t id) {
  return find_by_id(composition.layers, id);
}

const Layer *find_layer_by_id(const Composition &composition,
                              std::uint32_t id) {
  return find_by_id(composition.layers, id);
}

RasterLayer *find_raster_layer_by_layer_id(Composition &composition,
                                           std::uint32_t layer_id) {
  Layer *layer = find_layer_by_id(composition, layer_id);
  return layer ? raster_content(*layer) : nullptr;
}

const RasterLayer *find_raster_layer_by_layer_id(const Composition &composition,
                                                 std::uint32_t layer_id) {
  const Layer *layer = find_layer_by_id(composition, layer_id);
  return layer ? raster_content(*layer) : nullptr;
}

RasterLayer *find_editable_raster_layer(ProjectDocument &document,
                                        std::uint32_t composition_id,
                                        std::uint32_t layer_id) {
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return nullptr;
  }

  Layer *layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return nullptr;
  }
  RasterLayer *raster = raster_content(*layer);
  if (!raster || !layer->visible) {
    return nullptr;
  }
  if (!layer->frame_range.contains(composition->active_frame)) {
    return nullptr;
  }
  if (raster->width == 0u || raster->height == 0u) {
    return nullptr;
  }

  DrawingId drawing_id = kInvalidDrawingId;
  if (!resolve_raster_drawing_for_frame(*raster, composition->active_frame,
                                        &drawing_id)) {
    return nullptr;
  }
  if (drawing_id == kInvalidDrawingId) {
    return nullptr;
  }
  return raster;
}

std::uint32_t next_composition_id(const ProjectDocument &document) {
  return next_id_after_max(document.compositions, 0u);
}

std::uint32_t next_layer_id(const Composition &composition) {
  return next_id_after_max(composition.layers, 1u);
}

std::uint64_t allocate_effect_instance_id(ProjectDocument &document) {
  if (document.next_effect_instance_id == 0u) {
    document.next_effect_instance_id = 1u;
  }
  return document.next_effect_instance_id++;
}

DrawingId next_raster_drawing_id(const ProjectDocument &document,
                                 std::uint32_t composition_id,
                                 std::uint32_t layer_id) {
  (void)composition_id;
  (void)layer_id;
  DrawingId next_id = 1u;
  for (const RasterPayloadDescriptor &payload : document.raster_payloads) {
    if (payload.drawing_id != kInvalidDrawingId &&
        payload.drawing_id >= next_id) {
      next_id = payload.drawing_id + 1u;
    }
  }
  for (const Composition &composition : document.compositions) {
    for (const Layer &layer : composition.layers) {
      const RasterLayer *raster = raster_content(layer);
      if (!raster) {
        continue;
      }
      for (const ExposureSpan &exposure : raster->exposures) {
        if (exposure.drawing_id != kInvalidDrawingId &&
            exposure.drawing_id >= next_id) {
          next_id = exposure.drawing_id + 1u;
        }
      }
    }
  }
  return next_id;
}

bool collect_raster_drawing_ids(const RasterLayer &raster_layer,
                                std::vector<DrawingId> *out_drawing_ids) {
  if (!out_drawing_ids) {
    return false;
  }
  out_drawing_ids->clear();
  for (const ExposureSpan &exposure : raster_layer.exposures) {
    if (exposure.drawing_id == kInvalidDrawingId) {
      continue;
    }
    if (std::find(out_drawing_ids->begin(), out_drawing_ids->end(),
                  exposure.drawing_id) == out_drawing_ids->end()) {
      out_drawing_ids->push_back(exposure.drawing_id);
    }
  }
  return true;
}

bool raster_payload_is_referenced(const ProjectDocument &document,
                                  DrawingId drawing_id) {
  if (drawing_id == kInvalidDrawingId) {
    return false;
  }
  for (const Composition &composition : document.compositions) {
    for (const Layer &layer : composition.layers) {
      const RasterLayer *raster = raster_content(layer);
      if (!raster) {
        continue;
      }
      for (const ExposureSpan &exposure : raster->exposures) {
        if (exposure.drawing_id == drawing_id) {
          return true;
        }
      }
    }
  }
  return false;
}

bool collect_raster_payload_descriptors(
    const ProjectDocument &document,
    std::vector<RasterPayloadDescriptor> *out_payloads) {
  if (!out_payloads) {
    return false;
  }
  out_payloads->clear();
  for (const RasterPayloadDescriptor &payload : document.raster_payloads) {
    if (payload.drawing_id == kInvalidDrawingId || payload.width == 0u ||
        payload.height == 0u) {
      return false;
    }
    auto duplicate =
        std::find_if(out_payloads->begin(), out_payloads->end(),
                     [&payload](const RasterPayloadDescriptor &existing) {
                       return existing.drawing_id == payload.drawing_id;
                     });
    if (duplicate != out_payloads->end()) {
      return false;
    }
    out_payloads->push_back(payload);
  }

  for (const Composition &composition : document.compositions) {
    for (const Layer &layer : composition.layers) {
      const RasterLayer *raster = raster_content(layer);
      if (!raster) {
        continue;
      }
      if (raster->width == 0u || raster->height == 0u) {
        return false;
      }
      for (const ExposureSpan &exposure : raster->exposures) {
        if (exposure.drawing_id == kInvalidDrawingId) {
          continue;
        }
        auto existing =
            std::find_if(out_payloads->begin(), out_payloads->end(),
                         [&exposure](const RasterPayloadDescriptor &payload) {
                           return payload.drawing_id == exposure.drawing_id;
                         });
        if (existing != out_payloads->end()) {
          if (existing->width != raster->width ||
              existing->height != raster->height) {
            return false;
          }
          continue;
        }
        out_payloads->push_back(
            {exposure.drawing_id, raster->width, raster->height});
      }
    }
  }
  return true;
}

Composition *create_composition(ProjectDocument &document,
                                const CompositionCreateParams &params) {
  if (!composition_params_valid(params)) {
    return nullptr;
  }

  Composition composition;
  composition.id = next_composition_id(document);
  composition.name = "Composition " + std::to_string(composition.id);
  composition.width = params.width;
  composition.height = params.height;
  composition.fps_num = params.fps_num;
  composition.fps_den = params.fps_den;
  composition.duration_frames = params.duration_frames;
  composition.bg_rgba = params.bg_rgba;
  composition.active_frame.frame_index = 0;
  composition.active_layer_id = 0u;
  composition.render_revision = 1u;
  composition.structure_revision = 1u;
  document.compositions.push_back(composition);
  return &document.compositions.back();
}

bool set_default_composition(ProjectDocument &document,
                             std::uint32_t composition_id) {
  if (!has_composition_id(document, composition_id)) {
    return false;
  }
  document.default_composition_id = composition_id;
  return true;
}

bool rename_composition(ProjectDocument &document, std::uint32_t composition_id,
                        const std::string &name) {
  if (!composition_name_valid(name)) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  composition->name = name;
  return true;
}

bool delete_composition(ProjectDocument &document,
                        std::uint32_t composition_id) {
  if (composition_id == 0u ||
      composition_id == document.default_composition_id ||
      document.compositions.size() <= 1u) {
    return false;
  }

  auto composition_it =
      std::find_if(document.compositions.begin(), document.compositions.end(),
                   [composition_id](const Composition &composition) {
                     return composition.id == composition_id;
                   });
  if (composition_it == document.compositions.end()) {
    return false;
  }

  document.compositions.erase(composition_it);
  if (document.active_composition_id == composition_id) {
    document.active_composition_id = document.default_composition_id;
  }

  for (Composition &composition : document.compositions) {
    const std::size_t old_size = composition.layers.size();
    composition.layers.erase(
        std::remove_if(composition.layers.begin(), composition.layers.end(),
                       [composition_id](const Layer &layer) {
                         const CompositionLayerContent *content =
                             composition_content(layer);
                         return content && content->source_composition_id ==
                                               composition_id;
                       }),
        composition.layers.end());
    if (composition.layers.size() == old_size) {
      continue;
    }
    if (composition.active_layer_id != 0u &&
        !find_layer_by_id(composition, composition.active_layer_id)) {
      composition.active_layer_id = 0u;
    }
    ++composition.render_revision;
    ++composition.structure_revision;
  }

  return true;
}

bool rename_layer(ProjectDocument &document, std::uint32_t composition_id,
                  std::uint32_t layer_id, const std::string &name) {
  if (!composition_name_valid(name) || layer_id == 0u) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return false;
  }
  layer->name = name;
  return true;
}

bool set_layer_label_slot(ProjectDocument &document,
                          std::uint32_t composition_id, std::uint32_t layer_id,
                          std::uint32_t label_slot) {
  if (layer_id == 0u || label_slot > 16u) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return false;
  }
  if (layer->label_slot == label_slot) {
    return true;
  }
  layer->label_slot = label_slot;
  ++composition->structure_revision;
  return true;
}

bool set_layer_visible(ProjectDocument &document, std::uint32_t composition_id,
                       std::uint32_t layer_id, bool visible) {
  if (layer_id == 0u) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return false;
  }
  if (layer->visible == visible) {
    return true;
  }
  layer->visible = visible;
  ++layer->render_revision;
  ++composition->render_revision;
  return true;
}

bool set_layer_audio_enabled(ProjectDocument &document,
                             std::uint32_t composition_id,
                             std::uint32_t layer_id, bool audio_enabled) {
  if (layer_id == 0u) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return false;
  }
  if (layer->audio_enabled == audio_enabled) {
    return true;
  }
  layer->audio_enabled = audio_enabled;
  ++layer->render_revision;
  ++composition->render_revision;
  return true;
}

bool set_layer_frame_range(ProjectDocument &document,
                           std::uint32_t composition_id, std::uint32_t layer_id,
                           FrameRange frame_range) {
  if (layer_id == 0u || !frame_range.is_valid() ||
      frame_range.start_frame < 0) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  if (frame_range.end_frame_exclusive >
      static_cast<FrameIndex>(composition->duration_frames)) {
    return false;
  }
  Layer *layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return false;
  }
  if (const RasterLayer *raster = raster_content(*layer)) {
    for (const ExposureSpan &exposure : raster->exposures) {
      if (exposure.start < frame_range.start_frame ||
          span_end_exclusive(exposure) > frame_range.end_frame_exclusive) {
        return false;
      }
    }
  }
  if (layer->frame_range.start_frame == frame_range.start_frame &&
      layer->frame_range.end_frame_exclusive ==
          frame_range.end_frame_exclusive) {
    return true;
  }

  layer->frame_range = frame_range;
  ++layer->render_revision;
  ++layer->transform_revision;
  ++composition->render_revision;
  ++composition->structure_revision;
  return true;
}

bool set_layer_properties(ProjectDocument &document,
                          std::uint32_t composition_id, std::uint32_t layer_id,
                          const LayerTransform &transform, float opacity) {
  if (layer_id == 0u || !std::isfinite(opacity)) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return false;
  }
  if (!std::isfinite(transform.position[0]) ||
      !std::isfinite(transform.position[1]) ||
      !std::isfinite(transform.scale[0]) ||
      !std::isfinite(transform.scale[1]) ||
      !std::isfinite(transform.rotation_radians) ||
      !std::isfinite(transform.anchor[0]) ||
      !std::isfinite(transform.anchor[1])) {
    return false;
  }

  const float clamped_opacity = std::clamp(opacity, 0.0f, 1.0f);
  const EvaluatedLayerProperties evaluated =
      evaluate_layer_properties(*layer, composition->active_frame);
  const bool changed =
      evaluated.transform.position != transform.position ||
      evaluated.transform.scale != transform.scale ||
      evaluated.transform.rotation_radians != transform.rotation_radians ||
      evaluated.transform.anchor != transform.anchor ||
      evaluated.opacity != clamped_opacity;
  if (!changed) {
    return true;
  }

  const FrameTime active_frame = composition->active_frame;
  if (!write_animated_or_static_property(
          *layer, active_frame, LayerAnimationChannelId::PositionX,
          transform.position[0], &layer->transform.position[0]) ||
      !write_animated_or_static_property(
          *layer, active_frame, LayerAnimationChannelId::PositionY,
          transform.position[1], &layer->transform.position[1]) ||
      !write_animated_or_static_property(
          *layer, active_frame, LayerAnimationChannelId::ScaleX,
          transform.scale[0], &layer->transform.scale[0]) ||
      !write_animated_or_static_property(
          *layer, active_frame, LayerAnimationChannelId::ScaleY,
          transform.scale[1], &layer->transform.scale[1]) ||
      !write_animated_or_static_property(
          *layer, active_frame, LayerAnimationChannelId::Rotation,
          transform.rotation_radians, &layer->transform.rotation_radians) ||
      !write_animated_or_static_property(
          *layer, active_frame, LayerAnimationChannelId::AnchorX,
          transform.anchor[0], &layer->transform.anchor[0]) ||
      !write_animated_or_static_property(
          *layer, active_frame, LayerAnimationChannelId::AnchorY,
          transform.anchor[1], &layer->transform.anchor[1]) ||
      !write_animated_or_static_property(*layer, active_frame,
                                         LayerAnimationChannelId::Opacity,
                                         clamped_opacity, &layer->opacity)) {
    return false;
  }
  ++layer->transform_revision;
  ++layer->render_revision;
  ++composition->render_revision;
  return true;
}

bool set_layer_blend_mode(ProjectDocument &document,
                          std::uint32_t composition_id, std::uint32_t layer_id,
                          BlendMode blend_mode) {
  if (layer_id == 0u || !is_supported_blend_mode(blend_mode)) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *layer = find_layer_by_id(*composition, layer_id);
  if (!layer || !layer_kind_supports_blend_mode(layer->kind)) {
    return false;
  }
  if (layer->blend_mode == blend_mode) {
    return true;
  }

  layer->blend_mode = blend_mode;
  ++layer->render_revision;
  ++composition->render_revision;
  return true;
}

bool set_layer_solid_color(ProjectDocument &document,
                           std::uint32_t composition_id,
                           std::uint32_t layer_id,
                           std::array<float, 4> rgba) {
  if (layer_id == 0u) {
    return false;
  }
  for (float component : rgba) {
    if (!std::isfinite(component)) {
      return false;
    }
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *layer = find_layer_by_id(*composition, layer_id);
  if (!layer || !is_solid_layer(*layer)) {
    return false;
  }
  if (layer->solid_rgba == rgba) {
    return true;
  }
  layer->solid_rgba = rgba;
  ++layer->content_revision;
  ++layer->render_revision;
  ++composition->render_revision;
  return true;
}

bool set_audio_layer_properties(ProjectDocument &document,
                                std::uint32_t composition_id,
                                std::uint32_t layer_id, float gain, float pan,
                                bool audio_enabled, bool solo) {
  if (layer_id == 0u || !std::isfinite(gain) || !std::isfinite(pan)) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return false;
  }
  AudioLayerContent *audio = audio_content(*layer);
  if (!audio) {
    return false;
  }

  const EvaluatedAudioLayerProperties evaluated =
      evaluate_audio_layer_properties(*layer, composition->active_frame);
  const bool changed = evaluated.gain != gain || evaluated.pan != pan ||
                       layer->audio_enabled != audio_enabled ||
                       audio->solo != solo;
  if (!changed) {
    return true;
  }

  const FrameTime active_frame = composition->active_frame;
  if (!write_animated_or_static_property(*layer, active_frame,
                                         LayerAnimationChannelId::AudioGain,
                                         gain, &audio->gain) ||
      !write_animated_or_static_property(*layer, active_frame,
                                         LayerAnimationChannelId::AudioPan, pan,
                                         &audio->pan)) {
    return false;
  }

  layer->audio_enabled = audio_enabled;
  audio->solo = solo;
  return true;
}

bool toggle_layer_property_animation(ProjectDocument &document,
                                     std::uint32_t composition_id,
                                     std::uint32_t layer_id,
                                     PropertyDomain domain,
                                     std::uint32_t slot_index,
                                     std::uint32_t component_index,
                                     std::uint64_t effect_instance_id,
                                     std::string_view effect_parameter_id) {
  Composition *composition = nullptr;
  Layer *layer = find_editable_layer_for_animation(document, composition_id,
                                                   layer_id, &composition);
  if (!layer || !composition) {
    return false;
  }

  AnimationChannel *channel = find_animation_channel(
      layer->animation, domain, slot_index, component_index,
      effect_instance_id, effect_parameter_id);
  if (channel && !channel->keyframes.empty()) {
    layer->animation.channels.erase(
        std::remove_if(layer->animation.channels.begin(),
                       layer->animation.channels.end(),
                       [domain, slot_index, component_index, effect_instance_id,
                        effect_parameter_id](const AnimationChannel &entry) {
                         const bool slot_matches =
                             domain == PropertyDomain::LayerEffect ||
                             entry.slot_index == slot_index;
                         return entry.domain == domain &&
                                slot_matches &&
                                entry.component_index == component_index &&
                                entry.effect_instance_id == effect_instance_id &&
                                entry.parameter_id == effect_parameter_id;
                       }),
        layer->animation.channels.end());
    mark_layer_animation_changed(*composition, *layer, domain);
    return true;
  }

  if (!layer_supports_property_channel(*layer, domain, slot_index,
                                       component_index, effect_instance_id,
                                       effect_parameter_id)) {
    return false;
  }

  channel = ensure_animation_channel(layer->animation, domain, slot_index,
                                     component_index, effect_instance_id,
                                     effect_parameter_id);
  if (!channel) {
    return false;
  }
  const FrameTime frame = composition->active_frame;
  channel->keyframes.clear();
  if (!upsert_animation_keyframe(
          *channel, frame,
          evaluated_layer_channel_value(*layer, frame, domain, slot_index,
                                        component_index, effect_instance_id,
                                        effect_parameter_id))) {
    return false;
  }
  mark_layer_animation_changed(*composition, *layer, domain);
  return true;
}

bool set_layer_property_keyframe(ProjectDocument &document,
                                 std::uint32_t composition_id,
                                 std::uint32_t layer_id, PropertyDomain domain,
                                 std::uint32_t slot_index,
                                 std::uint32_t component_index, FrameTime frame,
                                 float value,
                                 std::uint64_t effect_instance_id,
                                 std::string_view effect_parameter_id) {
  const std::int64_t frame_units = frame.to_frame_units();
  if (!std::isfinite(value) || frame_units < 0) {
    return false;
  }

  Composition *composition = nullptr;
  Layer *layer = find_editable_layer_for_animation(document, composition_id,
                                                   layer_id, &composition);
  if (!layer || !composition ||
      frame_units >=
          static_cast<std::int64_t>(composition->duration_frames) *
              static_cast<std::int64_t>(FrameTime::kSubframeResolution)) {
    return false;
  }
  if (!layer_supports_property_channel(*layer, domain, slot_index,
                                       component_index, effect_instance_id,
                                       effect_parameter_id)) {
    return false;
  }

  AnimationChannel *channel = ensure_animation_channel(
      layer->animation, domain, slot_index, component_index,
      effect_instance_id, effect_parameter_id);
  bool changed = false;
  if (!channel ||
      !upsert_animation_keyframe(*channel, frame, value, &changed)) {
    return false;
  }
  if (changed) {
    mark_layer_animation_changed(*composition, *layer, domain);
  }
  return true;
}

bool delete_layer_property_keyframes(
    ProjectDocument &document, std::uint32_t composition_id,
    std::uint32_t layer_id, PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, const FrameTime *frames,
    std::size_t frame_count, std::uint64_t effect_instance_id,
    std::string_view effect_parameter_id) {
  if (!frames || frame_count == 0u) {
    return false;
  }

  Composition *composition = nullptr;
  Layer *layer = find_editable_layer_for_animation(document, composition_id,
                                                   layer_id, &composition);
  if (!layer || !composition) {
    return false;
  }

  AnimationChannel *channel = find_animation_channel(
      layer->animation, domain, slot_index, component_index,
      effect_instance_id, effect_parameter_id);
  if (!channel) {
    return true;
  }

  std::set<std::int64_t> selected_frame_units;
  for (std::size_t index = 0u; index < frame_count; ++index) {
    selected_frame_units.insert(frames[index].to_frame_units());
  }
  const std::size_t before_count = channel->keyframes.size();
  channel->keyframes.erase(
      std::remove_if(
          channel->keyframes.begin(), channel->keyframes.end(),
          [&selected_frame_units](const AnimationKeyframe &keyframe) {
            return selected_frame_units.count(keyframe.frame.to_frame_units()) >
                   0u;
          }),
      channel->keyframes.end());
  if (channel->keyframes.size() == before_count) {
    return true;
  }
  if (channel->keyframes.empty()) {
    layer->animation.channels.erase(
        std::remove_if(layer->animation.channels.begin(),
                       layer->animation.channels.end(),
                       [domain, slot_index, component_index, effect_instance_id,
                        effect_parameter_id](const AnimationChannel &entry) {
                         const bool slot_matches =
                             domain == PropertyDomain::LayerEffect ||
                             entry.slot_index == slot_index;
                         return entry.domain == domain &&
                                slot_matches &&
                                entry.component_index == component_index &&
                                entry.effect_instance_id == effect_instance_id &&
                                entry.parameter_id == effect_parameter_id;
                       }),
        layer->animation.channels.end());
  }
  mark_layer_animation_changed(*composition, *layer, domain);
  return true;
}

bool move_layer_property_keyframes(
    ProjectDocument &document, std::uint32_t composition_id,
    std::uint32_t layer_id, PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, const FrameTime *frames,
    std::size_t frame_count, FrameTime frame_delta,
    std::uint64_t effect_instance_id,
    std::string_view effect_parameter_id) {
  const std::int64_t frame_delta_units = frame_delta.to_frame_units();
  if (!frames || frame_count == 0u || frame_delta_units == 0) {
    return false;
  }

  Composition *composition = nullptr;
  Layer *layer = find_editable_layer_for_animation(document, composition_id,
                                                   layer_id, &composition);
  if (!layer || !composition) {
    return false;
  }

  AnimationChannel *channel = find_animation_channel(
      layer->animation, domain, slot_index, component_index,
      effect_instance_id, effect_parameter_id);
  if (!channel) {
    return true;
  }

  std::set<std::int64_t> selected_frame_units;
  for (std::size_t index = 0u; index < frame_count; ++index) {
    selected_frame_units.insert(frames[index].to_frame_units());
  }
  std::set<std::int64_t> target_frame_units;
  for (const AnimationKeyframe &keyframe : channel->keyframes) {
    const std::int64_t keyframe_units = keyframe.frame.to_frame_units();
    if (selected_frame_units.count(keyframe_units) == 0u) {
      continue;
    }
    const std::int64_t moved_frame_units = keyframe_units + frame_delta_units;
    if (moved_frame_units < 0 ||
        moved_frame_units >=
            static_cast<std::int64_t>(composition->duration_frames) *
                static_cast<std::int64_t>(FrameTime::kSubframeResolution) ||
        !target_frame_units.insert(moved_frame_units).second) {
      return false;
    }
  }

  for (const AnimationKeyframe &keyframe : channel->keyframes) {
    const std::int64_t keyframe_units = keyframe.frame.to_frame_units();
    if (selected_frame_units.count(keyframe_units) != 0u) {
      continue;
    }
    if (target_frame_units.count(keyframe_units) != 0u) {
      return false;
    }
  }

  bool moved = false;
  for (AnimationKeyframe &keyframe : channel->keyframes) {
    const std::int64_t keyframe_units = keyframe.frame.to_frame_units();
    if (selected_frame_units.count(keyframe_units) == 0u) {
      continue;
    }
    keyframe.frame =
        FrameTime::from_frame_units(keyframe_units + frame_delta_units);
    moved = true;
  }
  if (!moved) {
    return true;
  }
  std::sort(channel->keyframes.begin(), channel->keyframes.end(),
            [](const AnimationKeyframe &lhs, const AnimationKeyframe &rhs) {
              return lhs.frame.to_frame_units() < rhs.frame.to_frame_units();
            });
  mark_layer_animation_changed(*composition, *layer, domain);
  return true;
}

bool set_layer_property_keyframe_interpolation(
    ProjectDocument &document, std::uint32_t composition_id,
    std::uint32_t layer_id, PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, const FrameTime *frames,
    std::size_t frame_count, AnimationInterpolationMode interpolation,
    std::uint64_t effect_instance_id,
    std::string_view effect_parameter_id) {
  if (!frames || frame_count == 0u) {
    return false;
  }

  Composition *composition = nullptr;
  Layer *layer = find_editable_layer_for_animation(document, composition_id,
                                                   layer_id, &composition);
  if (!layer || !composition) {
    return false;
  }

  AnimationChannel *channel = find_animation_channel(
      layer->animation, domain, slot_index, component_index,
      effect_instance_id, effect_parameter_id);
  if (!channel) {
    return true;
  }

  std::set<std::int64_t> selected_frame_units;
  for (std::size_t index = 0u; index < frame_count; ++index) {
    selected_frame_units.insert(frames[index].to_frame_units());
  }
  bool changed = false;
  for (AnimationKeyframe &keyframe : channel->keyframes) {
    if (selected_frame_units.count(keyframe.frame.to_frame_units()) == 0u) {
      continue;
    }
    if (keyframe.interpolation == interpolation) {
      continue;
    }
    keyframe.interpolation = interpolation;
    changed = true;
  }
  if (changed) {
    mark_layer_animation_changed(*composition, *layer, domain);
  }
  return true;
}

bool set_layer_property_keyframe_tangents(
    ProjectDocument &document, std::uint32_t composition_id,
    std::uint32_t layer_id, PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, const FrameTime *frames,
    std::size_t frame_count, AnimationTangentMode in_tangent_mode,
    AnimationTangentMode out_tangent_mode, float in_tangent_slope,
    float out_tangent_slope, float in_tangent_frame_delta,
    float out_tangent_frame_delta, std::uint64_t effect_instance_id,
    std::string_view effect_parameter_id) {
  if (!frames || frame_count == 0u || !std::isfinite(in_tangent_slope) ||
      !std::isfinite(out_tangent_slope) ||
      !std::isfinite(in_tangent_frame_delta) ||
      !std::isfinite(out_tangent_frame_delta)) {
    return false;
  }

  Composition *composition = nullptr;
  Layer *layer = find_editable_layer_for_animation(document, composition_id,
                                                   layer_id, &composition);
  if (!layer || !composition) {
    return false;
  }

  AnimationChannel *channel = find_animation_channel(
      layer->animation, domain, slot_index, component_index,
      effect_instance_id, effect_parameter_id);
  if (!channel) {
    return true;
  }

  std::set<std::int64_t> selected_frame_units;
  for (std::size_t index = 0u; index < frame_count; ++index) {
    selected_frame_units.insert(frames[index].to_frame_units());
  }
  bool changed = false;
  for (std::size_t keyframe_index = 0u;
       keyframe_index < channel->keyframes.size(); ++keyframe_index) {
    AnimationKeyframe &keyframe = channel->keyframes[keyframe_index];
    if (selected_frame_units.count(keyframe.frame.to_frame_units()) == 0u) {
      continue;
    }
    float next_in_tangent_frame_delta = in_tangent_frame_delta;
    float next_out_tangent_frame_delta = out_tangent_frame_delta;
    if (in_tangent_mode == AnimationTangentMode::Auto ||
        in_tangent_mode == AnimationTangentMode::AutoClamped ||
        in_tangent_mode == AnimationTangentMode::Vector) {
      next_in_tangent_frame_delta = 0.0f;
    } else if (keyframe_index > 0u) {
      const float segment_frame_delta =
          static_cast<float>(
              keyframe.frame.to_frame_units() -
              channel->keyframes[keyframe_index - 1u].frame.to_frame_units()) /
          static_cast<float>(FrameTime::kSubframeResolution);
      next_in_tangent_frame_delta = clamp_animation_bezier_explicit_frame_delta(
          next_in_tangent_frame_delta, segment_frame_delta);
    } else {
      next_in_tangent_frame_delta =
          std::max(std::abs(next_in_tangent_frame_delta), 0.000001f);
    }
    if (out_tangent_mode == AnimationTangentMode::Auto ||
        out_tangent_mode == AnimationTangentMode::AutoClamped ||
        out_tangent_mode == AnimationTangentMode::Vector) {
      next_out_tangent_frame_delta = 0.0f;
    } else if (keyframe_index + 1u < channel->keyframes.size()) {
      const float segment_frame_delta =
          static_cast<float>(
              channel->keyframes[keyframe_index + 1u].frame.to_frame_units() -
              keyframe.frame.to_frame_units()) /
          static_cast<float>(FrameTime::kSubframeResolution);
      next_out_tangent_frame_delta =
          clamp_animation_bezier_explicit_frame_delta(
              next_out_tangent_frame_delta, segment_frame_delta);
    } else {
      next_out_tangent_frame_delta =
          std::max(std::abs(next_out_tangent_frame_delta), 0.000001f);
    }
    if (keyframe.in_tangent_mode == in_tangent_mode &&
        keyframe.out_tangent_mode == out_tangent_mode &&
        keyframe.in_tangent_slope == in_tangent_slope &&
        keyframe.out_tangent_slope == out_tangent_slope &&
        keyframe.in_tangent_frame_delta == next_in_tangent_frame_delta &&
        keyframe.out_tangent_frame_delta == next_out_tangent_frame_delta) {
      continue;
    }
    keyframe.in_tangent_mode = in_tangent_mode;
    keyframe.out_tangent_mode = out_tangent_mode;
    keyframe.in_tangent_slope = in_tangent_slope;
    keyframe.out_tangent_slope = out_tangent_slope;
    keyframe.in_tangent_frame_delta = next_in_tangent_frame_delta;
    keyframe.out_tangent_frame_delta = next_out_tangent_frame_delta;
    changed = true;
  }
  if (changed) {
    mark_layer_animation_changed(*composition, *layer, domain);
  }
  return true;
}

bool delete_layer(ProjectDocument &document, std::uint32_t composition_id,
                  std::uint32_t layer_id) {
  if (layer_id == 0u) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }

  auto layer_it = std::find_if(
      composition->layers.begin(), composition->layers.end(),
      [layer_id](const Layer &layer) { return layer.id == layer_id; });
  if (layer_it == composition->layers.end()) {
    return false;
  }

  composition->layers.erase(layer_it);
  if (composition->active_layer_id == layer_id) {
    composition->active_layer_id = 0u;
  }
  // Phase 2: if the deleted layer was a mask source for some other layer
  // in this composition, clear the now-dangling reference. Phase 8 will
  // also need to scan cross-composition if masks ever leave the source
  // composition (they don't yet, by rule).
  remove_masks_referencing_source(*composition, layer_id);
  ++composition->render_revision;
  ++composition->structure_revision;
  return true;
}

bool move_layer(ProjectDocument &document, std::uint32_t composition_id,
                std::uint32_t layer_id, std::uint32_t before_layer_id) {
  if (layer_id == 0u) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }

  std::size_t layer_index = composition->layers.size();
  std::size_t before_index = composition->layers.size();
  for (std::size_t index = 0u; index < composition->layers.size(); ++index) {
    const std::uint32_t current_id = composition->layers[index].id;
    if (current_id == layer_id) {
      layer_index = index;
    }
    if (before_layer_id != 0u && current_id == before_layer_id) {
      before_index = index;
    }
  }
  if (layer_index == composition->layers.size()) {
    return false;
  }
  if (before_layer_id != 0u && before_index == composition->layers.size()) {
    return false;
  }
  if (before_layer_id == layer_id || layer_index == before_index ||
      layer_index + 1u == before_index) {
    return true;
  }
  if (before_layer_id == 0u && layer_index + 1u == composition->layers.size()) {
    return true;
  }

  Layer moving = std::move(composition->layers[layer_index]);
  composition->layers.erase(composition->layers.begin() + layer_index);
  if (before_layer_id != 0u && layer_index < before_index) {
    --before_index;
  }
  const std::size_t insert_index =
      before_layer_id == 0u ? composition->layers.size() : before_index;
  composition->layers.insert(composition->layers.begin() + insert_index,
                             std::move(moving));
  ++composition->render_revision;
  ++composition->structure_revision;
  return true;
}

Layer *create_raster_layer(ProjectDocument &document,
                           std::uint32_t composition_id,
                           ExposureCreationMode creation_mode,
                           std::uint32_t label_slot) {
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition || composition->width == 0u || composition->height == 0u ||
      label_slot > 16u) {
    return nullptr;
  }

  const std::uint32_t layer_id = next_layer_id(*composition);
  Layer layer;
  layer.id = layer_id;
  layer.name = "Paint " + std::to_string(layer_id);
  layer.label_slot = label_slot;
  layer.kind = LayerKind::Raster;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.frame_range.start_frame = 0;
  layer.frame_range.end_frame_exclusive =
      static_cast<std::int64_t>(composition->duration_frames);
  layer.transform.anchor = {static_cast<float>(composition->width) * 0.5f,
                            static_cast<float>(composition->height) * 0.5f};
  layer.render_revision = 1u;
  layer.transform_revision = 1u;
  layer.content_revision = 1u;

  RasterLayer &raster_layer = layer.content.raster;
  raster_layer.width = composition->width;
  raster_layer.height = composition->height;
  raster_layer.creation_mode = creation_mode;
  raster_layer.fixed_exposure_length = EngineDefaults::kFixedExposureLength;
  raster_layer.pre_behavior =
      static_cast<PrePostBehavior>(EngineDefaults::kPreBehavior);
  raster_layer.post_behavior =
      static_cast<PrePostBehavior>(EngineDefaults::kPostBehavior);
  raster_layer.drawing_token = 1u;

  composition->layers.push_back(layer);
  composition->active_layer_id = layer_id;
  ++composition->render_revision;
  ++composition->structure_revision;
  return &composition->layers.back();
}

bool composition_reference_would_cycle(const ProjectDocument &document,
                                       std::uint32_t parent_composition_id,
                                       std::uint32_t source_composition_id) {
  if (parent_composition_id == source_composition_id) {
    return true;
  }
  std::vector<std::uint32_t> stack;
  return composition_reaches(document, source_composition_id,
                             parent_composition_id, &stack);
}

Layer *create_composition_layer(ProjectDocument &document,
                                std::uint32_t parent_composition_id,
                                std::uint32_t source_composition_id,
                                std::uint32_t label_slot) {
  Composition *parent = find_composition_by_id(document, parent_composition_id);
  const Composition *source =
      find_composition_by_id(document, source_composition_id);
  if (!parent || !source || label_slot > 16u) {
    return nullptr;
  }
  if (composition_reference_would_cycle(document, parent_composition_id,
                                        source_composition_id)) {
    return nullptr;
  }

  const std::uint32_t layer_id = next_layer_id(*parent);
  Layer layer;
  layer.id = layer_id;
  layer.name = "Composition " + std::to_string(source_composition_id);
  layer.label_slot = label_slot;
  layer.kind = LayerKind::Composition;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.frame_range.start_frame = 0;
  layer.frame_range.end_frame_exclusive =
      static_cast<std::int64_t>(parent->duration_frames);
  layer.content.composition.source_composition_id = source_composition_id;
  layer.transform.anchor = {static_cast<float>(source->width) * 0.5f,
                            static_cast<float>(source->height) * 0.5f};
  layer.render_revision = 1u;
  layer.transform_revision = 1u;
  layer.content_revision = 1u;

  parent->layers.push_back(layer);
  ++parent->render_revision;
  ++parent->structure_revision;
  return &parent->layers.back();
}

Layer *create_adjustment_layer(ProjectDocument &document,
                               std::uint32_t composition_id,
                               std::uint32_t label_slot) {
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition || label_slot > 16u) {
    return nullptr;
  }

  const std::uint32_t layer_id = next_layer_id(*composition);
  Layer layer;
  layer.id = layer_id;
  layer.name = "Adjustment " + std::to_string(layer_id);
  layer.label_slot = label_slot;
  layer.kind = LayerKind::Adjustment;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.frame_range.start_frame = 0;
  layer.frame_range.end_frame_exclusive =
      static_cast<std::int64_t>(composition->duration_frames);
  layer.transform.anchor = {static_cast<float>(composition->width) * 0.5f,
                            static_cast<float>(composition->height) * 0.5f};
  layer.render_revision = 1u;
  layer.transform_revision = 1u;
  layer.content_revision = 1u;

  composition->layers.push_back(layer);
  composition->active_layer_id = layer_id;
  ++composition->render_revision;
  ++composition->structure_revision;
  return &composition->layers.back();
}

Layer *create_solid_layer(ProjectDocument &document,
                          std::uint32_t composition_id,
                          std::array<float, 4> rgba,
                          std::uint32_t label_slot,
                          const std::string &name) {
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition || label_slot > 16u) {
    return nullptr;
  }
  for (float component : rgba) {
    if (!std::isfinite(component)) {
      return nullptr;
    }
  }

  const std::uint32_t layer_id = next_layer_id(*composition);
  Layer layer;
  layer.id = layer_id;
  layer.name = name.empty() ? "Solid " + std::to_string(layer_id) : name;
  layer.label_slot = label_slot;
  layer.kind = LayerKind::Solid;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.solid_rgba = rgba;
  layer.frame_range.start_frame = 0;
  layer.frame_range.end_frame_exclusive =
      static_cast<std::int64_t>(composition->duration_frames);
  layer.transform.anchor = {static_cast<float>(composition->width) * 0.5f,
                            static_cast<float>(composition->height) * 0.5f};
  layer.render_revision = 1u;
  layer.transform_revision = 1u;
  layer.content_revision = 1u;

  composition->layers.push_back(layer);
  composition->active_layer_id = layer_id;
  ++composition->render_revision;
  ++composition->structure_revision;
  return &composition->layers.back();
}

Layer *create_media_layer(ProjectDocument &document,
                          std::uint32_t composition_id,
                          const MediaLayerContent &content,
                          FrameRange frame_range, std::uint32_t label_slot,
                          const std::string &name) {
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition || label_slot > 16u || frame_range.start_frame < 0 ||
      frame_range.end_frame_exclusive <= frame_range.start_frame ||
      frame_range.end_frame_exclusive >
          static_cast<std::int64_t>(composition->duration_frames) ||
      !media_content_schema_valid(content)) {
    return nullptr;
  }

  const std::uint32_t layer_id = next_layer_id(*composition);
  Layer layer;
  layer.id = layer_id;
  layer.name = name.empty() ? "Media " + std::to_string(layer_id) : name;
  layer.label_slot = label_slot;
  layer.kind = LayerKind::Media;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.frame_range = frame_range;
  layer.content.media = content;
  layer.transform.anchor = {static_cast<float>(content.width) * 0.5f,
                            static_cast<float>(content.height) * 0.5f};
  layer.render_revision = 1u;
  layer.transform_revision = 1u;
  layer.content_revision = 1u;

  composition->layers.push_back(layer);
  composition->active_layer_id = layer_id;
  ++composition->render_revision;
  ++composition->structure_revision;
  return &composition->layers.back();
}

Layer *create_audio_layer(ProjectDocument &document,
                          std::uint32_t composition_id,
                          const AudioLayerContent &content,
                          FrameRange frame_range, std::uint32_t label_slot,
                          const std::string &name) {
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition || label_slot > 16u || frame_range.start_frame < 0 ||
      frame_range.end_frame_exclusive <= frame_range.start_frame ||
      frame_range.end_frame_exclusive >
          static_cast<std::int64_t>(composition->duration_frames) ||
      !audio_content_schema_valid(content)) {
    return nullptr;
  }

  const std::uint32_t layer_id = next_layer_id(*composition);
  Layer layer;
  layer.id = layer_id;
  layer.name = name.empty() ? "Audio " + std::to_string(layer_id) : name;
  layer.label_slot = label_slot;
  layer.kind = LayerKind::Audio;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.frame_range = frame_range;
  layer.content.audio = content;
  layer.render_revision = 1u;
  layer.transform_revision = 1u;
  layer.content_revision = 1u;

  composition->layers.push_back(layer);
  composition->active_layer_id = layer_id;
  ++composition->render_revision;
  ++composition->structure_revision;
  return &composition->layers.back();
}

bool precompose_layers(ProjectDocument &document,
                       std::uint32_t parent_composition_id,
                       const std::uint32_t *layer_ids, std::size_t layer_count,
                       const std::string &name,
                       PrecomposeLayersResult *out_result,
                       std::uint32_t label_slot) {
  if (!layer_ids || layer_count < 2u || !composition_name_valid(name) ||
      label_slot > 16u || !out_result) {
    return false;
  }
  *out_result = PrecomposeLayersResult{};

  Composition *parent = find_composition_by_id(document, parent_composition_id);
  if (!parent || parent->width == 0u || parent->height == 0u ||
      parent->duration_frames == 0u) {
    return false;
  }

  std::vector<std::uint32_t> selected_ids;
  selected_ids.reserve(layer_count);
  for (std::size_t index = 0u; index < layer_count; ++index) {
    const std::uint32_t layer_id = layer_ids[index];
    if (layer_id == 0u ||
        std::find(selected_ids.begin(), selected_ids.end(), layer_id) !=
            selected_ids.end() ||
        !find_layer_by_id(*parent, layer_id)) {
      return false;
    }
    selected_ids.push_back(layer_id);
  }
  for (const Layer &layer : parent->layers) {
    const bool target_selected =
        std::find(selected_ids.begin(), selected_ids.end(), layer.id) !=
        selected_ids.end();
    for (const LayerMaskSlot &slot : layer.masks) {
      const bool source_selected =
          std::find(selected_ids.begin(), selected_ids.end(),
                    slot.source_layer_id) != selected_ids.end();
      if (target_selected != source_selected) {
        return false;
      }
    }
  }

  const std::uint32_t new_composition_id = next_composition_id(document);
  const std::uint32_t precomp_layer_id = next_layer_id(*parent);
  const FrameIndex parent_duration =
      static_cast<FrameIndex>(parent->duration_frames);
  FrameIndex selected_start = parent_duration;
  FrameIndex selected_end = 0;
  for (const Layer &layer : parent->layers) {
    if (std::find(selected_ids.begin(), selected_ids.end(), layer.id) ==
        selected_ids.end()) {
      continue;
    }
    selected_start = std::min(selected_start, layer.frame_range.start_frame);
    selected_end =
        std::max(selected_end, layer.frame_range.end_frame_exclusive);
  }
  selected_start = std::max<FrameIndex>(0, selected_start);
  selected_end = std::min(parent_duration, selected_end);
  if (selected_end <= selected_start) {
    selected_start = 0;
    selected_end = parent_duration;
  }

  Composition precomp;
  precomp.id = new_composition_id;
  precomp.name = name;
  precomp.width = parent->width;
  precomp.height = parent->height;
  precomp.fps_num = parent->fps_num;
  precomp.fps_den = parent->fps_den;
  precomp.duration_frames = parent->duration_frames;
  precomp.bg_rgba = EngineDefaults::kNewCompositionBackgroundRgba;
  precomp.active_frame = parent->active_frame;
  precomp.active_layer_id = selected_ids.front();
  precomp.onion_skin = parent->onion_skin;
  precomp.render_revision = 1u;
  precomp.structure_revision = 1u;

  Layer precomp_layer;
  precomp_layer.id = precomp_layer_id;
  precomp_layer.name = precomp.name;
  precomp_layer.label_slot = label_slot;
  precomp_layer.kind = LayerKind::Composition;
  precomp_layer.visible = true;
  precomp_layer.opacity = 1.0f;
  precomp_layer.frame_range.start_frame = selected_start;
  precomp_layer.frame_range.end_frame_exclusive = selected_end;
  precomp_layer.content.composition.source_composition_id = new_composition_id;
  precomp_layer.transform.anchor = {static_cast<float>(precomp.width) * 0.5f,
                                    static_cast<float>(precomp.height) * 0.5f};
  precomp_layer.render_revision = 1u;
  precomp_layer.transform_revision = 1u;
  precomp_layer.content_revision = 1u;

  std::vector<Layer> next_parent_layers;
  next_parent_layers.reserve(parent->layers.size() - layer_count + 1u);

  bool inserted_precomp_layer = false;
  for (const Layer &layer : parent->layers) {
    const bool selected = std::find(selected_ids.begin(), selected_ids.end(),
                                    layer.id) != selected_ids.end();
    if (selected) {
      if (!inserted_precomp_layer) {
        next_parent_layers.push_back(precomp_layer);
        inserted_precomp_layer = true;
      }

      Layer moved_layer = layer;
      if (const RasterLayer *moved_raster = raster_content(moved_layer)) {
        std::vector<DrawingId> drawing_ids;
        if (!collect_raster_drawing_ids(*moved_raster, &drawing_ids)) {
          return false;
        }
        for (const DrawingId drawing_id : drawing_ids) {
          out_result->raster_runtime_remaps.push_back(RasterRuntimeRemap{
              parent_composition_id, moved_layer.id, drawing_id,
              new_composition_id, moved_layer.id, drawing_id});
        }
      }
      precomp.layers.push_back(std::move(moved_layer));
      continue;
    }

    Layer kept_layer = layer;
    next_parent_layers.push_back(std::move(kept_layer));
  }

  if (!inserted_precomp_layer || precomp.layers.size() != layer_count) {
    return false;
  }

  parent->layers = std::move(next_parent_layers);
  parent->active_layer_id = precomp_layer_id;
  ++parent->render_revision;
  ++parent->structure_revision;

  document.compositions.push_back(std::move(precomp));
  out_result->composition_id = new_composition_id;
  out_result->layer_id = precomp_layer_id;
  return validate_raster_layer_schema(document);
}

bool resolve_raster_drawing_for_frame(const RasterLayer &raster_layer,
                                      FrameTime frame,
                                      DrawingId *out_drawing_id) {
  if (!out_drawing_id) {
    return false;
  }
  *out_drawing_id = kInvalidDrawingId;

  RasterDrawingResolveResult result;
  if (!resolve_drawing_for_frame(raster_layer, frame, &result)) {
    return false;
  }
  *out_drawing_id = result.drawing_id;
  return true;
}

const LayerTransform *
find_layer_source_instance_transform(const Layer &layer,
                                     std::uint64_t source_instance_id) {
  if (source_instance_id == 0u) {
    return nullptr;
  }
  const auto it = layer.source_instance_transforms.find(source_instance_id);
  if (it == layer.source_instance_transforms.end()) {
    return nullptr;
  }
  return &it->second;
}

bool get_layer_source_instance_transform(const ProjectDocument &document,
                                         std::uint32_t composition_id,
                                         std::uint32_t layer_id,
                                         std::uint64_t source_instance_id,
                                         LayerTransform *out_transform) {
  if (!out_transform || source_instance_id == 0u) {
    return false;
  }
  const Composition *composition =
      find_composition_by_id(document, composition_id);
  const Layer *layer =
      composition ? find_layer_by_id(*composition, layer_id) : nullptr;
  if (!layer) {
    return false;
  }
  if (const LayerTransform *transform_override =
          find_layer_source_instance_transform(*layer, source_instance_id)) {
    *out_transform = *transform_override;
  } else {
    *out_transform = LayerTransform{};
  }
  return true;
}

bool set_layer_source_instance_transform(ProjectDocument &document,
                                         std::uint32_t composition_id,
                                         std::uint32_t layer_id,
                                         std::uint64_t source_instance_id,
                                         const LayerTransform &transform) {
  if (source_instance_id == 0u || !layer_transform_is_finite(transform)) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  Layer *layer =
      composition ? find_layer_by_id(*composition, layer_id) : nullptr;
  if (!composition || !layer) {
    return false;
  }

  const auto [it, inserted] = layer->source_instance_transforms.try_emplace(
      source_instance_id, transform);
  if (!inserted) {
    if (it->second.position == transform.position &&
        it->second.scale == transform.scale &&
        it->second.rotation_radians == transform.rotation_radians &&
        it->second.anchor == transform.anchor) {
      return true;
    }
    it->second = transform;
  }
  ++layer->transform_revision;
  ++layer->render_revision;
  ++composition->render_revision;
  return true;
}

bool reset_layer_source_instance_transform(ProjectDocument &document,
                                           std::uint32_t composition_id,
                                           std::uint32_t layer_id,
                                           std::uint64_t source_instance_id) {
  if (source_instance_id == 0u) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  Layer *layer =
      composition ? find_layer_by_id(*composition, layer_id) : nullptr;
  if (!composition || !layer) {
    return false;
  }

  const auto it = layer->source_instance_transforms.find(source_instance_id);
  if (it == layer->source_instance_transforms.end()) {
    return true;
  }
  layer->source_instance_transforms.erase(it);
  ++layer->transform_revision;
  ++layer->render_revision;
  ++composition->render_revision;
  return true;
}

bool resolve_raster_drawing_for_onion_skin(const RasterLayer &raster_layer,
                                           FrameTime frame,
                                           DrawingId *out_drawing_id) {
  if (!out_drawing_id) {
    return false;
  }
  *out_drawing_id = kInvalidDrawingId;

  RasterDrawingResolveResult result;
  if (!resolve_drawing_for_frame(raster_layer, frame, &result)) {
    if (onion_skin_project_debug_enabled()) {
      ENGINE_LOG(
          "[onion.debug] resolve frame=%lld failed state=%s exposures=%llu",
          static_cast<long long>(frame.frame_index),
          exposure_resolve_state_name(result.state),
          static_cast<unsigned long long>(raster_layer.exposures.size()));
    }
    return false;
  }
  *out_drawing_id = result.drawing_id;
  if (onion_skin_project_debug_enabled()) {
    ENGINE_LOG("[onion.debug] resolve frame=%lld drawing=%llu span=%llu "
               "state=%s exposures=%llu",
               static_cast<long long>(frame.frame_index),
               static_cast<unsigned long long>(result.drawing_id),
               static_cast<unsigned long long>(result.span_index),
               exposure_resolve_state_name(result.state),
               static_cast<unsigned long long>(raster_layer.exposures.size()));
  }
  return true;
}

bool target_accepts_payload(const ProjectDocument &document,
                            const RasterLayer &target_raster,
                            DrawingId drawing_id);

namespace {

bool push_onion_drawing_if_useful(
    const RasterLayer &raster_layer, FrameTime frame,
    DrawingId current_drawing_id,
    const std::vector<DrawingId> *excluded_drawings,
    std::vector<DrawingId> *drawings) {
  if (!drawings) {
    return false;
  }

  DrawingId drawing_id = kInvalidDrawingId;
  if (!resolve_raster_drawing_for_onion_skin(raster_layer, frame,
                                             &drawing_id) ||
      drawing_id == kInvalidDrawingId || drawing_id == current_drawing_id) {
    if (onion_skin_project_debug_enabled()) {
      ENGINE_LOG("[onion.debug] candidate reject frame=%lld drawing=%llu "
                 "current=%llu reason=%s",
                 static_cast<long long>(frame.frame_index),
                 static_cast<unsigned long long>(drawing_id),
                 static_cast<unsigned long long>(current_drawing_id),
                 drawing_id == kInvalidDrawingId
                     ? "invalid_or_unresolved"
                     : (drawing_id == current_drawing_id ? "current_drawing"
                                                         : "resolve_failed"));
    }
    return false;
  }

  if (std::find(drawings->begin(), drawings->end(), drawing_id) !=
      drawings->end()) {
    if (onion_skin_project_debug_enabled()) {
      ENGINE_LOG("[onion.debug] candidate reject frame=%lld drawing=%llu "
                 "current=%llu reason=duplicate_same_side",
                 static_cast<long long>(frame.frame_index),
                 static_cast<unsigned long long>(drawing_id),
                 static_cast<unsigned long long>(current_drawing_id));
    }
    return false;
  }
  if (excluded_drawings &&
      std::find(excluded_drawings->begin(), excluded_drawings->end(),
                drawing_id) != excluded_drawings->end()) {
    if (onion_skin_project_debug_enabled()) {
      ENGINE_LOG("[onion.debug] candidate reject frame=%lld drawing=%llu "
                 "current=%llu reason=duplicate_opposite_side",
                 static_cast<long long>(frame.frame_index),
                 static_cast<unsigned long long>(drawing_id),
                 static_cast<unsigned long long>(current_drawing_id));
    }
    return false;
  }

  drawings->push_back(drawing_id);
  if (onion_skin_project_debug_enabled()) {
    ENGINE_LOG("[onion.debug] candidate accept frame=%lld drawing=%llu "
               "current=%llu side_count=%llu",
               static_cast<long long>(frame.frame_index),
               static_cast<unsigned long long>(drawing_id),
               static_cast<unsigned long long>(current_drawing_id),
               static_cast<unsigned long long>(drawings->size()));
  }
  return true;
}

bool push_onion_drawing_id_if_useful(
    FrameIndex sample_frame, DrawingId drawing_id, DrawingId current_drawing_id,
    const std::vector<DrawingId> *excluded_drawings,
    std::vector<DrawingId> *drawings) {
  if (!drawings) {
    return false;
  }

  if (drawing_id == kInvalidDrawingId || drawing_id == current_drawing_id) {
    if (onion_skin_project_debug_enabled()) {
      ENGINE_LOG("[onion.debug] candidate reject frame=%lld drawing=%llu "
                 "current=%llu reason=%s",
                 static_cast<long long>(sample_frame),
                 static_cast<unsigned long long>(drawing_id),
                 static_cast<unsigned long long>(current_drawing_id),
                 drawing_id == kInvalidDrawingId ? "invalid_or_unresolved"
                                                 : "current_drawing");
    }
    return false;
  }
  if (std::find(drawings->begin(), drawings->end(), drawing_id) !=
      drawings->end()) {
    if (onion_skin_project_debug_enabled()) {
      ENGINE_LOG("[onion.debug] candidate reject frame=%lld drawing=%llu "
                 "current=%llu reason=duplicate_same_side",
                 static_cast<long long>(sample_frame),
                 static_cast<unsigned long long>(drawing_id),
                 static_cast<unsigned long long>(current_drawing_id));
    }
    return false;
  }
  if (excluded_drawings &&
      std::find(excluded_drawings->begin(), excluded_drawings->end(),
                drawing_id) != excluded_drawings->end()) {
    if (onion_skin_project_debug_enabled()) {
      ENGINE_LOG("[onion.debug] candidate reject frame=%lld drawing=%llu "
                 "current=%llu reason=duplicate_opposite_side",
                 static_cast<long long>(sample_frame),
                 static_cast<unsigned long long>(drawing_id),
                 static_cast<unsigned long long>(current_drawing_id));
    }
    return false;
  }

  drawings->push_back(drawing_id);
  if (onion_skin_project_debug_enabled()) {
    ENGINE_LOG("[onion.debug] candidate accept frame=%lld drawing=%llu "
               "current=%llu side_count=%llu",
               static_cast<long long>(sample_frame),
               static_cast<unsigned long long>(drawing_id),
               static_cast<unsigned long long>(current_drawing_id),
               static_cast<unsigned long long>(drawings->size()));
  }
  return true;
}

void collect_timeline_frame_onion_drawings(
    const RasterLayer &raster_layer, FrameTime frame,
    std::int64_t duration_frames, const OnionSkinSettings &settings,
    DrawingId current_drawing_id, std::vector<DrawingId> *out_previous_drawings,
    std::vector<DrawingId> *out_next_drawings) {
  for (std::uint32_t offset = 1u; offset <= settings.previous_count; ++offset) {
    const std::int64_t frame_index =
        frame.frame_index - static_cast<std::int64_t>(offset);
    if (frame_index < 0) {
      continue;
    }
    push_onion_drawing_if_useful(raster_layer, FrameTime{frame_index},
                                 current_drawing_id, nullptr,
                                 out_previous_drawings);
  }

  for (std::uint32_t offset = 1u; offset <= settings.next_count; ++offset) {
    const std::int64_t frame_index =
        frame.frame_index + static_cast<std::int64_t>(offset);
    if (frame_index >= duration_frames) {
      continue;
    }
    push_onion_drawing_if_useful(raster_layer, FrameTime{frame_index},
                                 current_drawing_id, out_previous_drawings,
                                 out_next_drawings);
  }
}

void collect_distinct_drawing_onion_drawings(
    const RasterLayer &raster_layer, FrameTime frame,
    std::int64_t duration_frames, const OnionSkinSettings &settings,
    DrawingId current_drawing_id, std::vector<DrawingId> *out_previous_drawings,
    std::vector<DrawingId> *out_next_drawings) {
  if (!out_previous_drawings || !out_next_drawings) {
    return;
  }

  for (auto it = raster_layer.exposures.rbegin();
       it != raster_layer.exposures.rend() &&
       out_previous_drawings->size() < settings.previous_count;
       ++it) {
    if (it->start >= frame.frame_index) {
      continue;
    }
    const FrameIndex sample_frame =
        std::max<FrameIndex>(it->start, frame.frame_index - 1);
    push_onion_drawing_id_if_useful(sample_frame, it->drawing_id,
                                    current_drawing_id, nullptr,
                                    out_previous_drawings);
  }

  for (const ExposureSpan &exposure : raster_layer.exposures) {
    if (out_next_drawings->size() >= settings.next_count) {
      break;
    }
    if (span_end_exclusive(exposure) <= frame.frame_index ||
        exposure.start >= duration_frames) {
      continue;
    }
    const FrameIndex sample_frame =
        std::max<FrameIndex>(exposure.start, frame.frame_index + 1);
    if (sample_frame >= duration_frames) {
      continue;
    }
    push_onion_drawing_id_if_useful(sample_frame, exposure.drawing_id,
                                    current_drawing_id, out_previous_drawings,
                                    out_next_drawings);
  }
}

} // namespace

bool collect_raster_drawings_for_onion_skin(
    const RasterLayer &raster_layer, FrameTime frame,
    std::int64_t duration_frames, const OnionSkinSettings &settings,
    std::vector<DrawingId> *out_previous_drawings,
    std::vector<DrawingId> *out_next_drawings) {
  if (!out_previous_drawings || !out_next_drawings) {
    return false;
  }
  out_previous_drawings->clear();
  out_next_drawings->clear();

  if (onion_skin_project_debug_enabled()) {
    ENGINE_LOG(
        "[onion.debug] collect start frame=%lld duration=%lld enabled=%d "
        "sampling=%u prev_count=%u next_count=%u exposures=%llu",
        static_cast<long long>(frame.frame_index),
        static_cast<long long>(duration_frames), settings.enabled ? 1 : 0,
        static_cast<unsigned>(settings.sampling), settings.previous_count,
        settings.next_count,
        static_cast<unsigned long long>(raster_layer.exposures.size()));
    for (std::size_t index = 0u; index < raster_layer.exposures.size();
         ++index) {
      const ExposureSpan &exposure = raster_layer.exposures[index];
      ENGINE_LOG("[onion.debug] exposure index=%llu start=%lld length=%lld "
                 "drawing=%llu",
                 static_cast<unsigned long long>(index),
                 static_cast<long long>(exposure.start),
                 static_cast<long long>(exposure.length),
                 static_cast<unsigned long long>(exposure.drawing_id));
    }
  }

  if (!settings.enabled || duration_frames <= 0 || frame.to_frame_units() < 0 ||
      frame.to_frame_units() >=
          duration_frames *
              static_cast<std::int64_t>(FrameTime::kSubframeResolution)) {
    if (onion_skin_project_debug_enabled()) {
      ENGINE_LOG("[onion.debug] collect early_exit frame=%lld",
                 static_cast<long long>(frame.frame_index));
    }
    return true;
  }

  DrawingId current_drawing_id = kInvalidDrawingId;
  RasterDrawingResolveResult current;
  if (resolve_drawing_for_frame(raster_layer, frame, &current)) {
    current_drawing_id = current.drawing_id;
  }
  if (onion_skin_project_debug_enabled()) {
    ENGINE_LOG("[onion.debug] current frame=%lld resolved=%d drawing=%llu "
               "span=%llu state=%s",
               static_cast<long long>(frame.frame_index),
               current_drawing_id == kInvalidDrawingId ? 0 : 1,
               static_cast<unsigned long long>(current_drawing_id),
               static_cast<unsigned long long>(current.span_index),
               exposure_resolve_state_name(current.state));
  }

  if (settings.sampling == OnionSkinSampling::ByTimelineFrame) {
    collect_timeline_frame_onion_drawings(
        raster_layer, frame, duration_frames, settings, current_drawing_id,
        out_previous_drawings, out_next_drawings);
    if (onion_skin_project_debug_enabled()) {
      ENGINE_LOG(
          "[onion.debug] collect result sampling=timeline previous=%s next=%s",
          drawing_id_list_for_debug(*out_previous_drawings).c_str(),
          drawing_id_list_for_debug(*out_next_drawings).c_str());
    }
    return true;
  }

  collect_distinct_drawing_onion_drawings(
      raster_layer, frame, duration_frames, settings, current_drawing_id,
      out_previous_drawings, out_next_drawings);
  if (onion_skin_project_debug_enabled()) {
    ENGINE_LOG(
        "[onion.debug] collect result sampling=distinct previous=%s next=%s",
        drawing_id_list_for_debug(*out_previous_drawings).c_str(),
        drawing_id_list_for_debug(*out_next_drawings).c_str());
  }
  return true;
}

bool ensure_raster_drawing_for_edit(ProjectDocument &document,
                                    std::uint32_t composition_id,
                                    std::uint32_t layer_id, FrameTime frame,
                                    DrawingId *out_drawing_id) {
  if (!out_drawing_id) {
    return false;
  }
  *out_drawing_id = kInvalidDrawingId;

  Composition *composition = nullptr;
  Layer *layer = nullptr;
  RasterLayer *raster = nullptr;
  if (!find_raster_frame_target(document, composition_id, layer_id, frame,
                                &composition, &layer, &raster) ||
      !layer->visible) {
    return false;
  }

  RasterDrawingResolveResult resolved;
  if (resolve_drawing_for_frame(*raster, frame, &resolved) &&
      resolved.drawing_id != kInvalidDrawingId) {
    *out_drawing_id = resolved.drawing_id;
    return true;
  }

  const DrawingId new_drawing_id =
      next_raster_drawing_id(document, composition_id, layer_id);
  if (!apply_creation_mode_exposure(*raster, frame.frame_index,
                                    raster_layer_edit_end(*composition, *layer),
                                    new_drawing_id)) {
    return false;
  }
  if (!register_raster_payload(document, new_drawing_id, raster->width,
                               raster->height)) {
    return false;
  }

  if (!drawing_id_exists(document, composition_id, layer_id, new_drawing_id)) {
    return false;
  }
  mark_raster_exposure_changed(*composition, *layer, *raster);
  *out_drawing_id = new_drawing_id;
  return true;
}

bool create_blank_frame(ProjectDocument &document, std::uint32_t composition_id,
                        std::uint32_t layer_id, FrameTime frame,
                        DrawingId *out_drawing_id) {
  if (!out_drawing_id) {
    return false;
  }
  *out_drawing_id = kInvalidDrawingId;

  Composition *composition = nullptr;
  Layer *layer = nullptr;
  RasterLayer *raster = nullptr;
  if (!find_raster_frame_target(document, composition_id, layer_id, frame,
                                &composition, &layer, &raster)) {
    return false;
  }

  const DrawingId drawing_id =
      next_raster_drawing_id(document, composition_id, layer_id);
  if (!apply_creation_mode_exposure(*raster, frame.frame_index,
                                    raster_layer_edit_end(*composition, *layer),
                                    drawing_id)) {
    return false;
  }
  if (!register_raster_payload(document, drawing_id, raster->width,
                               raster->height)) {
    return false;
  }
  mark_raster_exposure_changed(*composition, *layer, *raster);
  *out_drawing_id = drawing_id;
  return true;
}

bool duplicate_drawing_at_frame(ProjectDocument &document,
                                std::uint32_t composition_id,
                                std::uint32_t layer_id, FrameTime frame,
                                DrawingId *out_source_drawing_id,
                                DrawingId *out_new_drawing_id) {
  if (!out_source_drawing_id || !out_new_drawing_id) {
    return false;
  }
  *out_source_drawing_id = kInvalidDrawingId;
  *out_new_drawing_id = kInvalidDrawingId;

  Composition *composition = nullptr;
  Layer *layer = nullptr;
  RasterLayer *raster = nullptr;
  if (!find_raster_frame_target(document, composition_id, layer_id, frame,
                                &composition, &layer, &raster)) {
    return false;
  }
  RasterDrawingResolveResult resolved;
  if (!resolve_drawing_for_frame(*raster, frame, &resolved) ||
      resolved.drawing_id == kInvalidDrawingId) {
    return false;
  }

  const DrawingId drawing_id =
      next_raster_drawing_id(document, composition_id, layer_id);
  if (!apply_creation_mode_exposure(*raster, frame.frame_index,
                                    raster_layer_edit_end(*composition, *layer),
                                    drawing_id)) {
    return false;
  }
  if (!register_raster_payload(document, drawing_id, raster->width,
                               raster->height)) {
    return false;
  }
  if (const LayerTransform *source_transform_override =
          find_layer_source_instance_transform(*layer, resolved.drawing_id)) {
    layer->source_instance_transforms.emplace(drawing_id,
                                              *source_transform_override);
  }
  mark_raster_exposure_changed(*composition, *layer, *raster);
  *out_source_drawing_id = resolved.drawing_id;
  *out_new_drawing_id = drawing_id;
  return true;
}

bool create_frame_reference_at_frame(ProjectDocument &document,
                                     std::uint32_t composition_id,
                                     std::uint32_t layer_id, FrameTime frame,
                                     DrawingId drawing_id) {
  if (drawing_id == kInvalidDrawingId ||
      !drawing_id_exists(document, composition_id, layer_id, drawing_id)) {
    return false;
  }

  Composition *composition = nullptr;
  Layer *layer = nullptr;
  RasterLayer *raster = nullptr;
  if (!find_raster_frame_target(document, composition_id, layer_id, frame,
                                &composition, &layer, &raster)) {
    return false;
  }
  if (!target_accepts_payload(document, *raster, drawing_id)) {
    return false;
  }

  if (!apply_creation_mode_exposure(*raster, frame.frame_index,
                                    raster_layer_edit_end(*composition, *layer),
                                    drawing_id)) {
    return false;
  }
  mark_raster_exposure_changed(*composition, *layer, *raster);
  return true;
}

bool delete_raster_payload_references(
    ProjectDocument &document, DrawingId drawing_id,
    std::vector<std::uint32_t> *out_changed_composition_ids) {
  if (drawing_id == kInvalidDrawingId || !out_changed_composition_ids) {
    return false;
  }

  ProjectDocument next_document = document;
  std::vector<std::uint32_t> changed_composition_ids;
  for (Composition &composition : next_document.compositions) {
    bool composition_changed = false;
    for (Layer &layer : composition.layers) {
      RasterLayer *raster = raster_content(layer);
      if (!raster) {
        continue;
      }
      bool raster_changed = false;
      bool has_pending_gap = false;
      FrameIndex pending_gap_start = 0;
      FrameIndex cumulative_shift = 0;
      std::vector<ExposureSpan> updated_exposures;
      updated_exposures.reserve(raster->exposures.size());

      std::vector<ExposureSpan> sorted_exposures = raster->exposures;
      std::sort(sorted_exposures.begin(), sorted_exposures.end(),
                [](const ExposureSpan &left, const ExposureSpan &right) {
                  return left.start < right.start;
                });

      for (const ExposureSpan &exposure : sorted_exposures) {
        FrameIndex adjusted_start = exposure.start - cumulative_shift;
        if (exposure.drawing_id == drawing_id) {
          if (!has_pending_gap) {
            pending_gap_start = adjusted_start;
            has_pending_gap = true;
          }
          raster_changed = true;
          continue;
        }

        ExposureSpan moved = exposure;
        if (has_pending_gap) {
          cumulative_shift += adjusted_start - pending_gap_start;
          adjusted_start = pending_gap_start;
          has_pending_gap = false;
        }
        moved.start = adjusted_start;
        updated_exposures.push_back(moved);
      }

      if (!raster_changed) {
        continue;
      }
      raster->exposures = std::move(updated_exposures);
      coalesce_exposure_spans(*raster);
      mark_raster_exposure_changed(composition, layer, *raster);
      composition_changed = true;
    }
    if (composition_changed) {
      changed_composition_ids.push_back(composition.id);
    }
  }

  const bool had_payload_descriptor =
      find_raster_payload_descriptor(next_document, drawing_id) != nullptr;
  if (changed_composition_ids.empty() && !had_payload_descriptor) {
    return false;
  }
  next_document.raster_payloads.erase(
      std::remove_if(next_document.raster_payloads.begin(),
                     next_document.raster_payloads.end(),
                     [drawing_id](const RasterPayloadDescriptor &payload) {
                       return payload.drawing_id == drawing_id;
                     }),
      next_document.raster_payloads.end());
  document = std::move(next_document);
  *out_changed_composition_ids = std::move(changed_composition_ids);
  return true;
}

bool delete_unused_raster_payloads(
    ProjectDocument &document, std::vector<DrawingId> *out_deleted_payloads) {
  if (!out_deleted_payloads) {
    return false;
  }
  out_deleted_payloads->clear();
  std::vector<RasterPayloadDescriptor> kept;
  kept.reserve(document.raster_payloads.size());
  for (const RasterPayloadDescriptor &payload : document.raster_payloads) {
    if (payload.drawing_id == kInvalidDrawingId || payload.width == 0u ||
        payload.height == 0u) {
      return false;
    }
    if (raster_payload_is_referenced(document, payload.drawing_id)) {
      kept.push_back(payload);
      continue;
    }
    out_deleted_payloads->push_back(payload.drawing_id);
  }
  document.raster_payloads = std::move(kept);
  return true;
}

bool insert_hold_frame(ProjectDocument &document, std::uint32_t composition_id,
                       std::uint32_t layer_id, FrameTime frame) {
  Composition *composition = nullptr;
  Layer *layer = nullptr;
  RasterLayer *raster = nullptr;
  if (!find_raster_frame_target(document, composition_id, layer_id, frame,
                                &composition, &layer, &raster)) {
    return false;
  }

  RasterDrawingResolveResult resolved;
  if (!resolve_drawing_for_frame(*raster, frame, &resolved) ||
      resolved.span_index >= raster->exposures.size()) {
    return false;
  }

  for (std::size_t index = 0u; index < raster->exposures.size(); ++index) {
    ExposureSpan &exposure = raster->exposures[index];
    if (index == resolved.span_index) {
      ++exposure.length;
    } else if (exposure.start > raster->exposures[resolved.span_index].start) {
      ++exposure.start;
    }
  }
  const FrameIndex duration =
      static_cast<FrameIndex>(composition->duration_frames);
  for (ExposureSpan &exposure : raster->exposures) {
    if (exposure.start < duration && span_end_exclusive(exposure) > duration) {
      exposure.length = duration - exposure.start;
    }
  }
  raster->exposures.erase(
      std::remove_if(raster->exposures.begin(), raster->exposures.end(),
                     [duration](const ExposureSpan &exposure) {
                       return exposure.start >= duration ||
                              exposure.length <= 0;
                     }),
      raster->exposures.end());
  coalesce_exposure_spans(*raster);
  mark_raster_exposure_changed(*composition, *layer, *raster);
  return true;
}

bool clear_exposure_at_frame(ProjectDocument &document,
                             std::uint32_t composition_id,
                             std::uint32_t layer_id, FrameTime frame) {
  Composition *composition = nullptr;
  Layer *layer = nullptr;
  RasterLayer *raster = nullptr;
  if (!find_raster_frame_target(document, composition_id, layer_id, frame,
                                &composition, &layer, &raster)) {
    return false;
  }
  if (!replace_exposure_range(*raster, frame.frame_index, 1,
                              kInvalidDrawingId)) {
    return false;
  }
  mark_raster_exposure_changed(*composition, *layer, *raster);
  return true;
}

bool set_raster_exposure_frame_range(ProjectDocument &document,
                                     std::uint32_t composition_id,
                                     std::uint32_t layer_id,
                                     FrameIndex original_start,
                                     FrameRange frame_range) {
  if (original_start < 0 || frame_range.start_frame < 0 ||
      frame_range.end_frame_exclusive <= frame_range.start_frame) {
    return false;
  }

  Composition *composition = find_composition_by_id(document, composition_id);
  Layer *layer =
      composition ? find_layer_by_id(*composition, layer_id) : nullptr;
  RasterLayer *raster = layer ? raster_content(*layer) : nullptr;
  if (!composition || composition->duration_frames == 0u || !layer || !raster) {
    return false;
  }

  const FrameIndex composition_duration =
      static_cast<FrameIndex>(composition->duration_frames);
  const FrameIndex layer_start =
      std::max<FrameIndex>(0, layer->frame_range.start_frame);
  const FrameIndex layer_end = std::min<FrameIndex>(
      composition_duration, layer->frame_range.end_frame_exclusive);
  if (layer_end <= layer_start || frame_range.start_frame < layer_start ||
      frame_range.end_frame_exclusive > layer_end) {
    return false;
  }

  auto it = std::find_if(raster->exposures.begin(), raster->exposures.end(),
                         [original_start](const ExposureSpan &exposure) {
                           return exposure.start == original_start;
                         });
  if (it == raster->exposures.end()) {
    return false;
  }

  const FrameIndex original_end = span_end_exclusive(*it);
  FrameIndex min_start = layer_start;
  FrameIndex max_end = layer_end;
  for (const ExposureSpan &exposure : raster->exposures) {
    if (&exposure == &(*it)) {
      continue;
    }
    const FrameIndex exposure_end = span_end_exclusive(exposure);
    if (exposure_end <= it->start) {
      min_start = std::max(min_start, exposure_end);
      continue;
    }
    if (exposure.start >= original_end) {
      max_end = std::min(max_end, exposure.start);
      continue;
    }
    if (exposure.start < it->start) {
      min_start = std::max(min_start, exposure_end);
    }
    if (exposure.start > it->start) {
      max_end = std::min(max_end, exposure.start);
    }
  }
  if (max_end <= min_start || frame_range.start_frame < min_start ||
      frame_range.end_frame_exclusive > max_end) {
    return false;
  }

  it->start = frame_range.start_frame;
  it->length = frame_range.end_frame_exclusive - frame_range.start_frame;
  coalesce_exposure_spans(*raster);
  mark_raster_exposure_changed(*composition, *layer, *raster);
  return true;
}

bool find_exact_exposure_span(RasterLayer &raster, FrameIndex start,
                              FrameIndex length, DrawingId drawing_id,
                              std::vector<ExposureSpan>::iterator *out_it) {
  if (!out_it || length <= 0) {
    return false;
  }
  auto it =
      std::find_if(raster.exposures.begin(), raster.exposures.end(),
                   [start, length, drawing_id](const ExposureSpan &exposure) {
                     return exposure.start == start &&
                            exposure.length == length &&
                            exposure.drawing_id == drawing_id;
                   });
  if (it == raster.exposures.end()) {
    return false;
  }
  *out_it = it;
  return true;
}

bool raster_layer_bounds(const Composition &composition, const Layer &layer,
                         FrameIndex *out_start, FrameIndex *out_end) {
  if (!out_start || !out_end || composition.duration_frames == 0u) {
    return false;
  }
  const FrameIndex duration =
      static_cast<FrameIndex>(composition.duration_frames);
  const FrameIndex start =
      std::max<FrameIndex>(0, layer.frame_range.start_frame);
  const FrameIndex end =
      std::min<FrameIndex>(duration, layer.frame_range.end_frame_exclusive);
  if (end <= start) {
    return false;
  }
  *out_start = start;
  *out_end = end;
  return true;
}

bool raster_payload_dimensions(const ProjectDocument &document,
                               DrawingId drawing_id, std::uint32_t *out_width,
                               std::uint32_t *out_height) {
  if (!out_width || !out_height || drawing_id == kInvalidDrawingId) {
    return false;
  }
  if (const RasterPayloadDescriptor *payload =
          find_raster_payload_descriptor(document, drawing_id)) {
    *out_width = payload->width;
    *out_height = payload->height;
    return payload->width > 0u && payload->height > 0u;
  }
  bool found = false;
  std::uint32_t width = 0u;
  std::uint32_t height = 0u;
  for (const Composition &composition : document.compositions) {
    for (const Layer &layer : composition.layers) {
      const RasterLayer *raster = raster_content(layer);
      if (!raster) {
        continue;
      }
      for (const ExposureSpan &exposure : raster->exposures) {
        if (exposure.drawing_id != drawing_id) {
          continue;
        }
        if (!found) {
          width = raster->width;
          height = raster->height;
          found = true;
          continue;
        }
        if (raster->width != width || raster->height != height) {
          return false;
        }
      }
    }
  }
  if (!found) {
    return false;
  }
  *out_width = width;
  *out_height = height;
  return true;
}

bool target_accepts_payload(const ProjectDocument &document,
                            const RasterLayer &target_raster,
                            DrawingId drawing_id) {
  if (drawing_id == kInvalidDrawingId) {
    return true;
  }
  std::uint32_t width = 0u;
  std::uint32_t height = 0u;
  return raster_payload_dimensions(document, drawing_id, &width, &height) &&
         target_raster.width == width && target_raster.height == height;
}

namespace {

bool raster_layer_contains_drawing_id(const RasterLayer &raster_layer,
                                      DrawingId drawing_id) {
  if (drawing_id == kInvalidDrawingId) {
    return false;
  }
  for (const ExposureSpan &exposure : raster_layer.exposures) {
    if (exposure.drawing_id == drawing_id) {
      return true;
    }
  }
  return false;
}

} // namespace

bool batch_edit_raster_exposures(ProjectDocument &document,
                                 std::uint32_t composition_id,
                                 RasterCelEditOperation operation,
                                 const RasterCelEditSpan *spans,
                                 std::size_t span_count) {
  if (!spans || span_count == 0u) {
    return false;
  }
  if (operation != RasterCelEditOperation::Move &&
      operation != RasterCelEditOperation::PasteReference &&
      operation != RasterCelEditOperation::Delete) {
    return false;
  }

  ProjectDocument next_document = document;
  Composition *composition =
      find_composition_by_id(next_document, composition_id);
  if (!composition || composition->duration_frames == 0u) {
    return false;
  }

  std::vector<std::uint32_t> changed_layer_ids;
  auto remember_changed_layer = [&changed_layer_ids](std::uint32_t layer_id) {
    if (std::find(changed_layer_ids.begin(), changed_layer_ids.end(),
                  layer_id) == changed_layer_ids.end()) {
      changed_layer_ids.push_back(layer_id);
    }
  };

  if (operation == RasterCelEditOperation::Move ||
      operation == RasterCelEditOperation::Delete) {
    for (std::size_t index = 0u; index < span_count; ++index) {
      const RasterCelEditSpan &span = spans[index];
      Layer *source_layer =
          find_layer_by_id(*composition, span.source_layer_id);
      RasterLayer *source_raster =
          source_layer
              ? find_raster_layer_by_layer_id(*composition, source_layer->id)
              : nullptr;
      if (!source_layer || source_layer->kind != LayerKind::Raster ||
          !source_raster || span.source_length <= 0) {
        return false;
      }
      std::vector<ExposureSpan>::iterator it;
      if (!find_exact_exposure_span(*source_raster, span.source_start,
                                    span.source_length, span.drawing_id, &it)) {
        return false;
      }
      source_raster->exposures.erase(it);
      remember_changed_layer(source_layer->id);
    }
  }

  if (operation == RasterCelEditOperation::Move ||
      operation == RasterCelEditOperation::PasteReference) {
    for (std::size_t index = 0u; index < span_count; ++index) {
      const RasterCelEditSpan &span = spans[index];
      Layer *target_layer =
          find_layer_by_id(*composition, span.target_layer_id);
      RasterLayer *target_raster =
          target_layer
              ? find_raster_layer_by_layer_id(*composition, target_layer->id)
              : nullptr;
      FrameIndex layer_start = 0;
      FrameIndex layer_end = 0;
      const FrameIndex target_length =
          span.target_length > 0 ? span.target_length : span.source_length;
      if (!target_layer || target_layer->kind != LayerKind::Raster ||
          !target_raster || target_length <= 0 ||
          !raster_layer_bounds(*composition, *target_layer, &layer_start,
                               &layer_end) ||
          span.target_start < layer_start ||
          span.target_start + target_length > layer_end ||
          !target_accepts_payload(document, *target_raster, span.drawing_id)) {
        return false;
      }
      if (!insert_exposure_span(*target_raster,
                                ExposureSpan{span.target_start, target_length,
                                             span.drawing_id})) {
        return false;
      }
      remember_changed_layer(target_layer->id);
    }
  }

  for (const std::uint32_t layer_id : changed_layer_ids) {
    Layer *layer = find_layer_by_id(*composition, layer_id);
    RasterLayer *raster =
        layer ? find_raster_layer_by_layer_id(*composition, layer_id) : nullptr;
    if (layer && raster) {
      mark_raster_exposure_changed(*composition, *layer, *raster);
    }
  }

  document = std::move(next_document);
  return true;
}

bool validate_raster_layer_schema(const ProjectDocument &document) {
  std::unordered_set<std::uint64_t> effect_instance_ids;
  std::uint64_t max_effect_instance_id = 0u;
  for (const Composition &composition : document.compositions) {
    for (const Layer &layer : composition.layers) {
      for (const Effect &effect : layer.effect_stack.effects) {
        if (effect.instance_id == 0u ||
            !effect_instance_ids.insert(effect.instance_id).second) {
          return false;
        }
        max_effect_instance_id =
            std::max(max_effect_instance_id, effect.instance_id);
      }
      const RasterLayer *raster = raster_content(layer);
      if (!raster) {
        continue;
      }
      if (raster->width == 0u || raster->height == 0u) {
        return false;
      }
      for (const auto &entry : layer.source_instance_transforms) {
        if (entry.first == 0u || !layer_transform_is_finite(entry.second)) {
          return false;
        }
      }
      for (std::size_t exposure_index = 0u;
           exposure_index < raster->exposures.size(); ++exposure_index) {
        const ExposureSpan &exposure = raster->exposures[exposure_index];
        if (exposure.length <= 0) {
          return false;
        }
        if (exposure.start < 0 ||
            exposure.start >=
                static_cast<FrameIndex>(composition.duration_frames)) {
          return false;
        }
        const FrameIndex exposure_end = span_end_exclusive(exposure);
        if (exposure_end <= exposure.start ||
            exposure_end >
                static_cast<FrameIndex>(composition.duration_frames)) {
          return false;
        }
        if (exposure_index > 0u) {
          const ExposureSpan &previous = raster->exposures[exposure_index - 1u];
          if (exposure.start < span_end_exclusive(previous)) {
            return false;
          }
          if (exposure.start < previous.start) {
            return false;
          }
        }
      }
    }
    std::unordered_set<std::uint64_t> mask_slot_ids;
    std::unordered_set<std::uint32_t> mask_source_ids;
    // Phase 8 mask invariants on every layer (not just raster): every
    // slot must be schema-valid, carry a stable non-zero id, reference a
    // raster source in the same composition, avoid self-reference, and a
    // source layer may appear in at most one slot across the composition.
    for (const Layer &layer : composition.layers) {
      for (const LayerMaskSlot &slot : layer.masks) {
        if (!is_supported_layer_mask_slot(slot)) {
          return false;
        }
        if (slot.source_layer_id == layer.id) {
          return false;
        }
        if (!mask_slot_ids.insert(slot.slot_id).second) {
          return false;
        }
        if (!mask_source_ids.insert(slot.source_layer_id).second) {
          return false;
        }
        const Layer *source =
            find_layer_by_id(composition, slot.source_layer_id);
        if (!source || source->kind != LayerKind::Raster) {
          return false;
        }
      }
    }
  }
  return document.next_effect_instance_id != 0u &&
         document.next_effect_instance_id > max_effect_instance_id;
}

namespace {

std::uint64_t next_layer_mask_slot_id(const ProjectDocument &document) {
  std::uint64_t max_slot_id = 0u;
  for (const Composition &composition : document.compositions) {
    for (const Layer &layer : composition.layers) {
      for (const LayerMaskSlot &slot : layer.masks) {
        max_slot_id = std::max(max_slot_id, slot.slot_id);
      }
    }
  }
  return max_slot_id + 1u;
}

// Returns the target layer in `composition` whose mask references
// `source_layer_id`, or nullptr if no such target exists.
Layer *find_target_of_mask_source(Composition &composition,
                                  std::uint32_t source_layer_id) {
  if (source_layer_id == 0u) {
    return nullptr;
  }
  for (Layer &layer : composition.layers) {
    for (const LayerMaskSlot &slot : layer.masks) {
      if (slot.source_layer_id == source_layer_id) {
        return &layer;
      }
    }
  }
  return nullptr;
}

const Layer *find_target_of_mask_source(const Composition &composition,
                                        std::uint32_t source_layer_id) {
  if (source_layer_id == 0u) {
    return nullptr;
  }
  for (const Layer &layer : composition.layers) {
    for (const LayerMaskSlot &slot : layer.masks) {
      if (slot.source_layer_id == source_layer_id) {
        return &layer;
      }
    }
  }
  return nullptr;
}

// Clear every mask slot in this composition that points at
// `source_layer_id`. Used by delete_layer cascade so removing a source
// does not leave a dangling reference on its target.
void remove_masks_referencing_source(Composition &composition,
                                     std::uint32_t source_layer_id) {
  if (source_layer_id == 0u) {
    return;
  }
  for (Layer &layer : composition.layers) {
    const auto old_size = layer.masks.size();
    layer.masks.erase(
        std::remove_if(layer.masks.begin(), layer.masks.end(),
                       [source_layer_id](const LayerMaskSlot &slot) {
                         return slot.source_layer_id == source_layer_id;
                       }),
        layer.masks.end());
    if (layer.masks.size() != old_size) {
      ++layer.render_revision;
      ++layer.content_revision;
      ++composition.render_revision;
      ++composition.structure_revision;
    }
  }
}

bool layer_mask_source_already_owned(const Composition &composition,
                                     std::uint32_t source_layer_id) {
  if (source_layer_id == 0u) {
    return false;
  }
  for (const Layer &layer : composition.layers) {
    for (const LayerMaskSlot &slot : layer.masks) {
      if (slot.source_layer_id == source_layer_id) {
        return true;
      }
    }
  }
  return false;
}

bool layer_mask_source_would_cycle(const Composition &composition,
                                   std::uint32_t target_layer_id,
                                   std::uint32_t source_layer_id) {
  if (target_layer_id == 0u || source_layer_id == 0u) {
    return true;
  }
  std::vector<std::uint32_t> pending{source_layer_id};
  std::vector<std::uint32_t> visited;
  while (!pending.empty()) {
    const std::uint32_t layer_id = pending.back();
    pending.pop_back();
    if (layer_id == target_layer_id) {
      return true;
    }
    if (std::find(visited.begin(), visited.end(), layer_id) != visited.end()) {
      continue;
    }
    visited.push_back(layer_id);
    const Layer *layer = find_layer_by_id(composition, layer_id);
    if (!layer) {
      continue;
    }
    for (const LayerMaskSlot &slot : layer->masks) {
      if (slot.source_layer_id != 0u) {
        pending.push_back(slot.source_layer_id);
      }
    }
  }
  return false;
}

} // namespace

bool add_layer_mask(ProjectDocument &document, std::uint32_t composition_id,
                    std::uint32_t target_layer_id,
                    std::uint32_t source_layer_id,
                    std::uint64_t preferred_slot_id, LayerMaskSlot *out_slot) {
  if (out_slot) {
    *out_slot = LayerMaskSlot{};
  }
  if (target_layer_id == 0u || source_layer_id == 0u) {
    return false;
  }
  if (target_layer_id == source_layer_id) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *target = find_layer_by_id(*composition, target_layer_id);
  if (!target) {
    return false;
  }
  const Layer *source = find_layer_by_id(*composition, source_layer_id);
  if (!source) {
    return false;
  }
  // Source must be a raster layer in Phase 1-9. Phase 12 lifts to
  // Raster | Vector.
  if (source->kind != LayerKind::Raster) {
    return false;
  }
  // A source layer can still belong to at most one target mask stack.
  if (layer_mask_source_already_owned(*composition, source_layer_id)) {
    return false;
  }
  if (layer_mask_source_would_cycle(
          *composition, target_layer_id, source_layer_id)) {
    return false;
  }

  LayerMaskSlot slot;
  slot.slot_id = preferred_slot_id != 0u ? preferred_slot_id
                                         : next_layer_mask_slot_id(document);
  slot.source_layer_id = source_layer_id;
  slot.enabled = true;
  slot.inverted = false;
  slot.mode = LayerMaskMode::Add;
  slot.opacity = 1.0f;
  slot.feather_radius = 0.0f;
  if (!is_supported_layer_mask_slot(slot)) {
    return false;
  }
  for (const Layer &layer : composition->layers) {
    if (find_layer_mask_slot(layer, slot.slot_id) != nullptr) {
      return false;
    }
  }
  target->masks.push_back(slot);
  ++target->render_revision;
  ++target->content_revision;
  ++composition->render_revision;
  ++composition->structure_revision;
  if (out_slot) {
    *out_slot = target->masks.back();
  }
  return true;
}

bool remove_layer_mask(ProjectDocument &document, std::uint32_t composition_id,
                       std::uint32_t target_layer_id, std::uint64_t slot_id) {
  if (target_layer_id == 0u || slot_id == 0u) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *target = find_layer_by_id(*composition, target_layer_id);
  if (!target) {
    return false;
  }
  const auto old_size = target->masks.size();
  target->masks.erase(std::remove_if(target->masks.begin(), target->masks.end(),
                                     [slot_id](const LayerMaskSlot &slot) {
                                       return slot.slot_id == slot_id;
                                     }),
                      target->masks.end());
  if (target->masks.size() == old_size) {
    return false;
  }
  ++target->render_revision;
  ++target->content_revision;
  ++composition->render_revision;
  ++composition->structure_revision;
  return true;
}

bool set_layer_mask_enabled(ProjectDocument &document,
                            std::uint32_t composition_id,
                            std::uint32_t target_layer_id,
                            std::uint64_t slot_id, bool enabled) {
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *target = find_layer_by_id(*composition, target_layer_id);
  if (!target) {
    return false;
  }
  LayerMaskSlot *slot = find_layer_mask_slot(*target, slot_id);
  if (!slot) {
    return false;
  }
  if (slot->enabled == enabled) {
    return true;
  }
  slot->enabled = enabled;
  ++target->render_revision;
  ++target->content_revision;
  ++composition->render_revision;
  return true;
}

bool set_layer_mask_inverted(ProjectDocument &document,
                             std::uint32_t composition_id,
                             std::uint32_t target_layer_id,
                             std::uint64_t slot_id, bool inverted) {
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *target = find_layer_by_id(*composition, target_layer_id);
  if (!target) {
    return false;
  }
  LayerMaskSlot *slot = find_layer_mask_slot(*target, slot_id);
  if (!slot) {
    return false;
  }
  if (slot->inverted == inverted) {
    return true;
  }
  slot->inverted = inverted;
  ++target->render_revision;
  ++target->content_revision;
  ++composition->render_revision;
  return true;
}

bool set_layer_mask_mode(ProjectDocument &document,
                         std::uint32_t composition_id,
                         std::uint32_t target_layer_id,
                         std::uint64_t slot_id, LayerMaskMode mode) {
  if (!is_supported_layer_mask_mode(mode)) {
    return false;
  }
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *target = find_layer_by_id(*composition, target_layer_id);
  if (!target) {
    return false;
  }
  LayerMaskSlot *slot = find_layer_mask_slot(*target, slot_id);
  if (!slot) {
    return false;
  }
  if (slot->mode == mode) {
    return true;
  }
  slot->mode = mode;
  slot->enabled = mode != LayerMaskMode::None;
  ++target->render_revision;
  ++target->content_revision;
  ++composition->render_revision;
  return true;
}

bool set_layer_mask_opacity(ProjectDocument &document,
                            std::uint32_t composition_id,
                            std::uint32_t target_layer_id,
                            std::uint64_t slot_id, float opacity) {
  if (!std::isfinite(opacity)) {
    return false;
  }
  const float clamped = std::clamp(opacity, 0.0f, 1.0f);
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *target = find_layer_by_id(*composition, target_layer_id);
  if (!target) {
    return false;
  }
  LayerMaskSlot *slot = find_layer_mask_slot(*target, slot_id);
  if (!slot) {
    return false;
  }
  if (slot->opacity == clamped) {
    return true;
  }
  slot->opacity = clamped;
  ++target->render_revision;
  ++target->content_revision;
  ++composition->render_revision;
  return true;
}

bool set_layer_mask_feather(ProjectDocument &document,
                            std::uint32_t composition_id,
                            std::uint32_t target_layer_id,
                            std::uint64_t slot_id, float feather_radius) {
  if (!std::isfinite(feather_radius)) {
    return false;
  }
  const float clamped = std::max(feather_radius, 0.0f);
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *target = find_layer_by_id(*composition, target_layer_id);
  if (!target) {
    return false;
  }
  LayerMaskSlot *slot = find_layer_mask_slot(*target, slot_id);
  if (!slot) {
    return false;
  }
  if (slot->feather_radius == clamped) {
    return true;
  }
  slot->feather_radius = clamped;
  ++target->render_revision;
  ++target->content_revision;
  ++composition->render_revision;
  return true;
}

bool reorder_layer_mask(ProjectDocument &document, std::uint32_t composition_id,
                        std::uint32_t target_layer_id, std::uint64_t slot_id,
                        std::uint64_t before_slot_id) {
  Composition *composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer *target = find_layer_by_id(*composition, target_layer_id);
  if (!target || slot_id == 0u) {
    return false;
  }
  auto slot_it = std::find_if(
      target->masks.begin(), target->masks.end(),
      [slot_id](const LayerMaskSlot &slot) { return slot.slot_id == slot_id; });
  if (slot_it == target->masks.end()) {
    return false;
  }
  if (before_slot_id == slot_id) {
    return true;
  }
  auto before_it = target->masks.end();
  if (before_slot_id != 0u) {
    before_it = std::find_if(target->masks.begin(), target->masks.end(),
                             [before_slot_id](const LayerMaskSlot &slot) {
                               return slot.slot_id == before_slot_id;
                             });
    if (before_it == target->masks.end()) {
      return false;
    }
  }

  LayerMaskSlot moved = *slot_it;
  auto old_index =
      static_cast<std::size_t>(std::distance(target->masks.begin(), slot_it));
  target->masks.erase(slot_it);
  std::size_t new_index = target->masks.size();
  if (before_slot_id != 0u) {
    before_it = std::find_if(target->masks.begin(), target->masks.end(),
                             [before_slot_id](const LayerMaskSlot &slot) {
                               return slot.slot_id == before_slot_id;
                             });
    new_index = static_cast<std::size_t>(
        std::distance(target->masks.begin(), before_it));
  }
  if (new_index == old_index) {
    target->masks.insert(target->masks.begin() + old_index, moved);
    return true;
  }
  target->masks.insert(target->masks.begin() + new_index, moved);
  ++target->render_revision;
  ++target->content_revision;
  ++composition->render_revision;
  ++composition->structure_revision;
  return true;
}

const LayerMaskSlot *get_layer_mask_slot(const ProjectDocument &document,
                                         std::uint32_t composition_id,
                                         std::uint32_t target_layer_id,
                                         std::uint64_t slot_id) {
  const Composition *composition =
      find_composition_by_id(document, composition_id);
  if (!composition) {
    return nullptr;
  }
  const Layer *target = find_layer_by_id(*composition, target_layer_id);
  if (!target) {
    return nullptr;
  }
  return find_layer_mask_slot(*target, slot_id);
}

} // namespace AnimationAPP
