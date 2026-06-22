#include "project/renderer_project_session.h"

#include "assets/asset_resolver.h"
#include "assets/asset_uri.h"
#include "common/numeric_utils.h"
#include "gpu/framebuffer.h"
#include "io/media/image_sequence_source.h"
#include "io/media/media_importer.h"
#include "io/media/media_probe.h"
#include "io/project/project_runtime_payload_io.h"
#include "project/composition_time_mapping.h"
#include "rendering/composition/layer_mask_source_resolver.h"
#include "rendering/media/rgba_to_linear_pass.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/renderer.h"
#include "rendering/visual_transform.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <limits>
#include <system_error>
#include <utility>

namespace AnimationAPP {
namespace {

namespace fs = std::filesystem;

std::uint64_t hash_asset_revision(const AssetFileRevision &revision) {
  if (!revision.valid) {
    return 0u;
  }
  std::uint64_t hash = kHashSeed64;
  hash = hash_combine(hash, revision.size_bytes);
  hash = hash_combine(hash, static_cast<std::uint64_t>(revision.mtime_ns));
  return hash;
}

std::uint64_t composition_render_revision(const ProjectDocument &document,
                                          std::uint32_t composition_id) {
  const Composition *composition =
      find_composition_by_id(document, composition_id);
  return composition ? composition->render_revision : 0u;
}

bool active_mask_source_selection_changes_composition(
    const Composition& composition,
    const Layer* previous_layer,
    const Layer* next_layer) {
  return ((previous_layer && previous_layer->visible) ||
          (next_layer && next_layer->visible)) &&
         ((previous_layer &&
           layer_is_assigned_mask_source(composition, previous_layer->id)) ||
          (next_layer &&
           layer_is_assigned_mask_source(composition, next_layer->id)));
}

bool composition_render_changed(const ProjectDocument &document,
                                std::uint32_t composition_id,
                                std::uint64_t before_revision) {
  const Composition *composition =
      find_composition_by_id(document, composition_id);
  return composition && composition->render_revision != before_revision;
}

void mark_layer_effect_stack_changed(Composition &composition, Layer &layer) {
  ++layer.render_revision;
  ++composition.render_revision;
}

std::string make_file_uri(std::string path) {
  std::replace(path.begin(), path.end(), '\\', '/');
  AssetURI uri;
  uri.scheme = AssetScheme::File;
  uri.path = std::move(path);
  return uri.toString();
}

std::string display_name_from_path(const std::string &path) {
  const std::filesystem::path fs_path(path);
  const std::string filename = fs_path.filename().string();
  return filename.empty() ? path : filename;
}

FramebufferDesc make_rgba8_canvas_desc(int width, int height) {
  return make_framebuffer_desc(make_texture_desc(
      width, height, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
      GL_CLAMP_TO_EDGE, ResourceUsageIntent::WorkspaceScratch));
}

bool build_centered_rgba8_canvas(std::uint32_t canvas_width,
                                 std::uint32_t canvas_height,
                                 const ImageRgba8 &source,
                                 std::vector<std::uint8_t> *out_pixels) {
  if (!out_pixels || canvas_width == 0u || canvas_height == 0u ||
      source.width <= 0 || source.height <= 0 ||
      source.pixels.size() != static_cast<std::size_t>(source.width) *
                                  static_cast<std::size_t>(source.height) *
                                  4u) {
    return false;
  }

  const std::size_t pixel_count = static_cast<std::size_t>(canvas_width) *
                                  static_cast<std::size_t>(canvas_height) * 4u;
  out_pixels->assign(pixel_count, 0u);
  const int offset_x = (static_cast<int>(canvas_width) - source.width) / 2;
  const int offset_y = (static_cast<int>(canvas_height) - source.height) / 2;
  for (int source_y = 0; source_y < source.height; ++source_y) {
    const int target_y = offset_y + source_y;
    if (target_y < 0 || target_y >= static_cast<int>(canvas_height)) {
      continue;
    }
    for (int source_x = 0; source_x < source.width; ++source_x) {
      const int target_x = offset_x + source_x;
      if (target_x < 0 || target_x >= static_cast<int>(canvas_width)) {
        continue;
      }
      const std::size_t source_offset =
          (static_cast<std::size_t>(source_y) *
               static_cast<std::size_t>(source.width) +
           static_cast<std::size_t>(source_x)) *
          4u;
      const std::size_t target_offset =
          (static_cast<std::size_t>(target_y) *
               static_cast<std::size_t>(canvas_width) +
           static_cast<std::size_t>(target_x)) *
          4u;
      (*out_pixels)[target_offset + 0u] = source.pixels[source_offset + 0u];
      (*out_pixels)[target_offset + 1u] = source.pixels[source_offset + 1u];
      (*out_pixels)[target_offset + 2u] = source.pixels[source_offset + 2u];
      (*out_pixels)[target_offset + 3u] = source.pixels[source_offset + 3u];
    }
  }
  return true;
}

struct EncodedRgbaImportScratch {
  ~EncodedRgbaImportScratch() {
    linear.destroy();
    encoded.destroy();
    pass.shutdown();
  }

  bool ensure(int width, int height) {
    if (width <= 0 || height <= 0) {
      return false;
    }
    if (!pass.isInitialized() && !pass.initialize()) {
      return false;
    }
    if (encoded.isValid() && linear.isValid() && this->width == width &&
        this->height == height) {
      return true;
    }

    linear.destroy();
    encoded.destroy();
    this->width = 0;
    this->height = 0;
    if (!encoded.create("RasterEncodedImport_Source",
                        make_rgba8_canvas_desc(width, height)) ||
        !linear.create("RasterEncodedImport_Linear",
                       make_linear_canvas_desc(width, height))) {
      encoded.destroy();
      linear.destroy();
      return false;
    }
    this->width = width;
    this->height = height;
    return true;
  }

  RgbaToLinearPass pass;
  Framebuffer encoded;
  Framebuffer linear;
  int width = 0;
  int height = 0;
};

bool import_encoded_rgba8_canvas(RasterLayerRuntimeState &runtime,
                                 EncodedRgbaImportScratch &scratch,
                                 const std::uint8_t *pixels, int width,
                                 int height, bool pixels_top_to_bottom) {
  if (!pixels || width <= 0 || height <= 0) {
    return false;
  }
  if (!scratch.ensure(width, height)) {
    return false;
  }
  Texture *encoded_texture = scratch.encoded.getColorTexture();
  if (!encoded_texture || !encoded_texture->isValid()) {
    return false;
  }
  encoded_texture->update(pixels, 0, 0, width, height);
  if (!scratch.pass.convert(encoded_texture->getID(), MediaColorTransfer::Srgb,
                            pixels_top_to_bottom, scratch.linear)) {
    return false;
  }

  if (!runtime.tiled_runtime) {
    runtime.tiled_runtime = std::make_unique<TiledRasterRuntime>();
  }
  if (!runtime.tiled_runtime->initialize(width, height)) {
    return false;
  }
  runtime.tiled_runtime->clear();
  if (!runtime.tiled_runtime->copyFramebufferRectToTiles(
          scratch.linear, RasterIntRect{0, 0, width, height},
          RasterIntRect{0, 0, width, height})) {
    return false;
  }

  if (runtime.paint_workspace) {
    runtime.paint_workspace->setCanonicalRuntime(runtime.tiled_runtime.get());
    if (runtime.paint_workspace->usesBoundedWorkspace()) {
      if (!runtime.paint_workspace->initializeLayerWorkspace(width, height)) {
        return false;
      }
      runtime.paint_workspace->setCanonicalRuntime(runtime.tiled_runtime.get());
    }
    if (!sync_paint_workspace_from_tiled_runtime(runtime)) {
      return false;
    }
  }

  runtime.width = static_cast<std::uint32_t>(width);
  runtime.height = static_cast<std::uint32_t>(height);
  return true;
}

const Composition *resolve_import_composition(const ProjectDocument &document,
                                              std::uint32_t composition_id) {
  if (composition_id != 0u) {
    return find_composition_by_id(document, composition_id);
  }
  if (document.active_composition_id != 0u) {
    if (const Composition *active =
            find_composition_by_id(document, document.active_composition_id)) {
      return active;
    }
  }
  if (document.default_composition_id != 0u) {
    if (const Composition *root =
            find_composition_by_id(document, document.default_composition_id)) {
      return root;
    }
  }
  return document.compositions.empty() ? nullptr
                                       : &document.compositions.front();
}

std::uint32_t source_frame_count(const MediaLayerContent &content) {
  if (content.source_out_frame_exclusive <= content.source_in_frame) {
    return 0u;
  }
  return static_cast<std::uint32_t>(content.source_out_frame_exclusive -
                                    content.source_in_frame);
}

std::uint32_t
default_layer_duration_for_import(const Composition &composition,
                                  const MediaLayerContent &content) {
  if (content.source_type == MediaSourceType::StaticImage) {
    return (std::max)(1u, composition.duration_frames);
  }

  const double playback_rate = content.playback_rate > 0.0f
                                   ? static_cast<double>(content.playback_rate)
                                   : 1.0;
  const double comp_fps = composition_fps(composition);
  const std::uint32_t source_frames = source_frame_count(content);
  double layer_frames = static_cast<double>(source_frames);

  switch (content.timing_mode) {
  case MediaTimingMode::PreserveSourceTiming: {
    if (comp_fps > 0.0 &&
        content.source_out_seconds > content.source_in_seconds) {
      layer_frames = ((content.source_out_seconds - content.source_in_seconds) /
                      playback_rate) *
                     comp_fps;
    }
    break;
  }
  case MediaTimingMode::InterpretAsFps: {
    if (comp_fps > 0.0 && content.interpret_fps_num > 0u &&
        content.interpret_fps_den > 0u) {
      const double interpret_fps =
          static_cast<double>(content.interpret_fps_num) /
          static_cast<double>(content.interpret_fps_den);
      if (interpret_fps > 0.0) {
        layer_frames = (static_cast<double>(source_frames) / playback_rate) *
                       (comp_fps / interpret_fps);
      }
    }
    break;
  }
  case MediaTimingMode::UseCompositionFps:
  case MediaTimingMode::StretchToLayerRange:
  default:
    layer_frames = static_cast<double>(source_frames) / playback_rate;
    break;
  }

  if (!std::isfinite(layer_frames) || layer_frames <= 0.0) {
    return 1u;
  }
  return (std::max)(1u, static_cast<std::uint32_t>(std::ceil(layer_frames)));
}

std::uint32_t
default_audio_layer_duration_for_import(const Composition &composition,
                                        const ImportedMediaSource &source) {
  const double comp_fps = composition_fps(composition);
  if (source.audio_duration_seconds <= 0.0 || comp_fps <= 0.0) {
    return (std::max)(1u, source.default_layer_duration_frames);
  }
  const double layer_frames = source.audio_duration_seconds * comp_fps;
  if (!std::isfinite(layer_frames) || layer_frames <= 0.0) {
    return 1u;
  }
  return (std::max)(1u, static_cast<std::uint32_t>(std::ceil(layer_frames)));
}

std::uint64_t next_imported_source_id(const ProjectDocument &document) {
  std::uint64_t max_id = 0u;
  for (const ImportedMediaSource &source : document.imported_media) {
    max_id = (std::max)(max_id, source.source_id);
  }
  return max_id + 1u;
}

void populate_common_import_fields(ImportedMediaSource *source, bool has_video,
                                   bool has_audio, bool can_create_media_layer,
                                   bool can_create_audio_layer,
                                   std::uint32_t audio_stream_index,
                                   std::uint32_t audio_sample_rate,
                                   std::uint32_t audio_channel_count,
                                   double audio_duration_seconds) {
  if (!source) {
    return;
  }
  source->has_video = has_video;
  source->has_audio = has_audio;
  source->can_create_media_layer = can_create_media_layer;
  source->can_create_audio_layer = can_create_audio_layer;
  source->audio_stream_index = has_audio ? audio_stream_index : 0u;
  source->audio_sample_rate = audio_sample_rate;
  source->audio_channel_count = audio_channel_count;
  source->audio_duration_seconds = audio_duration_seconds;
}

bool build_visual_import(const Composition &composition,
                         const std::string &path, const MediaProbeResult &probe,
                         ImportedMediaSource *out_source) {
  if (!out_source || !probe.isValid() ||
      (probe.kind != MediaProbeKind::StaticImage &&
       probe.kind != MediaProbeKind::Video)) {
    return false;
  }

  MediaLayerContent content;
  content.source_type = probe.kind == MediaProbeKind::Video
                            ? MediaSourceType::Video
                            : MediaSourceType::StaticImage;
  content.primary_uri = make_file_uri(path);
  content.stream_index = probe.stream_index > 0
                             ? static_cast<std::uint32_t>(probe.stream_index)
                             : 0u;
  content.width = probe.width;
  content.height = probe.height;
  content.source_fps_num =
      probe.kind == MediaProbeKind::Video ? probe.source_fps_num : 0u;
  content.source_fps_den =
      probe.kind == MediaProbeKind::Video ? probe.source_fps_den : 0u;
  content.interpret_fps_num =
      probe.kind == MediaProbeKind::StaticImage ? composition.fps_num : 0u;
  content.interpret_fps_den =
      probe.kind == MediaProbeKind::StaticImage ? composition.fps_den : 0u;
  content.duration_frames =
      probe.kind == MediaProbeKind::Video
          ? (probe.nb_frames > 0
                 ? static_cast<std::uint32_t>(probe.nb_frames)
                 : (std::max)(1u, static_cast<std::uint32_t>(std::llround(
                                      probe.duration_seconds *
                                      (probe.source_fps_den == 0u
                                           ? 0.0
                                           : static_cast<double>(
                                                 probe.source_fps_num) /
                                                 static_cast<double>(
                                                     probe.source_fps_den))))))
          : 1u;
  content.source_in_frame = 0;
  content.source_out_frame_exclusive = content.duration_frames;
  content.source_in_seconds = 0.0;
  content.source_out_seconds =
      probe.kind == MediaProbeKind::Video
          ? (probe.duration_seconds > 0.0 ? probe.duration_seconds : 0.0)
          : (composition_fps(composition) > 0.0
                 ? 1.0 / composition_fps(composition)
                 : 1.0);
  if (content.source_out_seconds <= content.source_in_seconds) {
    content.source_out_seconds = content.source_in_seconds + 1.0;
  }
  content.playback_rate = 1.0f;
  content.timing_mode = probe.kind == MediaProbeKind::Video
                            ? MediaTimingMode::PreserveSourceTiming
                            : MediaTimingMode::UseCompositionFps;
  content.source_revision =
      hash_asset_revision(AssetResolver::instance().sourceFileRevision(path));
  content.alpha_mode = MediaAlphaMode::Straight;

  out_source->content = std::move(content);
  out_source->display_name = display_name_from_path(path);
  out_source->default_layer_duration_frames =
      default_layer_duration_for_import(composition, out_source->content);
  populate_common_import_fields(
      out_source, probe.kind == MediaProbeKind::Video, probe.has_audio, true,
      probe.has_audio,
      probe.has_audio && probe.audio_stream_index >= 0
          ? static_cast<std::uint32_t>(probe.audio_stream_index)
          : 0u,
      probe.has_audio ? probe.audio_sample_rate : 0u,
      probe.has_audio ? probe.audio_channel_count : 0u,
      probe.has_audio
          ? (probe.audio_duration_seconds > 0.0 ? probe.audio_duration_seconds
                                                : probe.duration_seconds)
          : 0.0);
  return true;
}

bool build_audio_import(const Composition &composition, const std::string &path,
                        const MediaProbeResult &probe,
                        ImportedMediaSource *out_source) {
  if (!out_source || !probe.has_audio || probe.audio_sample_rate == 0u ||
      probe.audio_channel_count == 0u || probe.audio_stream_index < 0) {
    return false;
  }

  MediaLayerContent content;
  content.source_type = MediaSourceType::Audio;
  content.primary_uri = make_file_uri(path);
  content.stream_index = static_cast<std::uint32_t>(probe.audio_stream_index);
  content.width = 0u;
  content.height = 0u;
  content.source_fps_num = 0u;
  content.source_fps_den = 0u;
  content.interpret_fps_num = 0u;
  content.interpret_fps_den = 0u;
  const double comp_fps = composition_fps(composition);
  const double duration_seconds = probe.audio_duration_seconds > 0.0
                                      ? probe.audio_duration_seconds
                                      : probe.duration_seconds;
  content.duration_frames =
      duration_seconds > 0.0 && comp_fps > 0.0
          ? (std::max)(1u, static_cast<std::uint32_t>(
                               std::llround(duration_seconds * comp_fps)))
          : 1u;
  content.source_in_frame = 0;
  content.source_out_frame_exclusive = content.duration_frames;
  content.source_in_seconds = 0.0;
  content.source_out_seconds = duration_seconds > 0.0 ? duration_seconds : 1.0;
  content.playback_rate = 1.0f;
  content.timing_mode = MediaTimingMode::PreserveSourceTiming;
  content.source_revision =
      hash_asset_revision(AssetResolver::instance().sourceFileRevision(path));
  content.alpha_mode = MediaAlphaMode::Straight;

  out_source->content = std::move(content);
  out_source->display_name = display_name_from_path(path);
  if (probe.kind == MediaProbeKind::Video) {
    out_source->display_name += " (Audio)";
  }
  out_source->default_layer_duration_frames =
      default_layer_duration_for_import(composition, out_source->content);
  populate_common_import_fields(
      out_source, false, true, false, true,
      static_cast<std::uint32_t>(probe.audio_stream_index),
      probe.audio_sample_rate, probe.audio_channel_count, duration_seconds);
  return true;
}

bool build_sequence_import(const Composition &composition,
                           const ImageSequenceSource &sequence,
                           ImportedMediaSource *out_source) {
  if (!out_source || !sequence.isValid() || sequence.entries.empty()) {
    return false;
  }

  MediaLayerContent content;
  content.source_type = MediaSourceType::ImageSequence;
  content.primary_uri = make_file_uri(sequence.entries.front().path);
  content.sequence_pattern = sequence.pattern.toFfmpegPattern();
  content.sequence_entries.reserve(sequence.entries.size());
  for (const ImageSequenceEntry &entry : sequence.entries) {
    content.sequence_entries.push_back(make_file_uri(entry.path));
  }
  content.stream_index = 0u;
  content.width = sequence.width;
  content.height = sequence.height;
  content.source_fps_num = 0u;
  content.source_fps_den = 0u;
  content.interpret_fps_num = composition.fps_num;
  content.interpret_fps_den = composition.fps_den;
  content.duration_frames = static_cast<std::uint32_t>(sequence.entries.size());
  content.source_in_frame = 0;
  content.source_out_frame_exclusive = content.duration_frames;
  content.source_in_seconds = 0.0;
  const double fps = composition_fps(composition);
  content.source_out_seconds =
      fps > 0.0 ? static_cast<double>(content.duration_frames) / fps
                : static_cast<double>(content.duration_frames);
  content.playback_rate = 1.0f;
  content.timing_mode = MediaTimingMode::UseCompositionFps;
  content.source_revision =
      hash_asset_revision(AssetResolver::instance().sourceFileRevision(
          sequence.entries.front().path));
  content.alpha_mode = MediaAlphaMode::Straight;

  out_source->content = std::move(content);
  out_source->display_name = sequence.pattern.toDisplayString();
  if (out_source->display_name.empty()) {
    out_source->display_name =
        display_name_from_path(sequence.entries.front().path);
  }
  out_source->default_layer_duration_frames =
      default_layer_duration_for_import(composition, out_source->content);
  populate_common_import_fields(out_source, false, false, true, false, 0u, 0u,
                                0u, 0.0);
  return true;
}

bool imported_media_matches(const ImportedMediaSource &left,
                            const ImportedMediaSource &right) {
  return left.content.source_type == right.content.source_type &&
         left.content.primary_uri == right.content.primary_uri &&
         left.content.sequence_pattern == right.content.sequence_pattern;
}

std::int64_t seconds_to_audio_samples(double seconds) {
  if (!std::isfinite(seconds) || seconds <= 0.0) {
    return 0;
  }
  return static_cast<std::int64_t>(
      std::llround(seconds * static_cast<double>(kAudioPreviewSampleRate)));
}

std::int64_t timeline_frame_to_audio_sample(const Composition &composition,
                                            FrameIndex frame_index) {
  if (composition.fps_num == 0u || composition.fps_den == 0u) {
    return 0;
  }
  const double timeline_seconds = static_cast<double>(frame_index) *
                                  static_cast<double>(composition.fps_den) /
                                  static_cast<double>(composition.fps_num);
  return seconds_to_audio_samples(timeline_seconds);
}

const ImportedMediaSource *
find_imported_source_by_id(const ProjectDocument &document,
                           std::uint64_t source_id) {
  if (source_id == 0u) {
    return nullptr;
  }
  for (const ImportedMediaSource &source : document.imported_media) {
    if (source.source_id == source_id) {
      return &source;
    }
  }
  return nullptr;
}

bool append_audio_layer_mix_item(const ProjectDocument &document,
                                 const Composition &composition,
                                 const Layer &layer,
                                 std::int64_t composition_zero_sample,
                                 std::int64_t clip_start_sample,
                                 std::int64_t clip_end_sample,
                                 std::vector<AudioLayerMixItem> *out_items) {
  if (!out_items || !layer.visible || !layer.audio_enabled) {
    return true;
  }
  const AudioLayerContent *audio = audio_content(layer);
  if (!audio || !audio_content_schema_valid(*audio)) {
    return true;
  }
  const ImportedMediaSource *imported =
      find_imported_source_by_id(document, audio->imported_source_id);
  if (!imported || !imported->can_create_audio_layer ||
      imported->audio_sample_rate == 0u) {
    return true;
  }

  const std::int64_t unclipped_start_sample =
      composition_zero_sample + timeline_frame_to_audio_sample(
                                    composition, layer.frame_range.start_frame);
  std::int64_t effective_end_sample =
      composition_zero_sample +
      timeline_frame_to_audio_sample(composition,
                                     layer.frame_range.end_frame_exclusive);
  effective_end_sample = (std::min)(effective_end_sample, clip_end_sample);
  const std::int64_t effective_start_sample =
      (std::max)(unclipped_start_sample, clip_start_sample);

  std::int64_t source_length_samples = audio->source_length_samples;
  if (source_length_samples == 0) {
    source_length_samples =
        seconds_to_audio_samples(imported->audio_duration_seconds);
  }
  if (source_length_samples > 0) {
    effective_end_sample =
        (std::min)(effective_end_sample,
                   unclipped_start_sample + source_length_samples);
  }
  if (effective_end_sample <= effective_start_sample) {
    return true;
  }

  AudioLayerMixItem mix_item;
  mix_item.layer_id = layer.id;
  mix_item.source_id = audio->imported_source_id;
  mix_item.stream_index = audio->stream_index;
  mix_item.composition_fps_num = composition.fps_num;
  mix_item.composition_fps_den = composition.fps_den;
  mix_item.composition_zero_sample = composition_zero_sample;
  mix_item.timeline_start_sample = effective_start_sample;
  mix_item.timeline_end_sample = effective_end_sample;
  mix_item.source_start_sample =
      audio->source_start_sample +
      (effective_start_sample - unclipped_start_sample);
  mix_item.gain = audio->gain;
  mix_item.pan = audio->pan;
  mix_item.muted = !layer.audio_enabled;
  mix_item.solo = audio->solo;
  if (const AnimationChannel *gain_channel = find_animation_channel(
          layer.animation, PropertyDomain::LayerAudio, 0u, 0u)) {
    mix_item.gain_channel = *gain_channel;
  }
  if (const AnimationChannel *pan_channel = find_animation_channel(
          layer.animation, PropertyDomain::LayerAudio, 1u, 0u)) {
    mix_item.pan_channel = *pan_channel;
  }
  if (const AnimationChannel *muted_channel = find_animation_channel(
          layer.animation, PropertyDomain::LayerAudio, 2u, 0u)) {
    mix_item.muted_channel = *muted_channel;
  }
  if (const AnimationChannel *solo_channel = find_animation_channel(
          layer.animation, PropertyDomain::LayerAudio, 3u, 0u)) {
    mix_item.solo_channel = *solo_channel;
  }
  out_items->push_back(mix_item);
  return true;
}

bool collect_audio_layer_mix_items_recursive(
    const ProjectDocument &document, const Composition &composition,
    std::int64_t composition_zero_sample, std::int64_t clip_start_sample,
    std::int64_t clip_end_sample, std::vector<std::uint32_t> *recursion_stack,
    std::vector<AudioLayerMixItem> *out_items) {
  if (!recursion_stack || !out_items) {
    return false;
  }
  if (std::find(recursion_stack->begin(), recursion_stack->end(),
                composition.id) != recursion_stack->end()) {
    return false;
  }
  recursion_stack->push_back(composition.id);
  bool success = true;

  for (const Layer &layer : composition.layers) {
    if (layer.kind == LayerKind::Audio) {
      if (!append_audio_layer_mix_item(
              document, composition, layer, composition_zero_sample,
              clip_start_sample, clip_end_sample, out_items)) {
        success = false;
        break;
      }
      continue;
    }
    if (layer.kind != LayerKind::Composition || !layer.visible ||
        !layer.audio_enabled) {
      continue;
    }
    const CompositionLayerContent *content = composition_content(layer);
    if (!content) {
      continue;
    }
    const Composition *child_composition =
        find_composition_by_id(document, content->source_composition_id);
    if (!child_composition || child_composition->duration_frames == 0u) {
      continue;
    }

    const std::int64_t child_zero_sample =
        composition_zero_sample +
        timeline_frame_to_audio_sample(composition,
                                       layer.frame_range.start_frame);
    const std::int64_t child_clip_start_sample =
        (std::max)(clip_start_sample, child_zero_sample);
    const std::int64_t child_clip_end_sample =
        (std::min)(clip_end_sample,
                   (std::min)(composition_zero_sample +
                                  timeline_frame_to_audio_sample(
                                      composition,
                                      layer.frame_range.end_frame_exclusive),
                              child_zero_sample +
                                  timeline_frame_to_audio_sample(
                                      *child_composition,
                                      static_cast<FrameIndex>(
                                          child_composition
                                              ->duration_frames))));
    if (child_clip_end_sample <= child_clip_start_sample) {
      continue;
    }
    if (!collect_audio_layer_mix_items_recursive(
            document, *child_composition, child_zero_sample,
            child_clip_start_sample, child_clip_end_sample, recursion_stack,
            out_items)) {
      success = false;
      break;
    }
  }

  recursion_stack->pop_back();
  return success;
}

bool media_identity_matches(const MediaLayerContent &candidate,
                            const MediaLayerContent &target,
                            bool match_source_type) {
  if (target.primary_uri.empty() ||
      candidate.primary_uri != target.primary_uri) {
    return false;
  }
  if (match_source_type && candidate.source_type != target.source_type) {
    return false;
  }
  if (!target.sequence_pattern.empty() &&
      candidate.sequence_pattern != target.sequence_pattern) {
    return false;
  }
  return true;
}

ImportedMediaSource *
append_imported_media_if_missing(ProjectDocument &document,
                                 ImportedMediaSource source) {
  const auto existing = std::find_if(
      document.imported_media.begin(), document.imported_media.end(),
      [&source](const ImportedMediaSource &candidate) {
        return imported_media_matches(candidate, source);
      });
  if (existing != document.imported_media.end()) {
    return &(*existing);
  }
  source.source_id = next_imported_source_id(document);
  document.imported_media.push_back(std::move(source));
  return &document.imported_media.back();
}

} // namespace

void RendererProjectSession::SessionRestorePoint::restore(
    RendererProjectSession &session, Renderer &renderer) && {
  session.m_projectDocument = std::move(document);
  session.m_rasterLayerRuntimes = std::move(runtimes);
  renderer.m_brushInput.editSession() = std::move(edit_session);
  if (content_dirty) {
    renderer.m_contentDirty = true;
  } else {
    renderer.m_contentDirty = false;
  }
}

bool RendererProjectSession::rebuildRuntimeViewForDocument(
    Renderer &renderer, RasterLayerRuntimeTable *transfer_source) {
  RasterLayerRuntimeTable rebuilt_runtimes;
  if (!rebuilt_runtimes.rebuild(m_projectDocument)) {
    return false;
  }
  if (transfer_source) {
    rebuilt_runtimes.transferMatchingRuntimesFrom(*transfer_source);
  }
  m_rasterLayerRuntimes = std::move(rebuilt_runtimes);

  Composition *active_composition = find_composition_by_id(
      m_projectDocument, m_projectDocument.active_composition_id);
  if (!active_composition || active_composition->active_layer_id == 0u) {
    return true;
  }
  return renderer.ensureActivePaintLayerRuntime();
}

bool RendererProjectSession::finalizeCommittedBrushStroke(
    Renderer &renderer, PaintLayerRuntime &active_runtime) {
    const auto t_total_begin = std::chrono::steady_clock::now();
    ENGINE_LOG(
        "[brush.ws] RendererProjectSession::finalizeCommittedBrushStroke enter active_runtime=%p",
        static_cast<void*>(&active_runtime));
  Composition *composition = find_composition_by_id(
      m_projectDocument, m_projectDocument.active_composition_id);
  if (!composition) {
    return false;
  }
  Layer *layer = find_layer_by_id(*composition, composition->active_layer_id);
  RasterLayer *raster = layer ? raster_content(*layer) : nullptr;
  if (!layer || !raster) {
    return false;
  }

  const auto t_after_lookup = std::chrono::steady_clock::now();
  ENGINE_LOG(
      "[brush.t] finalizeCommittedBrushStroke step=lookup_composition_layer elapsed_ms=%.3f",
      std::chrono::duration<double, std::milli>(t_after_lookup - t_total_begin).count());

  DrawingId committed_drawing_id = kInvalidDrawingId;
  if (!resolve_active_raster_drawing_id(m_projectDocument,
                                        &committed_drawing_id)) {
    return false;
  }

  const auto t_after_resolve = std::chrono::steady_clock::now();
  ENGINE_LOG(
      "[brush.t] finalizeCommittedBrushStroke step=resolve_drawing_id elapsed_ms=%.3f (cumulative=%.3f)",
      std::chrono::duration<double, std::milli>(t_after_resolve - t_after_lookup).count(),
      std::chrono::duration<double, std::milli>(t_after_resolve - t_total_begin).count());

  if (!active_runtime.usesBoundedWorkspace()) {
    if (RasterLayerRuntimeState *active_state =
            m_rasterLayerRuntimes.activeState(m_projectDocument)) {
      active_state->last_dirty_rect = active_runtime.lastDirtyRect();
      const auto t_flush_begin = std::chrono::steady_clock::now();
      if (!flush_paint_workspace_to_tiled_runtime(*active_state)) {
        return false;
      }
      const auto t_flush_end = std::chrono::steady_clock::now();
      ENGINE_LOG(
          "[brush.t] finalizeCommittedBrushStroke step=flush_paint_workspace_to_tiled_runtime elapsed_ms=%.3f (cumulative=%.3f)",
          std::chrono::duration<double, std::milli>(t_flush_end - t_flush_begin).count(),
          std::chrono::duration<double, std::milli>(t_flush_end - t_total_begin).count());
    }
  }

  std::vector<PaintStrokeTileChange> &stroke_changes =
      active_runtime.committedStrokeTileChanges();
  std::vector<RasterTileCoord> changed_tiles;
  changed_tiles.reserve(stroke_changes.size());
  for (const PaintStrokeTileChange &change : stroke_changes) {
    changed_tiles.push_back(change.coord);
  }
  const auto t_after_collect = std::chrono::steady_clock::now();
  ENGINE_LOG(
      "[brush.t] finalizeCommittedBrushStroke step=collect_changed_tiles count=%zu elapsed_ms=%.3f (cumulative=%.3f)",
      changed_tiles.size(),
      std::chrono::duration<double, std::milli>(t_after_collect - t_after_resolve).count(),
      std::chrono::duration<double, std::milli>(t_after_collect - t_total_begin).count());

  const auto t_capture_begin = std::chrono::steady_clock::now();
  if (!captureCommittedBrushStrokeUndo(
          renderer, m_projectDocument.active_composition_id,
          composition->active_layer_id, committed_drawing_id, stroke_changes)) {
    return false;
  }
  const auto t_capture_end = std::chrono::steady_clock::now();
  ENGINE_LOG(
      "[brush.t] finalizeCommittedBrushStroke step=capture_undo elapsed_ms=%.3f (cumulative=%.3f)",
      std::chrono::duration<double, std::milli>(t_capture_end - t_capture_begin).count(),
      std::chrono::duration<double, std::milli>(t_capture_end - t_total_begin).count());

  active_runtime.clearCommittedStrokeTileChanges();

  const auto t_sync_begin = std::chrono::steady_clock::now();
  if (!this->syncRuntimePayloadTilesToSessionStore(
          committed_drawing_id,
          raster->width,
          raster->height,
          changed_tiles)) {
    return false;
  }
  const auto t_sync_end = std::chrono::steady_clock::now();
  ENGINE_LOG(
      "[brush.t] finalizeCommittedBrushStroke step=sync_payload_tiles tiles=%zu elapsed_ms=%.3f (cumulative=%.3f)",
      changed_tiles.size(),
      std::chrono::duration<double, std::milli>(t_sync_end - t_sync_begin).count(),
      std::chrono::duration<double, std::milli>(t_sync_end - t_total_begin).count());

  renderer.m_frameCache.invalidateLayer(
      m_projectDocument.active_composition_id, composition->active_layer_id);
  markLayerPixelsChanged(*composition, *layer);
  renderer.requestCompositionRender();
  const auto t_total_end = std::chrono::steady_clock::now();
  ENGINE_LOG(
      "[brush.t] finalizeCommittedBrushStroke step=invalidate_and_mark elapsed_ms=%.3f TOTAL=%.3f",
      std::chrono::duration<double, std::milli>(t_total_end - t_sync_end).count(),
      std::chrono::duration<double, std::milli>(t_total_end - t_total_begin).count());
  return true;
}

void RendererProjectSession::markLayerPixelsChanged(Composition &composition,
                                                    Layer &layer) {
  ++layer.render_revision;
  ++layer.content_revision;
  ++composition.render_revision;
}

void RendererProjectSession::markTimelineStructureChanged(
    Composition &composition) {
  ++composition.render_revision;
  ++composition.structure_revision;
}

bool RendererProjectSession::createProject(
    Renderer &renderer, const CompositionCreateParams &settings) {
  if (settings.width == 0u || settings.height == 0u || settings.fps_num == 0u ||
      settings.fps_den == 0u || settings.duration_frames == 0u) {
    return false;
  }

  ProjectDocument document = make_project_document(settings);
  if (document.compositions.empty()) {
    return false;
  }

  Composition &composition = document.compositions[0];
  composition.onion_skin.enabled = false;
  for (Layer &layer : composition.layers) {
    const RasterLayer *raster = raster_content(layer);
    if (!raster) {
      continue;
    }
    if (raster->width == 0u || raster->height == 0u) {
      return false;
    }
  }

  RasterLayerRuntimeTable runtimes;
  if (!runtimes.rebuild(document)) {
    return false;
  }
  if (composition.active_layer_id != 0u &&
      !runtimes.ensureActive(document, &m_brushToolState)) {
    return false;
  }

  RasterPayloadStore payload_store;
  std::string payload_session_identity;
  if (!prepareFreshPayloadSessionStore(
          &payload_store,
          &payload_session_identity) ||
      !initialize_project_runtime_payload_store(
          document,
          runtimes,
          payload_store)) {
    (void)payload_store.clear();
    return false;
  }

  clearPayloadSessionStore();
  m_projectDocument = std::move(document);
  m_rasterLayerRuntimes = std::move(runtimes);
  m_payloadSessionStore = std::move(payload_store);
  m_payloadSessionIdentity = std::move(payload_session_identity);
  clearUndoStore();
  renderer.resetEditPreviewState();
  renderer.requestCompositionRender();
  m_hasActiveProject = true;
  renderer.m_frameCache.invalidateAll();
  return true;
}

bool RendererProjectSession::updateCompositionSettings(
    Renderer &renderer, std::uint32_t composition_id,
    const CompositionCreateParams &settings) {
  if (!m_hasActiveProject) {
    return false;
  }
  if (settings.width == 0u || settings.height == 0u || settings.fps_num == 0u ||
      settings.fps_den == 0u || settings.duration_frames == 0u) {
    return false;
  }

  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  if (!composition) {
    return false;
  }

  const bool size_changed = composition->width != settings.width ||
                            composition->height != settings.height;
  const bool duration_changed =
      composition->duration_frames != settings.duration_frames;
  const bool background_changed = composition->bg_rgba != settings.bg_rgba;
  const bool fps_changed = composition->fps_num != settings.fps_num ||
                           composition->fps_den != settings.fps_den;
  if (!size_changed && !duration_changed && !background_changed &&
      !fps_changed) {
    return true;
  }

  SessionRestorePoint restore_point{
      m_projectDocument,
      std::move(m_rasterLayerRuntimes),
      std::move(renderer.m_brushInput.editSession()),
      renderer.m_contentDirty,
  };

  composition->width = settings.width;
  composition->height = settings.height;
  composition->fps_num = settings.fps_num;
  composition->fps_den = settings.fps_den;
  composition->duration_frames = settings.duration_frames;
  composition->bg_rgba = settings.bg_rgba;
  if (composition->active_frame.to_frame_units() < 0 ||
      composition->active_frame.to_frame_units() >=
          static_cast<std::int64_t>(settings.duration_frames) *
              static_cast<std::int64_t>(FrameTime::kSubframeResolution)) {
    composition->active_frame =
        FrameTime{static_cast<std::int64_t>(settings.duration_frames - 1u)};
  }

  const std::int64_t end_frame =
      static_cast<std::int64_t>(settings.duration_frames);
  for (Layer &layer : composition->layers) {
    if (duration_changed) {
      if (layer.frame_range.start_frame >= end_frame) {
        layer.frame_range.start_frame = end_frame - 1;
      }
      if (layer.frame_range.end_frame_exclusive > end_frame ||
          layer.frame_range.end_frame_exclusive <=
              layer.frame_range.start_frame) {
        layer.frame_range.end_frame_exclusive = end_frame;
      }
    }
    if (duration_changed || background_changed || fps_changed) {
      ++layer.render_revision;
    }
    if (duration_changed || size_changed) {
      ++layer.transform_revision;
    }
  }

  if (duration_changed) {
    for (Layer &layer : composition->layers) {
      RasterLayer *canonical = raster_content(layer);
      if (!canonical) {
        continue;
      }
      std::size_t write_index = 0u;
      for (std::size_t read_index = 0u;
           read_index < canonical->exposures.size(); ++read_index) {
        ExposureSpan exposure = canonical->exposures[read_index];
        if (exposure.start >= 0 && exposure.start < end_frame) {
          const FrameIndex clamped_end =
              std::min<FrameIndex>(exposure.start + exposure.length, end_frame);
          exposure.length = clamped_end - exposure.start;
          if (exposure.length > 0) {
            canonical->exposures[write_index++] = exposure;
          }
        }
      }
      canonical->exposures.resize(write_index);
    }
  }

  if (size_changed || duration_changed || fps_changed) {
    markTimelineStructureChanged(*composition);
  } else if (background_changed) {
    ++composition->render_revision;
  }

  if (duration_changed &&
      std::any_of(composition->layers.begin(), composition->layers.end(),
                  [](const Layer &layer) {
                    return raster_content(layer) != nullptr;
                  })) {
    if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
      std::move(restore_point).restore(*this, renderer);
      return false;
    }

    composition = find_composition_by_id(m_projectDocument, composition_id);
    if (!composition) {
      std::move(restore_point).restore(*this, renderer);
      return false;
    }
    for (const Layer &layer : composition->layers) {
      const RasterLayer *canonical = raster_content(layer);
      if (!canonical) {
        continue;
      }
      for (const ExposureSpan &exposure : canonical->exposures) {
        if (exposure.drawing_id == kInvalidDrawingId) {
          continue;
        }
        const RasterLayerRuntimeKey exposure_key{
            composition->id,
            layer.id,
            exposure.drawing_id,
        };
        if (!m_rasterLayerRuntimes.ensureDrawingRuntime(
                exposure_key, canonical->width, canonical->height,
                &m_brushToolState)) {
          std::move(restore_point).restore(*this, renderer);
          return false;
        }
      }
    }

    if (m_projectDocument.active_composition_id == composition_id &&
        composition->active_layer_id != 0u &&
        !renderer.ensureActivePaintLayerRuntime()) {
      std::move(restore_point).restore(*this, renderer);
      return false;
    }
  } else {
    m_rasterLayerRuntimes = std::move(restore_point.runtimes);
  }

  renderer.resetEditPreviewState();
  renderer.requestCompositionRender();
  return true;
}

bool RendererProjectSession::createComposition(
    Renderer &renderer, const CompositionCreateParams &params,
    std::uint32_t *out_composition_id) {
  (void)renderer;
  if (!m_hasActiveProject || !out_composition_id) {
    return false;
  }
  Composition *composition =
      AnimationAPP::create_composition(m_projectDocument, params);
  if (!composition) {
    return false;
  }
  *out_composition_id = composition->id;
  return true;
}

bool RendererProjectSession::setDefaultComposition(
    Renderer &renderer, std::uint32_t composition_id) {
  (void)renderer;
  if (!m_hasActiveProject) {
    return false;
  }
  if (m_projectDocument.default_composition_id == composition_id) {
    return true;
  }
  if (!AnimationAPP::set_default_composition(m_projectDocument,
                                             composition_id)) {
    return false;
  }
  return true;
}

bool RendererProjectSession::renameComposition(std::uint32_t composition_id,
                                               const std::string &name) {
  if (!m_hasActiveProject) {
    return false;
  }
  return AnimationAPP::rename_composition(m_projectDocument, composition_id,
                                          name);
}

bool RendererProjectSession::deleteComposition(Renderer &renderer,
                                               std::uint32_t composition_id) {
  if (!m_hasActiveProject) {
    return false;
  }

  SessionRestorePoint restore_point{
      m_projectDocument,
      std::move(m_rasterLayerRuntimes),
      std::move(renderer.m_brushInput.editSession()),
      renderer.m_contentDirty,
  };

  if (!AnimationAPP::delete_composition(m_projectDocument, composition_id)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  renderer.resetEditPreviewState();
  renderer.m_frameCache.invalidateAll();
  renderer.requestCompositionRender();
  return true;
}

bool RendererProjectSession::createRasterLayer(
    Renderer &renderer, std::uint32_t composition_id,
    ExposureCreationMode creation_mode, std::uint32_t label_slot,
    std::uint32_t *out_layer_id) {
  if (!m_hasActiveProject || !out_layer_id) {
    return false;
  }
  SessionRestorePoint restore_point{
      m_projectDocument,
      std::move(m_rasterLayerRuntimes),
      std::move(renderer.m_brushInput.editSession()),
      renderer.m_contentDirty,
  };
  Layer *layer = AnimationAPP::create_raster_layer(
      m_projectDocument, composition_id, creation_mode, label_slot);
  if (!layer) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  if (!composition || !raster_content(*layer)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  *out_layer_id = layer->id;
  renderer.requestCompositionRender();
  return true;
}

bool RendererProjectSession::createCompositionLayer(
    Renderer &renderer, std::uint32_t parent_composition_id,
    std::uint32_t source_composition_id, std::uint32_t label_slot,
    std::uint32_t *out_layer_id) {
  if (!m_hasActiveProject || !out_layer_id) {
    return false;
  }
  Layer *layer = AnimationAPP::create_composition_layer(
      m_projectDocument, parent_composition_id, source_composition_id,
      label_slot);
  if (!layer) {
    return false;
  }
  *out_layer_id = layer->id;
  renderer.requestCompositionRender();
  return true;
}

bool RendererProjectSession::createAdjustmentLayer(
    Renderer &renderer, std::uint32_t composition_id, std::uint32_t label_slot,
    std::uint32_t *out_layer_id) {
  if (!m_hasActiveProject || !out_layer_id) {
    return false;
  }
  Layer *layer = AnimationAPP::create_adjustment_layer(
      m_projectDocument, composition_id, label_slot);
  if (!layer) {
    return false;
  }
  *out_layer_id = layer->id;
  renderer.requestCompositionRender();
  return true;
}

bool RendererProjectSession::createSolidLayer(
    Renderer &renderer, std::uint32_t composition_id,
    std::array<float, 4> rgba, std::uint32_t label_slot,
    const std::string &name, std::uint32_t *out_layer_id) {
  if (!m_hasActiveProject || !out_layer_id) {
    return false;
  }
  for (float component : rgba) {
    if (!std::isfinite(component)) {
      return false;
    }
  }
  Layer *layer = AnimationAPP::create_solid_layer(
      m_projectDocument, composition_id, rgba, label_slot, name);
  if (!layer) {
    return false;
  }
  *out_layer_id = layer->id;
  renderer.requestCompositionRender();
  return true;
}

bool RendererProjectSession::setLayerSolidColor(
    Renderer &renderer, std::uint32_t composition_id,
    std::uint32_t layer_id, std::array<float, 4> rgba) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_solid_color(m_projectDocument, composition_id,
                                            layer_id, rgba)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::importMediaFile(
    std::uint32_t composition_id, const std::string &path,
    std::vector<ImportedMediaSource> *out_sources) {
  if (!m_hasActiveProject || !out_sources || path.empty()) {
    return false;
  }
  out_sources->clear();
  const Composition *composition =
      resolve_import_composition(m_projectDocument, composition_id);
  if (!composition) {
    return false;
  }

  const MediaProbeResult probe = probe_media_file(path);
  if (!probe.isValid()) {
    return false;
  }
  if (probe.kind == MediaProbeKind::StaticImage ||
      probe.kind == MediaProbeKind::Video) {
    ImportedMediaSource visual_source;
    if (!build_visual_import(*composition, path, probe, &visual_source)) {
      return false;
    }
    if (ImportedMediaSource *stored = append_imported_media_if_missing(
            m_projectDocument, std::move(visual_source))) {
      out_sources->push_back(*stored);
    }
  }
  if (probe.kind == MediaProbeKind::Audio) {
    ImportedMediaSource audio_source;
    if (!build_audio_import(*composition, path, probe, &audio_source)) {
      return false;
    }
    if (ImportedMediaSource *stored = append_imported_media_if_missing(
            m_projectDocument, std::move(audio_source))) {
      out_sources->push_back(*stored);
    }
  }
  return !out_sources->empty();
}

bool RendererProjectSession::importMediaFiles(
    std::uint32_t composition_id, const std::vector<std::string> &paths,
    std::vector<ImportedMediaSource> *out_sources) {
  if (!m_hasActiveProject || !out_sources) {
    return false;
  }
  out_sources->clear();
  const Composition *composition =
      resolve_import_composition(m_projectDocument, composition_id);
  if (!composition) {
    return false;
  }

  // Group the user-selected paths by numbered-frame pattern (prefix+suffix
  // +extension+padding). Any path that is not a recognized image or has no
  // numeric run becomes a singleton that goes through the per-file probe.
  struct NumberedItem {
    std::int64_t index;
    std::string path;
  };
  struct NumberedGroup {
    SequencePattern pattern;
    std::vector<NumberedItem> items;
  };
  std::vector<NumberedGroup> numbered_groups;
  std::vector<std::string> standalone_paths;
  for (const std::string &path : paths) {
    if (path.empty()) {
      continue;
    }
    SequencePattern pattern;
    std::int64_t index = 0;
    const bool numbered = detect_numbered_frame(path, &pattern, &index);
    if (!numbered || !pattern.isValid()) {
      standalone_paths.push_back(path);
      continue;
    }
    bool placed = false;
    for (auto &group : numbered_groups) {
      if (group.pattern.prefix == pattern.prefix &&
          group.pattern.suffix == pattern.suffix &&
          group.pattern.extension == pattern.extension &&
          group.pattern.padding == pattern.padding) {
        group.items.push_back({index, path});
        placed = true;
        break;
      }
    }
    if (!placed) {
      NumberedGroup group;
      group.pattern = pattern;
      group.items.push_back({index, path});
      numbered_groups.push_back(std::move(group));
    }
  }

  auto push_source = [&](ImportedMediaSource &&source) {
    if (ImportedMediaSource *stored = append_imported_media_if_missing(
            m_projectDocument, std::move(source))) {
      out_sources->push_back(*stored);
    }
  };

  for (auto &group : numbered_groups) {
    std::sort(group.items.begin(), group.items.end(),
              [](const NumberedItem &lhs, const NumberedItem &rhs) {
                return lhs.index < rhs.index;
              });
    // Require a strictly contiguous, gap-free run for sequence import.
    // Anything that doesn't meet that bar (single file, gapped selection)
    // falls back to standalone import so user selection always succeeds.
    bool contiguous = true;
    for (std::size_t i = 1u; i < group.items.size(); ++i) {
      if (group.items[i].index != group.items[i - 1u].index + 1) {
        contiguous = false;
        break;
      }
    }
    if (!contiguous || group.items.size() < 2u) {
      for (const auto &item : group.items) {
        standalone_paths.push_back(item.path);
      }
      continue;
    }
    ImageSequenceSource sequence;
    sequence.folder_path =
        fs::path(group.items.front().path).parent_path()
            .lexically_normal()
            .string();
    sequence.pattern = group.pattern;
    sequence.pattern.first_index = group.items.front().index;
    sequence.pattern.last_index = group.items.back().index;
    for (const auto &item : group.items) {
      const fs::path file_path(item.path);
      std::error_code ec;
      AssetFileRevision rev;
      rev.valid = fs::is_regular_file(file_path, ec) && !ec;
      if (rev.valid) {
        const auto size = fs::file_size(file_path, ec);
        if (!ec) {
          rev.size_bytes = static_cast<std::uint64_t>(size);
        }
        const auto mtime = fs::last_write_time(file_path, ec);
        if (!ec) {
          rev.mtime_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                             mtime.time_since_epoch())
                             .count();
        }
      }
      ImageSequenceEntry entry;
      entry.index = item.index;
      entry.path = file_path.lexically_normal().string();
      entry.size_bytes = rev.size_bytes;
      entry.mtime_ns = rev.mtime_ns;
      sequence.entries.push_back(std::move(entry));
    }
    ImageRgba8 sample;
    if (!read_image_rgba8(sequence.entries.front().path.c_str(), &sample) ||
        sample.width <= 0 || sample.height <= 0) {
      // Cannot establish dimensions; treat each entry as standalone.
      for (const auto &item : group.items) {
        standalone_paths.push_back(item.path);
      }
      continue;
    }
    sequence.width = static_cast<std::uint32_t>(sample.width);
    sequence.height = static_cast<std::uint32_t>(sample.height);
    if (!sequence.isValid()) {
      for (const auto &item : group.items) {
        standalone_paths.push_back(item.path);
      }
      continue;
    }
    ImportedMediaSource source;
    if (build_sequence_import(*composition, sequence, &source)) {
      push_source(std::move(source));
    }
  }

  for (const std::string &path : standalone_paths) {
    const MediaProbeResult probe = probe_media_file(path);
    if (!probe.isValid()) {
      continue;
    }
    if (probe.kind == MediaProbeKind::StaticImage ||
        probe.kind == MediaProbeKind::Video) {
      ImportedMediaSource visual_source;
      if (build_visual_import(*composition, path, probe, &visual_source)) {
        push_source(std::move(visual_source));
      }
    } else if (probe.kind == MediaProbeKind::Audio) {
      ImportedMediaSource audio_source;
      if (build_audio_import(*composition, path, probe, &audio_source)) {
        push_source(std::move(audio_source));
      }
    }
  }
  return !out_sources->empty();
}

bool RendererProjectSession::importMediaFolder(
    std::uint32_t composition_id, const std::string &folder_path,
    std::vector<ImportedMediaSource> *out_sources) {
  if (!m_hasActiveProject || !out_sources || folder_path.empty()) {
    return false;
  }
  out_sources->clear();
  const Composition *composition =
      resolve_import_composition(m_projectDocument, composition_id);
  if (!composition) {
    return false;
  }

  const std::vector<ImageSequenceSource> sequences =
      scan_folder_sequences(folder_path);
  if (sequences.empty()) {
    return false;
  }

  out_sources->reserve(sequences.size());
  for (const ImageSequenceSource &sequence : sequences) {
    ImportedMediaSource source;
    if (!build_sequence_import(*composition, sequence, &source)) {
      return false;
    }
    ImportedMediaSource *stored =
        append_imported_media_if_missing(m_projectDocument, std::move(source));
    if (!stored) {
      return false;
    }
    out_sources->push_back(*stored);
  }
  return !out_sources->empty();
}

bool RendererProjectSession::removeImportedMedia(
    Renderer &renderer, const MediaLayerContent &content,
    bool match_source_type) {
  if (!m_hasActiveProject || content.primary_uri.empty()) {
    return false;
  }

  SessionRestorePoint restore_point{
      m_projectDocument,
      std::move(m_rasterLayerRuntimes),
      std::move(renderer.m_brushInput.editSession()),
      renderer.m_contentDirty,
  };

  bool changed = false;
  std::vector<std::uint64_t> removed_source_ids;
  std::vector<MediaLayerContent> removed_media_contents;
  const auto media_end = std::remove_if(
      m_projectDocument.imported_media.begin(),
      m_projectDocument.imported_media.end(),
      [&content, match_source_type, &removed_source_ids,
       &removed_media_contents](const ImportedMediaSource &source) {
        const bool matches =
            media_identity_matches(source.content, content, match_source_type);
        if (matches) {
          removed_source_ids.push_back(source.source_id);
          removed_media_contents.push_back(source.content);
        }
        return matches;
      });
  if (media_end != m_projectDocument.imported_media.end()) {
    m_projectDocument.imported_media.erase(
        media_end, m_projectDocument.imported_media.end());
    changed = true;
  }

  for (Composition &composition : m_projectDocument.compositions) {
    const bool active_layer_removed =
        composition.active_layer_id != 0u &&
        std::any_of(
            composition.layers.begin(), composition.layers.end(),
            [&composition, &content, match_source_type,
             &removed_source_ids](const Layer &layer) {
              const AudioLayerContent *audio = audio_content(layer);
              const MediaLayerContent *media = media_content(layer);
              return layer.id == composition.active_layer_id &&
                     ((media && media_identity_matches(*media, content,
                                                       match_source_type)) ||
                      (audio && std::find(removed_source_ids.begin(),
                                          removed_source_ids.end(),
                                          audio->imported_source_id) !=
                                    removed_source_ids.end()));
            });
    const auto layer_end = std::remove_if(
        composition.layers.begin(), composition.layers.end(),
        [&content, match_source_type, &removed_source_ids](const Layer &layer) {
          const AudioLayerContent *audio = audio_content(layer);
          const MediaLayerContent *media = media_content(layer);
          return (media &&
                  media_identity_matches(*media, content, match_source_type)) ||
                 (audio && std::find(removed_source_ids.begin(),
                                     removed_source_ids.end(),
                                     audio->imported_source_id) !=
                               removed_source_ids.end());
        });
    if (layer_end == composition.layers.end()) {
      continue;
    }
    composition.layers.erase(layer_end, composition.layers.end());
    if (active_layer_removed) {
      composition.active_layer_id = 0u;
    }
    ++composition.render_revision;
    ++composition.structure_revision;
    changed = true;
  }

  if (!changed) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  for (const MediaLayerContent &removed_content : removed_media_contents) {
    renderer.m_compositionRenderer.discardMediaSource(removed_content);
  }
  renderer.m_frameCache.invalidateAll();
  renderer.resetEditPreviewState();
  renderer.requestCompositionRender();
  return true;
}

bool RendererProjectSession::importStillAsPaintLayer(
    Renderer &renderer, std::uint32_t composition_id, const std::string &path,
    FrameIndex start_frame, std::uint32_t label_slot,
    std::uint32_t *out_layer_id) {
  if (!m_hasActiveProject || !out_layer_id || path.empty() || start_frame < 0) {
    return false;
  }

  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  if (!composition ||
      start_frame >= static_cast<FrameIndex>(composition->duration_frames)) {
    return false;
  }

  ImageRgba8 decoded;
  if (!read_image_rgba8(path.c_str(), &decoded)) {
    return false;
  }

  std::vector<std::uint8_t> centered_pixels;
  if (!build_centered_rgba8_canvas(composition->width, composition->height,
                                   decoded, &centered_pixels)) {
    return false;
  }
  EncodedRgbaImportScratch import_scratch;

  SessionRestorePoint restore_point{
      m_projectDocument,
      std::move(m_rasterLayerRuntimes),
      std::move(renderer.m_brushInput.editSession()),
      renderer.m_contentDirty,
  };

  Layer *layer = AnimationAPP::create_raster_layer(
      m_projectDocument, composition_id, ExposureCreationMode::HoldUntilNext,
      label_slot);
  if (!layer) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }
  const std::uint32_t layer_id = layer->id;

  DrawingId drawing_id = kInvalidDrawingId;
  if (!AnimationAPP::create_blank_frame(m_projectDocument, composition_id,
                                        layer_id, FrameTime{start_frame},
                                        &drawing_id) ||
      drawing_id == kInvalidDrawingId) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  const RasterLayerRuntimeKey runtime_key{
      composition_id,
      layer_id,
      drawing_id,
  };
  if (!m_rasterLayerRuntimes.ensureDrawingRuntime(
          runtime_key, composition->width, composition->height,
          &m_brushToolState)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  RasterLayerRuntimeState *runtime = m_rasterLayerRuntimes.find(runtime_key);
  composition = find_composition_by_id(m_projectDocument, composition_id);
  layer = composition ? find_layer_by_id(*composition, layer_id) : nullptr;
  if (!runtime || !composition || !layer ||
      !import_encoded_rgba8_canvas(
          *runtime, import_scratch, centered_pixels.data(),
          static_cast<int>(composition->width),
          static_cast<int>(composition->height), true) ||
      !this->syncRuntimePayloadToSessionStore(
          drawing_id,
          composition->width,
          composition->height)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  if (!renderer.ensureActivePaintLayerRuntime()) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }
  markLayerPixelsChanged(*composition, *layer);
  renderer.resetEditPreviewState();
  renderer.requestCompositionRender();
  *out_layer_id = layer_id;
  return true;
}

bool RendererProjectSession::importSequenceFolderAsPaintLayer(
    Renderer &renderer, std::uint32_t composition_id,
    const std::string &folder_path, FrameIndex start_frame,
    std::uint32_t label_slot, std::uint32_t *out_layer_id) {
  if (!m_hasActiveProject || !out_layer_id || folder_path.empty() ||
      start_frame < 0) {
    return false;
  }

  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  if (!composition ||
      start_frame >= static_cast<FrameIndex>(composition->duration_frames)) {
    return false;
  }

  const std::vector<ImageSequenceSource> sequences =
      scan_folder_sequences(folder_path);
  if (sequences.size() != 1u || sequences.front().entries.empty()) {
    return false;
  }
  const ImageSequenceSource &sequence = sequences.front();
  const std::int64_t end_frame_exclusive =
      start_frame + static_cast<std::int64_t>(sequence.entries.size());
  if (end_frame_exclusive >
      static_cast<std::int64_t>(composition->duration_frames)) {
    return false;
  }

  SessionRestorePoint restore_point{
      m_projectDocument,
      std::move(m_rasterLayerRuntimes),
      std::move(renderer.m_brushInput.editSession()),
      renderer.m_contentDirty,
  };

  Layer *layer = AnimationAPP::create_raster_layer(
      m_projectDocument, composition_id, ExposureCreationMode::SingleFrame,
      label_slot);
  if (!layer) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }
  const std::uint32_t layer_id = layer->id;

  std::vector<DrawingId> drawing_ids;
  drawing_ids.reserve(sequence.entries.size());
  for (std::size_t index = 0u; index < sequence.entries.size(); ++index) {
    DrawingId drawing_id = kInvalidDrawingId;
    if (!AnimationAPP::create_blank_frame(
            m_projectDocument, composition_id, layer_id,
            FrameTime{start_frame + static_cast<FrameIndex>(index)},
            &drawing_id) ||
        drawing_id == kInvalidDrawingId) {
      std::move(restore_point).restore(*this, renderer);
      return false;
    }
    drawing_ids.push_back(drawing_id);
  }

  if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  EncodedRgbaImportScratch import_scratch;
  std::vector<DrawingId> synced_drawing_ids;
  synced_drawing_ids.reserve(drawing_ids.size());
  for (std::size_t index = 0u; index < drawing_ids.size(); ++index) {
    ImageRgba8 decoded;
    if (!read_image_rgba8(sequence.entries[index].path.c_str(), &decoded) ||
        decoded.width != static_cast<int>(sequence.width) ||
        decoded.height != static_cast<int>(sequence.height)) {
      std::move(restore_point).restore(*this, renderer);
      return false;
    }
    std::vector<std::uint8_t> centered_pixels;
    if (!build_centered_rgba8_canvas(composition->width, composition->height,
                                     decoded, &centered_pixels)) {
      std::move(restore_point).restore(*this, renderer);
      return false;
    }
    const RasterLayerRuntimeKey runtime_key{
        composition_id,
        layer_id,
        drawing_ids[index],
    };
    if (!m_rasterLayerRuntimes.ensureDrawingRuntime(
            runtime_key, composition->width, composition->height,
            &m_brushToolState)) {
      std::move(restore_point).restore(*this, renderer);
      return false;
    }
    RasterLayerRuntimeState *runtime = m_rasterLayerRuntimes.find(runtime_key);
    if (!runtime || !import_encoded_rgba8_canvas(
                        *runtime, import_scratch, centered_pixels.data(),
                        static_cast<int>(composition->width),
                        static_cast<int>(composition->height), true) ||
        !this->syncRuntimePayloadToSessionStore(
            drawing_ids[index],
            composition->width,
            composition->height)) {
      for (DrawingId synced_drawing_id : synced_drawing_ids) {
        (void)this->deleteRuntimePayloadFromSessionStore(synced_drawing_id);
      }
      std::move(restore_point).restore(*this, renderer);
      return false;
    }
    synced_drawing_ids.push_back(drawing_ids[index]);
  }

  composition = find_composition_by_id(m_projectDocument, composition_id);
  layer = composition ? find_layer_by_id(*composition, layer_id) : nullptr;
  if (!composition || !layer || !renderer.ensureActivePaintLayerRuntime()) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }
  markLayerPixelsChanged(*composition, *layer);
  renderer.resetEditPreviewState();
  renderer.requestCompositionRender();
  *out_layer_id = layer_id;
  return true;
}

bool RendererProjectSession::getTransform(std::uint32_t composition_id,
                                          std::uint32_t layer_id,
                                          TransformTargetKind target_kind,
                                          std::uint64_t source_instance_id,
                                          LayerTransform *out_transform) const {
  if (!m_hasActiveProject || !out_transform) {
    return false;
  }
  if (target_kind == TransformTargetKind::Layer) {
    const Composition *composition =
        find_composition_by_id(m_projectDocument, composition_id);
    const Layer *layer =
        composition ? find_layer_by_id(*composition, layer_id) : nullptr;
    if (!layer) {
      return false;
    }
    *out_transform = layer->transform;
    return true;
  }
  return AnimationAPP::get_layer_source_instance_transform(
      m_projectDocument, composition_id, layer_id, source_instance_id,
      out_transform);
}

bool RendererProjectSession::setTransform(Renderer &renderer,
                                          std::uint32_t composition_id,
                                          std::uint32_t layer_id,
                                          TransformTargetKind target_kind,
                                          std::uint64_t source_instance_id,
                                          const LayerTransform &transform) {
  if (!m_hasActiveProject) {
    return false;
  }
  const Composition *before =
      find_composition_by_id(m_projectDocument, composition_id);
  const std::uint64_t before_revision = before ? before->render_revision : 0u;
  const Layer *current_layer =
      before ? find_layer_by_id(*before, layer_id) : nullptr;
  const float current_opacity = current_layer ? current_layer->opacity : 1.0f;
  const bool applied =
      target_kind == TransformTargetKind::Layer
          ? set_layer_properties(m_projectDocument, composition_id, layer_id,
                                 transform, current_opacity)
          : AnimationAPP::set_layer_source_instance_transform(
                m_projectDocument, composition_id, layer_id, source_instance_id,
                transform);
  if (!applied) {
    return false;
  }
  const Composition *after =
      find_composition_by_id(m_projectDocument, composition_id);
  if (after && after->render_revision != before_revision) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::resetTransform(Renderer &renderer,
                                            std::uint32_t composition_id,
                                            std::uint32_t layer_id,
                                            TransformTargetKind target_kind,
                                            std::uint64_t source_instance_id) {
  if (!m_hasActiveProject) {
    return false;
  }
  const Composition *before =
      find_composition_by_id(m_projectDocument, composition_id);
  const std::uint64_t before_revision = before ? before->render_revision : 0u;
  const Layer *current_layer =
      before ? find_layer_by_id(*before, layer_id) : nullptr;
  const float current_opacity = current_layer ? current_layer->opacity : 1.0f;
  const bool applied =
      target_kind == TransformTargetKind::Layer
          ? set_layer_properties(m_projectDocument, composition_id, layer_id,
                                 LayerTransform{}, current_opacity)
          : AnimationAPP::reset_layer_source_instance_transform(
                m_projectDocument, composition_id, layer_id,
                source_instance_id);
  if (!applied) {
    return false;
  }
  const Composition *after =
      find_composition_by_id(m_projectDocument, composition_id);
  if (after && after->render_revision != before_revision) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::getAudioLayerMixItems(
    std::uint32_t composition_id,
    std::vector<AudioLayerMixItem> *out_items) const {
  if (!m_hasActiveProject || !out_items) {
    return false;
  }
  const Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  if (!composition) {
    return false;
  }

  out_items->clear();
  std::vector<std::uint32_t> recursion_stack;
  return collect_audio_layer_mix_items_recursive(
      m_projectDocument, *composition, 0, 0,
      timeline_frame_to_audio_sample(
          *composition, static_cast<FrameIndex>(composition->duration_frames)),
      &recursion_stack, out_items);
}

bool RendererProjectSession::createMediaLayer(
    Renderer &renderer, std::uint32_t composition_id,
    const ImportedMediaSource &source, FrameIndex start_frame,
    std::uint32_t layer_duration_frames, std::uint32_t label_slot,
    const std::string &name, std::uint32_t *out_layer_id) {
  if (!m_hasActiveProject || !out_layer_id || start_frame < 0) {
    return false;
  }
  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  if (!composition ||
      start_frame >= static_cast<FrameIndex>(composition->duration_frames)) {
    return false;
  }

  const std::uint32_t requested_duration =
      layer_duration_frames == 0u
          ? default_layer_duration_for_import(*composition, source.content)
          : layer_duration_frames;
  if (requested_duration == 0u) {
    return false;
  }
  const std::int64_t end_frame_exclusive =
      (std::min)(static_cast<std::int64_t>(composition->duration_frames),
                 start_frame + static_cast<std::int64_t>(requested_duration));
  if (end_frame_exclusive <= start_frame) {
    return false;
  }

  Layer *layer = AnimationAPP::create_media_layer(
      m_projectDocument, composition_id, source.content,
      FrameRange{start_frame, end_frame_exclusive}, label_slot,
      name.empty() ? source.display_name : name);
  if (!layer) {
    return false;
  }

  *out_layer_id = layer->id;
  renderer.resetEditPreviewState();
  renderer.requestCompositionRender();
  return true;
}

bool RendererProjectSession::createAudioLayer(
    Renderer &renderer, std::uint32_t composition_id,
    const AudioLayerContent &content, bool audio_enabled,
    FrameIndex start_frame, std::uint32_t layer_duration_frames,
    std::uint32_t label_slot, const std::string &name,
    std::uint32_t *out_layer_id) {
  if (!m_hasActiveProject || !out_layer_id || start_frame < 0) {
    return false;
  }
  if (!audio_content_schema_valid(content)) {
    return false;
  }
  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  if (!composition ||
      start_frame >= static_cast<FrameIndex>(composition->duration_frames)) {
    return false;
  }

  const std::uint32_t requested_duration =
      layer_duration_frames == 0u ? 0u : layer_duration_frames;
  const ImportedMediaSource *source =
      find_imported_source_by_id(m_projectDocument, content.imported_source_id);
  if (!source || !source->can_create_audio_layer ||
      source->audio_sample_rate == 0u || source->audio_channel_count == 0u ||
      content.stream_index != source->audio_stream_index) {
    return false;
  }
  const std::uint32_t resolved_duration =
      requested_duration == 0u
          ? default_audio_layer_duration_for_import(*composition, *source)
          : requested_duration;
  if (resolved_duration == 0u) {
    return false;
  }
  const std::int64_t end_frame_exclusive =
      (std::min)(static_cast<std::int64_t>(composition->duration_frames),
                 start_frame + static_cast<std::int64_t>(resolved_duration));
  if (end_frame_exclusive <= start_frame) {
    return false;
  }

  Layer *layer = AnimationAPP::create_audio_layer(
      m_projectDocument, composition_id, content,
      FrameRange{start_frame, end_frame_exclusive}, label_slot,
      name.empty() ? source->display_name : name);
  if (!layer) {
    return false;
  }
  layer->audio_enabled = audio_enabled;

  *out_layer_id = layer->id;
  renderer.resetEditPreviewState();
  renderer.requestCompositionRender();
  return true;
}

bool RendererProjectSession::precomposeLayers(
    Renderer &renderer, std::uint32_t parent_composition_id,
    const std::uint32_t *layer_ids, std::size_t layer_count,
    const std::string &name, std::uint32_t label_slot,
    std::uint32_t *out_composition_id, std::uint32_t *out_layer_id) {
  if (!m_hasActiveProject || !out_composition_id || !out_layer_id) {
    return false;
  }
  *out_composition_id = 0u;
  *out_layer_id = 0u;

  SessionRestorePoint restore_point{
      m_projectDocument,
      std::move(m_rasterLayerRuntimes),
      std::move(renderer.m_brushInput.editSession()),
      renderer.m_contentDirty,
  };

  PrecomposeLayersResult precompose_result;
  if (!AnimationAPP::precompose_layers(m_projectDocument, parent_composition_id,
                                       layer_ids, layer_count, name,
                                       &precompose_result, label_slot)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  for (const RasterRuntimeRemap &remap :
       precompose_result.raster_runtime_remaps) {
    if (!m_rasterLayerRuntimes.transferRuntimeFrom(restore_point.runtimes,
                                                   RasterLayerRuntimeKey{
                                                       remap.old_composition_id,
                                                       remap.old_layer_id,
                                                       remap.old_drawing_id,
                                                   },
                                                   RasterLayerRuntimeKey{
                                                       remap.new_composition_id,
                                                       remap.new_layer_id,
                                                       remap.new_drawing_id,
                                                   })) {
      std::move(restore_point).restore(*this, renderer);
      return false;
    }
  }

  renderer.resetEditPreviewState();
  renderer.requestCompositionRender();

  *out_composition_id = precompose_result.composition_id;
  *out_layer_id = precompose_result.layer_id;
  return true;
}

bool RendererProjectSession::setActiveComposition(
    Renderer &renderer, std::uint32_t composition_id) {
  if (!m_hasActiveProject) {
    return false;
  }
  DrawingId previous_active_drawing_id = kInvalidDrawingId;
  (void)resolve_active_raster_drawing_id(
      m_projectDocument, &previous_active_drawing_id);
  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  if (!composition) {
    return false;
  }
  if (previous_active_drawing_id != kInvalidDrawingId &&
      !flushAndReleaseEditWorkspace(previous_active_drawing_id)) {
    return false;
  }
  if (!releaseInactiveEditWorkspaces()) {
    return false;
  }

  Layer *active_layer = nullptr;
  if (composition->active_layer_id != 0u) {
    Layer *remembered_layer =
        find_layer_by_id(*composition, composition->active_layer_id);
    if (remembered_layer) {
      active_layer = remembered_layer;
    }
  }
  if (!active_layer) {
    for (Layer &layer : composition->layers) {
      if (layer.kind == LayerKind::Raster) {
        active_layer = &layer;
        break;
      }
    }
  }
  if (!active_layer && !composition->layers.empty()) {
    active_layer = &composition->layers.front();
  }
  const std::uint32_t previous_composition_id =
      m_projectDocument.active_composition_id;
  m_projectDocument.active_composition_id = composition_id;
  const std::uint32_t previous_layer_id = composition->active_layer_id;
  composition->active_layer_id = active_layer ? active_layer->id : 0u;
  const bool selection_changed =
      previous_composition_id != composition_id ||
      previous_layer_id != composition->active_layer_id;
  if (active_layer && raster_content(*active_layer) && active_layer->visible &&
      !renderer.ensureActivePaintLayerRuntime()) {
    m_projectDocument.active_composition_id = previous_composition_id;
    composition->active_layer_id = previous_layer_id;
    return false;
  }

  if (selection_changed) {
    renderer.resetEditPreviewState();
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setActiveLayer(Renderer &renderer,
                                            std::uint32_t composition_id,
                                            std::uint32_t layer_id) {
  DrawingId previous_active_drawing_id = kInvalidDrawingId;
  (void)resolve_active_raster_drawing_id(
      m_projectDocument, &previous_active_drawing_id);
  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  Layer *layer = (composition && layer_id != 0u)
                     ? find_layer_by_id(*composition, layer_id)
                     : nullptr;
  if (!m_hasActiveProject || !composition) {
    return false;
  }
  if (layer_id != 0u && !layer) {
    return false;
  }
  if (previous_active_drawing_id != kInvalidDrawingId &&
      !flushAndReleaseEditWorkspace(previous_active_drawing_id)) {
    return false;
  }
  if (!releaseInactiveEditWorkspaces()) {
    return false;
  }

  const std::uint32_t previous_composition_id =
      m_projectDocument.active_composition_id;
  const std::uint32_t previous_layer_id = composition->active_layer_id;
  Layer *previous_layer =
      previous_layer_id != 0u ? find_layer_by_id(*composition, previous_layer_id)
                              : nullptr;
  m_projectDocument.active_composition_id = composition_id;
  composition->active_layer_id = layer_id;
  const bool selection_changed = previous_composition_id != composition_id ||
                                 previous_layer_id != layer_id;

  if (layer && raster_content(*layer) && layer->visible &&
      !renderer.ensureActivePaintLayerRuntime()) {
    m_projectDocument.active_composition_id = previous_composition_id;
    composition->active_layer_id = previous_layer_id;
    return false;
  }

  if (selection_changed) {
    renderer.resetEditPreviewState();
    if (previous_composition_id != composition_id ||
        active_mask_source_selection_changes_composition(
            *composition, previous_layer, layer)) {
      renderer.requestCompositionRender();
    } else {
      renderer.requestOverlayRender();
    }
  }
  return true;
}

bool RendererProjectSession::renameLayer(std::uint32_t composition_id,
                                         std::uint32_t layer_id,
                                         const std::string &name) {
  if (!m_hasActiveProject) {
    return false;
  }
  return AnimationAPP::rename_layer(m_projectDocument, composition_id, layer_id,
                                    name);
}

bool RendererProjectSession::setLayerLabelSlot(std::uint32_t composition_id,
                                               std::uint32_t layer_id,
                                               std::uint32_t label_slot) {
  if (!m_hasActiveProject) {
    return false;
  }
  return AnimationAPP::set_layer_label_slot(m_projectDocument, composition_id,
                                            layer_id, label_slot);
}

bool RendererProjectSession::setLayerVisible(Renderer &renderer,
                                             std::uint32_t composition_id,
                                             std::uint32_t layer_id,
                                             bool visible) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_visible(m_projectDocument, composition_id,
                                       layer_id, visible)) {
    return false;
  }
  if (!visible && m_projectDocument.active_composition_id == composition_id) {
    Composition *composition =
        find_composition_by_id(m_projectDocument, composition_id);
    if (composition && composition->active_layer_id == layer_id) {
      renderer.resetEditPreviewState();
    }
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setLayerFrameRange(Renderer &renderer,
                                                std::uint32_t composition_id,
                                                std::uint32_t layer_id,
                                                FrameRange frame_range) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_frame_range(m_projectDocument, composition_id,
                                           layer_id, frame_range)) {
    return false;
  }
  if (m_projectDocument.active_composition_id == composition_id) {
    Composition *composition =
        find_composition_by_id(m_projectDocument, composition_id);
    if (composition && composition->active_layer_id == layer_id) {
      renderer.resetEditPreviewState();
    }
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setLayerAudioEnabled(Renderer &renderer,
                                                  std::uint32_t composition_id,
                                                  std::uint32_t layer_id,
                                                  bool audio_enabled) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_audio_enabled(m_projectDocument, composition_id,
                                             layer_id, audio_enabled)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::getAudioLayerProperties(
    std::uint32_t composition_id, std::uint32_t layer_id,
    AudioLayerContent *out_content, bool *out_audio_enabled) const {
  if (!m_hasActiveProject || !out_content) {
    return false;
  }
  const Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  if (!composition) {
    return false;
  }
  const Layer *layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return false;
  }
  const AudioLayerContent *audio = audio_content(*layer);
  if (!audio || !audio_content_schema_valid(*audio)) {
    return false;
  }
  *out_content = *audio;
  if (out_audio_enabled) {
    *out_audio_enabled = layer->audio_enabled;
  }
  return true;
}

bool RendererProjectSession::setAudioLayerProperties(
    Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
    float gain, float pan, bool audio_enabled, bool solo) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_audio_layer_properties(m_projectDocument,
                                                composition_id, layer_id, gain,
                                                pan, audio_enabled, solo)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setLayerBlendMode(Renderer &renderer,
                                               std::uint32_t composition_id,
                                               std::uint32_t layer_id,
                                               BlendMode blend_mode) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_blend_mode(m_projectDocument, composition_id,
                                          layer_id, blend_mode)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::addLayerEffect(Renderer &renderer,
                                            std::uint32_t composition_id,
                                            std::uint32_t layer_id,
                                            const Effect &effect,
                                            std::uint64_t *out_effect_instance_id) {
  if (!m_hasActiveProject || !out_effect_instance_id ||
      effect.effect_id.empty()) {
    return false;
  }
  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  Layer *layer = composition ? find_layer_by_id(*composition, layer_id)
                             : nullptr;
  if (!composition || !layer) {
    return false;
  }
  Effect next_effect = effect;
  next_effect.instance_id = allocate_effect_instance_id(m_projectDocument);
  layer->effect_stack.add(next_effect);
  mark_layer_effect_stack_changed(*composition, *layer);
  renderer.requestCompositionRender();
  *out_effect_instance_id = next_effect.instance_id;
  return true;
}

bool RendererProjectSession::updateLayerEffect(
    Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
    std::uint64_t effect_instance_id, const EffectParameterMap &parameters) {
  if (!m_hasActiveProject) {
    return false;
  }
  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  Layer *layer = composition ? find_layer_by_id(*composition, layer_id)
                             : nullptr;
  const std::size_t effect_index =
      layer ? layer->effect_stack.find_index_by_instance_id(effect_instance_id)
            : 0u;
  if (!composition || !layer || effect_index >= layer->effect_stack.effects.size()) {
    return false;
  }
  Effect& effect = layer->effect_stack.effects[effect_index];
  EffectParameterMap next_base_parameters = effect.parameters;
  bool base_changed = false;
  bool animated_changed = false;
  const FrameTime active_frame = composition->active_frame;

  for (const auto& entry : parameters) {
    const auto current_it = effect.parameters.find(entry.first);
    if (current_it == effect.parameters.end()) {
      continue;
    }
    const EffectParameterValue& next_value = entry.second;
    const std::uint32_t component_count = (std::max)(
        effect_parameter_component_count(current_it->second),
        effect_parameter_component_count(next_value));
    bool has_animated_component = false;
    for (std::uint32_t component_index = 0u;
         component_index < component_count;
         ++component_index) {
      const AnimationChannel* existing_channel = find_animation_channel(
          layer->animation,
          PropertyDomain::LayerEffect,
          0u,
          component_index,
          effect_instance_id,
          entry.first);
      if (!existing_channel || existing_channel->keyframes.empty()) {
        continue;
      }
      const std::optional<float> scalar = effect_parameter_component_value(
          next_value, component_index);
      if (!scalar.has_value()) {
        continue;
      }
      has_animated_component = true;
      AnimationChannel* channel = ensure_animation_channel(
          layer->animation,
          PropertyDomain::LayerEffect,
          0u,
          component_index,
          effect_instance_id,
          entry.first);
      bool changed = false;
      if (!channel ||
          !upsert_animation_keyframe(
              *channel, active_frame, *scalar, &changed)) {
        return false;
      }
      animated_changed = animated_changed || changed;
    }
    if (!has_animated_component) {
      if (!effect_parameter_values_equal(current_it->second, next_value)) {
        next_base_parameters[entry.first] = next_value;
        base_changed = true;
      }
      continue;
    }
    EffectParameterValue merged_base_value = current_it->second;
    for (std::uint32_t component_index = 0u;
         component_index < component_count;
         ++component_index) {
      const AnimationChannel* existing_channel = find_animation_channel(
          layer->animation,
          PropertyDomain::LayerEffect,
          0u,
          component_index,
          effect_instance_id,
          entry.first);
      if (existing_channel && !existing_channel->keyframes.empty()) {
        continue;
      }
      const std::optional<float> scalar = effect_parameter_component_value(
          next_value, component_index);
      if (!scalar.has_value()) {
        merged_base_value = next_value;
        break;
      }
      if (!set_effect_parameter_component_value(
              &merged_base_value, component_index, *scalar)) {
        merged_base_value = next_value;
        break;
      }
    }
    if (!effect_parameter_values_equal(current_it->second, merged_base_value)) {
      next_base_parameters[entry.first] = std::move(merged_base_value);
      base_changed = true;
    }
  }

  if (base_changed && !layer->effect_stack.set_params(effect_index, next_base_parameters)) {
    return false;
  }
  if (base_changed) {
    mark_layer_effect_stack_changed(*composition, *layer);
  }
  if (animated_changed) {
    mark_layer_animation_changed(*composition, *layer, PropertyDomain::LayerEffect);
  }
  if (base_changed || animated_changed) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::removeLayerEffect(Renderer &renderer,
                                               std::uint32_t composition_id,
                                               std::uint32_t layer_id,
                                               std::uint64_t effect_instance_id) {
  if (!m_hasActiveProject) {
    return false;
  }
  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  Layer *layer = composition ? find_layer_by_id(*composition, layer_id)
                             : nullptr;
  const std::size_t effect_index =
      layer ? layer->effect_stack.find_index_by_instance_id(effect_instance_id)
            : 0u;
  if (!composition || !layer ||
      effect_index >= layer->effect_stack.effects.size() ||
      !layer->effect_stack.remove(effect_index)) {
    return false;
  }
  mark_layer_effect_stack_changed(*composition, *layer);
  renderer.requestCompositionRender();
  return true;
}

bool RendererProjectSession::reorderLayerEffect(Renderer &renderer,
                                                std::uint32_t composition_id,
                                                std::uint32_t layer_id,
                                                std::uint64_t effect_instance_id,
                                                std::uint32_t to_effect_index) {
  if (!m_hasActiveProject) {
    return false;
  }
  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  Layer *layer = composition ? find_layer_by_id(*composition, layer_id)
                             : nullptr;
  const std::size_t effect_index =
      layer ? layer->effect_stack.find_index_by_instance_id(effect_instance_id)
            : 0u;
  if (!composition || !layer ||
      effect_index >= layer->effect_stack.effects.size() ||
      to_effect_index >= layer->effect_stack.effects.size()) {
    return false;
  }
  const std::uint64_t before_revision = layer->effect_stack.revision;
  if (!layer->effect_stack.reorder(effect_index, to_effect_index)) {
    return false;
  }
  if (layer->effect_stack.revision != before_revision) {
    mark_layer_effect_stack_changed(*composition, *layer);
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setLayerEffectEnabled(
    Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
    std::uint64_t effect_instance_id, bool enabled) {
  if (!m_hasActiveProject) {
    return false;
  }
  Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  Layer *layer = composition ? find_layer_by_id(*composition, layer_id)
                             : nullptr;
  const std::size_t effect_index =
      layer ? layer->effect_stack.find_index_by_instance_id(effect_instance_id)
            : 0u;
  if (!composition || !layer || effect_index >= layer->effect_stack.effects.size()) {
    return false;
  }
  const std::uint64_t before_revision = layer->effect_stack.revision;
  if (!layer->effect_stack.set_enabled(effect_index, enabled)) {
    return false;
  }
  if (layer->effect_stack.revision != before_revision) {
    mark_layer_effect_stack_changed(*composition, *layer);
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::getLayerEffectStack(
    std::uint32_t composition_id, std::uint32_t layer_id,
    std::vector<Effect> *out_effects) const {
  if (!m_hasActiveProject || !out_effects) {
    return false;
  }
  const Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  const Layer *layer =
      composition ? find_layer_by_id(*composition, layer_id) : nullptr;
  if (!composition || !layer) {
    return false;
  }
  *out_effects = layer->effect_stack.effects;
  return true;
}

bool RendererProjectSession::assignLayerMask(Renderer &renderer,
                                             std::uint32_t composition_id,
                                             std::uint32_t target_layer_id,
                                             std::uint32_t source_layer_id,
                                             std::uint64_t preferred_slot_id) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::add_layer_mask(m_projectDocument, composition_id,
                                    target_layer_id, source_layer_id,
                                    preferred_slot_id, nullptr)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::removeLayerMask(Renderer &renderer,
                                             std::uint32_t composition_id,
                                             std::uint32_t target_layer_id,
                                             std::uint64_t slot_id) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::remove_layer_mask(m_projectDocument, composition_id,
                                       target_layer_id, slot_id)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setLayerMaskEnabled(Renderer &renderer,
                                                 std::uint32_t composition_id,
                                                 std::uint32_t target_layer_id,
                                                 std::uint64_t slot_id,
                                                 bool enabled) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_mask_enabled(m_projectDocument, composition_id,
                                            target_layer_id, slot_id,
                                            enabled)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setLayerMaskInverted(Renderer &renderer,
                                                  std::uint32_t composition_id,
                                                  std::uint32_t target_layer_id,
                                                  std::uint64_t slot_id,
                                                  bool inverted) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_mask_inverted(m_projectDocument, composition_id,
                                             target_layer_id, slot_id,
                                             inverted)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setLayerMaskMode(Renderer &renderer,
                                              std::uint32_t composition_id,
                                              std::uint32_t target_layer_id,
                                              std::uint64_t slot_id,
                                              LayerMaskMode mode) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_mask_mode(m_projectDocument, composition_id,
                                         target_layer_id, slot_id, mode)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setLayerMaskOpacity(Renderer &renderer,
                                                 std::uint32_t composition_id,
                                                 std::uint32_t target_layer_id,
                                                 std::uint64_t slot_id,
                                                 float opacity) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_mask_opacity(m_projectDocument, composition_id,
                                            target_layer_id, slot_id,
                                            opacity)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setLayerMaskFeather(Renderer &renderer,
                                                 std::uint32_t composition_id,
                                                 std::uint32_t target_layer_id,
                                                 std::uint64_t slot_id,
                                                 float feather_radius) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_mask_feather(m_projectDocument, composition_id,
                                            target_layer_id, slot_id,
                                            feather_radius)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::reorderLayerMask(Renderer &renderer,
                                              std::uint32_t composition_id,
                                              std::uint32_t target_layer_id,
                                              std::uint64_t slot_id,
                                              std::uint64_t before_slot_id) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::reorder_layer_mask(m_projectDocument, composition_id,
                                        target_layer_id, slot_id,
                                        before_slot_id)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setLayerProperties(Renderer &renderer,
                                                std::uint32_t composition_id,
                                                std::uint32_t layer_id,
                                                const LayerTransform &transform,
                                                float opacity) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_properties(m_projectDocument, composition_id,
                                          layer_id, transform, opacity)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::togglePropertyAnimation(
    Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
    PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, std::uint64_t effect_instance_id,
    std::string_view effect_parameter_id) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::toggle_layer_property_animation(
          m_projectDocument, composition_id, layer_id, domain, slot_index,
          component_index, effect_instance_id, effect_parameter_id)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setPropertyKeyframe(
    Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
    PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, FrameTime frame, float value,
    std::uint64_t effect_instance_id, std::string_view effect_parameter_id) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_property_keyframe(
          m_projectDocument, composition_id, layer_id, domain, slot_index,
          component_index, frame, value, effect_instance_id,
          effect_parameter_id)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::deletePropertyKeyframes(
    Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
    PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, const FrameTime *frames,
    std::size_t frame_count, std::uint64_t effect_instance_id,
    std::string_view effect_parameter_id) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::delete_layer_property_keyframes(
          m_projectDocument, composition_id, layer_id, domain, slot_index,
          component_index, frames, frame_count, effect_instance_id,
          effect_parameter_id)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::movePropertyKeyframes(
    Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
    PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, const FrameTime *frames,
    std::size_t frame_count, FrameTime frame_delta,
    std::uint64_t effect_instance_id, std::string_view effect_parameter_id) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::move_layer_property_keyframes(
          m_projectDocument, composition_id, layer_id, domain, slot_index,
          component_index, frames, frame_count, frame_delta,
          effect_instance_id, effect_parameter_id)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setPropertyKeyframeInterpolation(
    Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
    PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, const FrameTime *frames,
    std::size_t frame_count, AnimationInterpolationMode interpolation,
    std::uint64_t effect_instance_id, std::string_view effect_parameter_id) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_property_keyframe_interpolation(
          m_projectDocument, composition_id, layer_id, domain, slot_index,
          component_index, frames, frame_count, interpolation,
          effect_instance_id, effect_parameter_id)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::setPropertyKeyframeTangents(
    Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
    PropertyDomain domain, std::uint32_t slot_index,
    std::uint32_t component_index, const FrameTime *frames,
    std::size_t frame_count, AnimationTangentMode in_tangent_mode,
    AnimationTangentMode out_tangent_mode, float in_tangent_slope,
    float out_tangent_slope, float in_tangent_frame_delta,
    float out_tangent_frame_delta, std::uint64_t effect_instance_id,
    std::string_view effect_parameter_id) {
  if (!m_hasActiveProject) {
    return false;
  }
  const std::uint64_t before_revision =
      composition_render_revision(m_projectDocument, composition_id);
  if (!AnimationAPP::set_layer_property_keyframe_tangents(
          m_projectDocument, composition_id, layer_id, domain, slot_index,
          component_index, frames, frame_count, in_tangent_mode,
          out_tangent_mode, in_tangent_slope, out_tangent_slope,
          in_tangent_frame_delta, out_tangent_frame_delta,
          effect_instance_id, effect_parameter_id)) {
    return false;
  }
  if (composition_render_changed(m_projectDocument, composition_id,
                                 before_revision)) {
    renderer.requestCompositionRender();
  }
  return true;
}

bool RendererProjectSession::deleteLayer(Renderer &renderer,
                                         std::uint32_t composition_id,
                                         std::uint32_t layer_id) {
  if (!m_hasActiveProject) {
    return false;
  }

  SessionRestorePoint restore_point{
      m_projectDocument,
      std::move(m_rasterLayerRuntimes),
      std::move(renderer.m_brushInput.editSession()),
      renderer.m_contentDirty,
  };

  if (!AnimationAPP::delete_layer(m_projectDocument, composition_id,
                                  layer_id)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
    std::move(restore_point).restore(*this, renderer);
    return false;
  }

  renderer.resetEditPreviewState();
  renderer.requestCompositionRender();
  return true;
}

} // namespace AnimationAPP
