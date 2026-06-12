# Audio Playback + Mixing Architecture Plan — V1 Target

## Goal

Implement native editor audio preview for AnimationAPP using:

* FFmpeg for media/audio decode and probing;
* libswresample for normalization into one playback format;
* miniaudio for low-latency realtime device output;
* a custom timeline mixer owned by the native engine;
* audio-as-master-clock playback sync for preview.

This plan targets the real current app shape:

* Flutter editor shell + timeline + right panel + media browser;
* native `EngineCore` project/composition/layer model;
* Windows host bridge through `windows/runner/engine_plugin.*`;
* Flutter/native bridge centralized in `lib/shared/engine/engine_service.dart`;
* current import flow in `lib/features/right_panel/application/media_panel_controller.dart`;
* current layer/runtime model in `EngineCore/include/project/layer.h`;
* current layer summaries in `lib/shared/engine/engine_layer_snapshot.dart`;
* current timeline property/keyframe infrastructure already used for layer transform, opacity, and FX parameters.

The V1 target is **reliable multi-layer timeline audio preview**, not final audio authoring:

* import audio from regular audio files and from video files that contain audio;
* represent audio on the timeline with a real audio layer type;
* play multiple audio layers together during preview;
* gain/mute/solo/pan;
* play/pause/stop/seek;
* render follows audio clock;
* background decode/cache;
* silence/fade on missing audio data or severe realtime failure;
* audio layer properties in the right properties window;
* animatable audio properties for V1-critical controls;
* mixer shape reusable later for export.

Rename note:

* This document now uses `V1`.
* Do not keep calling this target `V1.5`. There was no earlier `V1`.

Do **not** implement AE-style realtime audio slowdown/time-stretching in V1.

---

## Repo-specific product contract

V1 audio should fit current repo ownership boundaries instead of inventing a second architecture.

Flutter owns:

* import UX and placement choices in the media panel / menus;
* timeline presentation for audio layers;
* right-panel properties UI for audio layers;
* playback commands and UI state routing;
* property editing and keyframe authoring through existing timeline/property command flow.

C++ owns:

* audio source probing details;
* decode, resample, cache, and mix;
* audio playback device;
* audio timeline snapshot building used by the callback;
* mapping engine layer state + animation channels to evaluated audio mix parameters;
* render-time sync against audio clock.

Bridge rule:

* Flutter widgets do not talk to raw audio device code.
* Audio preview commands go through `EngineService` and existing lifecycle/input channel ownership.
* Audio layer creation/import/property edits become explicit engine APIs / command payloads, not ad hoc widget logic.

---

## Core policy decisions

### 1. Audio is the realtime master clock

During preview playback:

```text
audio device sample cursor = source of truth
render loop follows current audio timeline time
visual frames may skip/drop to catch up
audio callback never waits for render
```

Do **not** sync audio to render completion time.

### 2. Use one miniaudio playback device

Do not create one device per track or clip.

Use:

```text
one ma_device
one callback
one custom mixer
many timeline layers/clips mixed into one output buffer
```

### 3. Normalize all decoded audio before playback

Canonical V1 playback format:

```text
sample rate: 48000 Hz
channels: stereo
sample format: float32
layout: interleaved
```

Use FFmpeg decode + libswresample to convert imported audio into this format.

### 4. Do not decode inside the audio callback

The callback must not:

```text
call FFmpeg
open files
allocate memory
lock blocking mutexes
wait for render/UI/background jobs
modify project/timeline data
```

The callback may:

```text
read atomics
read immutable timeline snapshot pointer
read already-decoded PCM chunks
mix into output
advance audio sample cursor
write silence if data is missing
```

### 5. New V1 audio should use a dedicated audio layer kind

Do not overload existing `Media` layer semantics until they become policy-confused.

V1 should introduce a real native/Flutter audio layer contract:

```text
Raster
Media
Composition
Audio   <- new
```

Reason:

* current `Media` layer contract is render-first and carries image/video presentation fields;
* audio needs separate timeline behavior, properties, summary payloads, missing-source handling, and mixer integration;
* video with embedded audio must be placeable as visual media plus audio timeline content without forcing audio policy into every media-layer codepath.

### 6. No realtime time-stretching in V1

If render cannot keep up:

```text
small visual drift:
  render current audio time and skip visual frames

large drift:
  fade audio out or stop audio preview

export:
  never use realtime drift policy
```

### 7. V1 animatable audio properties must use existing keyframe infrastructure

Do not build a separate automation system for V1.

Use existing engine animation/property plumbing already present around:

* `LayerAnimation`
* `AnimationChannel`
* `PropertyDomain`
* `engine_get_composition_timeline(...)`
* `ENGINE_COMMAND_TOGGLE_PROPERTY_ANIMATION`
* `ENGINE_COMMAND_SET_PROPERTY_KEYFRAME`
* `ENGINE_COMMAND_DELETE_PROPERTY_KEYFRAMES`
* `ENGINE_COMMAND_MOVE_PROPERTY_KEYFRAMES`

V1 target:

* animatable `gain`;
* animatable `pan`;
* optional static `mute` and `solo` only;
* no generalized automation lanes beyond what current property/timeline UI can reasonably host.

---

## High-level architecture

```text
Flutter media import UI
  -> MediaImportController / top-menu actions
  -> EngineService
  -> engine import/probe APIs
  -> imported media registry in native project

Flutter timeline + right-panel audio UI
  -> EngineService property/layer commands
  -> native project layer model + animation channels

AudioPreviewController / Engine audio facade
  owns playback state API
  publishes immutable AudioTimelineSnapshot
  coordinates prefetch around playhead

AudioPlaybackEngine
  owns ma_device
  owns playback atomics
  owns current immutable AudioTimelineSnapshot pointer
  exposes current audio timeline time

AudioMixer
  mixes requested timeline sample range into float32 stereo output
  handles clip overlap, gain, pan, mute, solo, fades

AudioSourceCache
  owns decoded/normalized PCM sources
  supports chunk lookup by source id and sample range

AudioDecodeWorker
  uses FFmpeg + swresample
  fills AudioSourceCache in background
```

---

## Required model additions

### Native layer model

Update `EngineCore/include/project/layer.h` and dependent codepaths to add:

* `LayerKind::Audio`
* `AudioLayerContent`
* evaluated audio property helpers
* serialization for the new content block

Suggested shape:

```cpp
struct AudioLayerContent {
  std::string primary_uri;
  std::uint32_t stream_index = 0u;
  std::uint64_t source_revision = 0u;

  std::int64_t source_in_sample = 0;
  std::int64_t source_out_sample_exclusive = 0;

  float gain = 1.0f;
  float pan = 0.0f;
  bool muted = false;
  bool solo = false;
};
```

Notes:

* Layer `frame_range` still places the audio layer on the composition timeline.
* Audio source trim needs sample-domain ownership in native code even if Flutter edits by frames/time.
* Keep audio policy out of `MediaLayerContent` unless a later cleanup deliberately unifies them.

### Flutter layer snapshot / bridge model

Update:

* `lib/shared/engine/engine_layer_snapshot.dart`
* native `EngineLayerSummary`
* layer list serialization/deserialization

Add audio-summary fields needed by timeline/properties UI, such as:

* source duration;
* source sample rate;
* audio resolved/missing;
* gain;
* pan;
* muted;
* solo.

Do not force Flutter to infer audio-ness from `Media` layer fields.

### Property domains / channels

Extend native property addressing so audio properties can participate in keyframes and timeline queries.

Suggested additions:

```cpp
enum class PropertyDomain : std::uint8_t {
  LayerTransform = 0u,
  LayerOpacity = 1u,
  LayerEffectParameter = 2u,
  LayerAudio = 3u,
};
```

Suggested channel ids:

```cpp
enum class LayerAnimationChannelId : std::uint8_t {
  ...
  AudioGain = 8u,
  AudioPan = 9u,
};
```

V1 rule:

* `gain` and `pan` are animatable.
* `mute` and `solo` remain direct booleans for now.

---

## Import and source ownership contract

V1 must explicitly cover import, because audio preview depends on project-owned imported source metadata.

### Current repo reality

Current import flow already exists for:

* file import;
* folder import;
* still-to-paint-layer import;
* sequence-folder-to-paint-layer import;
* imported media registry and missing media reporting.

This lives mainly around:

* `lib/features/right_panel/application/media_panel_controller.dart`
* `lib/features/right_panel/presentation/right_media_panel.dart`
* `lib/shared/engine/engine_media_models.dart`
* `engine_import_media_file`
* `engine_import_media_folder`
* `engine_get_project_imported_media`
* `engine_get_project_missing_media`

### V1 import requirements

Support these import cases:

1. Regular audio file import.
2. Video file import where audio stream exists.
3. Folder import that may contain audio files alongside current image/video support.
4. Placement of imported source as audio layer.
5. Optional paired placement from video import:
   * video-only media layer;
   * audio-only audio layer;
   * both together.

### Probe contract changes

Current probe models are image/video oriented. V1 should extend probe and imported-source summaries to express:

* audio-only source kind;
* has-audio / has-video flags for video sources;
* stream counts or chosen stream index;
* audio duration;
* source sample rate;
* channel count;
* whether the source can create:
  * media layer,
  * audio layer,
  * both.

Do not hide this behind vague booleans in Flutter. The engine should return explicit capabilities.

### Imported-source ownership

Prefer one imported-source registry entry per source file/sequence, reusable by layer placement.

V1 should let one imported source back:

* a media layer;
* an audio layer;
* both, for the same video file.

That keeps decode/cache ownership closer to project media identity instead of per-layer duplication.

---

## Suggested data model for mixer snapshots

```cpp
using AudioSourceId = std::uint64_t;

struct AudioClip {
  AudioSourceId source_id = 0;

  std::int64_t timeline_start_sample = 0;
  std::int64_t timeline_end_sample = 0;
  std::int64_t source_start_sample = 0;

  float gain = 1.0f;
  float pan = 0.0f;
  bool muted = false;
};

struct AudioTrack {
  std::uint32_t layer_id = 0u;
  std::vector<AudioClip> clips;

  float gain = 1.0f;
  float pan = 0.0f;
  bool muted = false;
  bool solo = false;
};

struct AudioTimelineSnapshot {
  std::uint32_t sample_rate = 48000;
  std::uint32_t channels = 2;
  std::vector<AudioTrack> tracks;
};
```

Playback state remains callback-safe:

```cpp
enum class AudioPlaybackState : std::uint8_t {
  Stopped,
  Playing,
  Paused,
};

struct AudioClockState {
  std::atomic<AudioPlaybackState> state;
  std::atomic<std::int64_t> playback_start_timeline_sample;
  std::atomic<std::int64_t> submitted_output_frames;
};
```

---

## Phased implementation

## Phase 1 — Add miniaudio device wrapper

### Goal

Create a minimal native playback device wrapper that can output silence and a test tone.

### Tasks

* Integrate miniaudio into the native build.
* Create `AudioPlaybackEngine` in native code.
* Initialize one playback `ma_device`.
* Request:
  * `ma_format_f32`
  * 2 channels
  * 48000 Hz
* Set `pUserData` to the playback engine instance.
* Implement data callback.
* Start/stop device outside callback only.

### Miniaudio function reference

```cpp
ma_device_config config = ma_device_config_init(ma_device_type_playback);

config.playback.format = ma_format_f32;
config.playback.channels = 2;
config.sampleRate = 48000;
config.dataCallback = audio_data_callback;
config.pUserData = this;

ma_device_init(nullptr, &config, &device);
ma_device_start(&device);
ma_device_stop(&device);
ma_device_uninit(&device);
```

Callback shape:

```cpp
void audio_data_callback(
  ma_device* device,
  void* output,
  const void* input,
  ma_uint32 frame_count);
```

Callback rule:

```text
write exactly frame_count frames to output
ignore input for playback
never block
never call ma_device_start/stop/uninit from callback
```

### Acceptance

* App can initialize audio device.
* Callback fills silence.
* Test tone plays without glitches.

---

## Phase 2 — Implement audio clock

### Goal

Expose an audio-master timeline clock for preview/render.

### Tasks

* Add play/pause/stop/seek state.
* Track playback start sample + submitted output frames.
* Expose current audio timeline sample/seconds to render loop.
* Add TODO hook for later output-latency compensation.

### Clock formula

```cpp
timeline_sample =
  playback_start_timeline_sample + submitted_output_frames;

timeline_seconds =
  double(timeline_sample) / 48000.0;
```

Playback API sketch:

```cpp
void play_from(double timeline_seconds);
void pause();
void stop();
void seek(double timeline_seconds);

double current_audio_timeline_seconds() const;
std::int64_t current_audio_timeline_sample() const;
```

### Acceptance

* Render loop can query audio time.
* Playhead can follow audio clock.
* Seek resets clock correctly.

---

## Phase 3 — Build mixer with synthetic sources

### Goal

Validate callback-safe mixing before FFmpeg complexity.

### Tasks

* Implement `AudioMixer::mix(...)`.
* Support synthetic sources first:
  * sine
  * silence
  * noise/test pattern
* Support overlap, gain, mute, solo, pan.
* Keep callback allocation-free.

### Mixer function sketch

```cpp
void mix_timeline_audio(
  const AudioTimelineSnapshot& snapshot,
  std::int64_t timeline_start_sample,
  std::uint32_t frame_count,
  float* out_interleaved_stereo);
```

### Mixer behavior

```text
clear output buffer to 0
detect whether any track is soloed
for each track:
  skip muted tracks
  skip non-solo tracks when solo mode is active
  for each clip:
    intersect clip range with requested timeline range
    compute source sample offset
    read/generate source PCM
    apply clip gain
    apply track gain
    apply pan
    accumulate into output
soft-limit/clamp final output
```

Pan formula for V1 first pass:

```cpp
left_gain  = pan <= 0 ? 1.0f : 1.0f - pan;
right_gain = pan >= 0 ? 1.0f : 1.0f + pan;
```

### Acceptance

* Multiple synthetic clips overlap correctly.
* Track mute/solo works.
* Gain/pan work.

---

## Phase 4 — Publish immutable audio snapshots

### Goal

Make timeline audio data safe for callback reads.

### Tasks

* Build `AudioTimelineSnapshot` off the callback thread.
* Publish atomically to playback engine.
* Keep old snapshots alive until callback no longer uses them.

### Snapshot handoff examples

Acceptable first implementation:

```cpp
std::shared_ptr<const AudioTimelineSnapshot> current_snapshot;
std::mutex snapshot_mutex;
```

But do not lock this mutex in the callback if avoidable.

Preferred implementation:

```cpp
std::atomic<std::shared_ptr<const AudioTimelineSnapshot>> current_snapshot;
```

or a small double-buffered pointer handoff.

### Acceptance

* Timeline edits publish new snapshots safely.
* Callback never sees partial mutation.

---

## Phase 5 — Extend import/probe contracts for audio

### Goal

Make project import flows understand audio-only and audio-capable sources.

### Tasks

* Extend native probe/import summaries for audio metadata.
* Extend Flutter media models in `lib/shared/engine/engine_media_models.dart`.
* Update `MediaImportController` placement decisions:
  * regular audio file -> audio layer placement path
  * video with audio -> choose media layer, audio layer, or both
* Update media browser UI copy/actions in `right_media_panel.dart`.
* Ensure missing-media reporting works for audio-backed sources too.

### Acceptance

* Audio file import works through existing import UX.
* Video import can expose audio placement choices.
* Imported-source registry carries enough data to create audio layers later.

---

## Phase 6 — Add FFmpeg audio decode + normalized PCM cache

### Goal

Decode imported source audio into the canonical playback format.

### Tasks

* Open source with libavformat.
* Find best audio stream.
* Decode packets/frames.
* Normalize with libswresample to:
  * float32
  * stereo
  * 48000 Hz
  * interleaved
* Store decoded PCM in `AudioSourceCache`.
* Full-RAM decode acceptable first for short sources.
* Chunked background cache required for larger sources.

### FFmpeg decode function reference

```cpp
avformat_open_input(...);
avformat_find_stream_info(...);
av_find_best_stream(..., AVMEDIA_TYPE_AUDIO, ...);
avcodec_find_decoder(...);
avcodec_alloc_context3(...);
avcodec_parameters_to_context(...);
avcodec_open2(...);

av_read_frame(...);
avcodec_send_packet(...);
avcodec_receive_frame(...);
avcodec_send_packet(codec_ctx, nullptr); // flush
```

### libswresample function reference

Use modern channel-layout API where available:

```cpp
SwrContext* swr = nullptr;

swr_alloc_set_opts2(
  &swr,
  &out_ch_layout,
  out_sample_fmt,
  out_sample_rate,
  &in_ch_layout,
  in_sample_fmt,
  in_sample_rate,
  0,
  nullptr);

swr_init(swr);
swr_convert(...);
swr_free(&swr);
```

Target output:

```cpp
out_sample_fmt = AV_SAMPLE_FMT_FLT;
out_sample_rate = 48000;
out_channels = 2;
```

Store as interleaved stereo float:

```text
L R L R L R ...
```

Timestamp handling:

* Use decoded audio frame PTS when available.
* For V1, source cache may store normalized PCM from source sample `0`; layer placement and source trim decide timeline placement.

### Acceptance

* Audio from file or video source decodes.
* PCM plays through mixer.
* Callback never touches FFmpeg.

---

## Phase 7 — Add native audio layer kind + serialization

### Goal

Make audio first-class in project/layer contracts.

### Tasks

* Add `Audio` to native `LayerKind`.
* Add `AudioLayerContent` to `LayerContent`.
* Update project serialization/deserialization.
* Extend bridge structs:
  * `EngineLayerKind`
  * `EngineLayerSummary`
  * any create/update payloads needed for audio layers
* Extend Flutter `EngineLayerKind` and snapshot parsing.

### Acceptance

* Project can save/load audio layers.
* Flutter receives audio layer summaries without abusing media-layer fields.

---

## Phase 8 — Add audio-layer creation and placement APIs

### Goal

Place imported sources onto the timeline as audio layers.

### Tasks

* Add native engine API for `create_audio_layer(...)`.
* Add `EngineService` method for audio layer creation.
* Wire placement from media browser / import flows.
* Support creation from:
  * audio file import
  * video import with audio
  * existing imported-source entry
* Define initial layer defaults:
  * start at active frame
  * gain `1.0`
  * pan `0.0`
  * muted `false`
  * solo `false`

### Acceptance

* User can place an imported audio source on active composition timeline.
* User can place video audio as a separate audio layer.

---

## Phase 9 — Build timeline snapshot from real audio layers

### Goal

Connect project layers and animation channels to audio mixing.

### Tasks

* Convert audio layers into `AudioTimelineSnapshot`.
* Translate layer frame range to timeline sample range using composition timebase.
* Respect source trims and source duration.
* Evaluate animated audio properties at mix time or precompute safe snapshot values as needed.
* Ignore non-audio layers for mixer snapshot generation.

### Layer behavior rule

Initial V1 rules:

```text
no time-stretch
no pitch-shift
no clip speed changes
no audio effects stack
```

If a video import is placed as both visual + audio, the audio layer should reference the video file's audio stream through the imported-source registry instead of duplicating decode ownership.

### Acceptance

* Multiple audio layers play together.
* Moving a layer changes playback timing.
* Trim/range changes affect playback correctly.

---

## Phase 10 — Add right-panel audio properties UI

### Goal

Expose audio-layer editing in the existing properties window model.

### Tasks

* Add audio tool/properties kind selection where appropriate.
* Add dedicated audio layer properties panel under `lib/features/right_panel/presentation`.
* Show at minimum:
  * gain
  * pan
  * mute
  * solo
  * source info summary
  * trim/time info if practical for V1
* Keep interactive draft state local; commit real changes through controller commands.

### Animation requirement

This panel must support animatable properties for V1 controls that need it:

* gain
* pan

That means:

* toggle animation state;
* add/update/delete keyframes through existing command model;
* show current keyed/non-keyed state consistently with other animatable property UI.

### Acceptance

* Selecting an audio layer shows audio properties.
* Gain/pan edits work.
* Gain/pan can be keyed from the properties panel.

---

## Phase 11 — Extend timeline UI for audio layers

### Goal

Make audio layers visible/editable in existing timeline workflows.

### Tasks

* Extend layer list / track area for audio layer rows.
* Provide distinct icon/labeling for audio layers.
* Decide minimal V1 clip presentation:
  * plain bar row first;
  * waveform optional later if cheap and non-blocking.
* Keep existing zoom/scroll/timebase math in `timeline_zoom_geometry.dart` and related domain code.
* Ensure audio property keyframes appear through current property/timeline infrastructure.

### Acceptance

* Audio layers appear in timeline.
* Range/move edits work.
* Audio keyframes can be inspected/edited using existing timeline graph patterns where supported.

---

## Phase 12 — Sync render to audio clock

### Goal

Use audio clock to drive preview playhead and render time.

### Tasks

* Render loop queries `current_audio_timeline_seconds()`.
* Playhead follows audio time.
* Renderer requests current audio time.
* If render is late, skip visuals rather than delay audio.

### Drift policy

```text
visual drift < 50 ms:
  ignore

50-150 ms:
  render current audio time naturally

150-350 ms:
  hard-resync visual playhead to audio clock

> 350-500 ms:
  fade or stop audio preview
  optionally surface preview-too-slow state
```

### Acceptance

* Audio does not stutter because render is slow.
* Render follows audio.
* Severe overload fades/stops audio instead of drifting forever.

---

## Phase 13 — Add playback controls + bridge surface

### Goal

Expose minimal playback control/status to Flutter.

### API shape

Preview-facing API should include:

```cpp
bool initialize_audio_playback();
void shutdown_audio_playback();

void set_audio_timeline_snapshot(
  std::shared_ptr<const AudioTimelineSnapshot> snapshot);

void play_audio_from(double timeline_seconds);
void pause_audio();
void stop_audio();
void seek_audio(double timeline_seconds);

AudioPlaybackStatus query_audio_playback_status();
```

Flutter bridge needs enough status for:

* playing/paused/stopped
* current timeline time
* underrun count
* device ready / preview failure state

Suggested status shape:

```cpp
struct AudioPlaybackStatus {
  bool device_ready = false;
  bool playing = false;
  double timeline_seconds = 0.0;
  std::uint64_t underrun_count = 0;
  std::uint64_t mixed_frame_count = 0;
};
```

### Acceptance

* App can play/pause/stop/seek audio preview.
* Flutter can query status for UI/debugging.

---

## Phase 14 — Export path alignment

### Goal

Implement full muxed audio+video export in the existing native export path, using the same audio layer model and core mixer math as preview but without realtime-device behavior.

### Current repo reality

Current native export already exists in `EngineCore/src/io/media/media_export_session.cpp` and already handles:

* export job lifecycle through `MediaExportSession`;
* container/codec capability reporting;
* video-only render/export loop;
* FFmpeg output context and video stream creation;
* RGBA readback -> `sws_scale(...)` -> encoded video packets;
* `engine_start_media_export(...)` / `engine_poll_media_export(...)`.

V1 should extend this path to export final audio, not just preserve compatibility for later.

### Export contract

Preview and export should share:

* audio layer model;
* timeline sample math;
* gain/pan evaluation;
* imported-source ownership and decode path;
* deterministic mixer core.

Preview should not share:

* miniaudio callback
* realtime underrun behavior
* silence-on-cache-miss fallback policy

Export should mix exact sample ranges in deterministic order and feed encoded audio frames to the muxer.

### V1 export scope

V1 export should produce:

* video-only output when the composition has no audible audio layers;
* muxed audio+video output when audible audio layers exist;
* correct A/V duration based on composition duration and composition FPS;
* final output through existing supported containers/codecs:
  * MP4 + H.264
  * MP4 + AV1
  * WebM + VP8
  * WebM + VP9
  * WebM + AV1

Audio codec policy for V1:

* MP4: AAC if available in shipped FFmpeg build.
* WebM: Opus if available in shipped FFmpeg build.

If a required audio encoder is unavailable in the bundled FFmpeg build:

* fail export request early with explicit error text, or
* expose capability/status clearly so Flutter can disable incompatible combinations.

Do not silently fall back to video-only when audio layers exist.

### Native implementation tasks

#### 1. Extend export capability and request contract

Update current export capability/request/progress model to describe audio support explicitly.

Likely additions:

* capability says whether selected container supports an audio encoder in the current build;
* request can include:
  * `include_audio`
  * optional audio bitrate / quality
* progress can report:
  * audio stream active
  * audio frames or samples completed
  * final mux stage / trailer stage

This should stay inside existing `EngineMediaExport*` API family, not a separate export subsystem.

#### 2. Add audio stream setup inside `MediaExportSession`

Alongside current video stream creation, add:

* `avformat_new_stream(...)` for audio;
* `avcodec_find_encoder(...)` or `avcodec_find_encoder_by_name(...)` for chosen audio codec;
* `avcodec_alloc_context3(...)`;
* set canonical export audio format:
  * 48000 Hz
  * stereo
  * target encoder sample format
* `avcodec_open2(...)`;
* `avcodec_parameters_from_context(...)`;
* stream `time_base` in audio sample domain.

FFmpeg muxing example pattern:

```cpp
AVStream* st = avformat_new_stream(fmt_ctx, nullptr);
AVCodecContext* c = avcodec_alloc_context3(codec);
avcodec_open2(c, codec, &opt);
avcodec_parameters_from_context(st->codecpar, c);
```

This follows FFmpeg's muxing example flow around stream creation, codec open, and parameter copy. [mux.c example](https://ffmpeg.org/doxygen/7.0/mux_8c-example.html)

#### 3. Add export-side audio frame allocator and resampler

Export should not assume mixer output already matches encoder input exactly.

Add:

* export audio frame allocator;
* `SwrContext` for export-side conversion when encoder sample format/layout differs from mixer output;
* exact sample-count handling based on encoder frame size.

FFmpeg example pattern:

```cpp
SwrContext* swr = swr_alloc();
av_opt_set_chlayout(swr, "in_chlayout", &in_layout, 0);
av_opt_set_int(swr, "in_sample_rate", in_rate, 0);
av_opt_set_sample_fmt(swr, "in_sample_fmt", in_fmt, 0);
av_opt_set_chlayout(swr, "out_chlayout", &out_layout, 0);
av_opt_set_int(swr, "out_sample_rate", out_rate, 0);
av_opt_set_sample_fmt(swr, "out_sample_fmt", out_fmt, 0);
swr_init(swr);
```

FFmpeg's mux example uses the same pattern for audio resampling before encode. [doc/examples/mux.c](https://ffmpeg.org/doxygen/6.1/doc_2examples_2mux_8c_source.html)

#### 4. Add deterministic export audio mixer entry point

Preview-side core mixer should be callable outside realtime playback:

```cpp
mix_timeline_audio(
  snapshot,
  export_start_sample,
  frame_count,
  out_interleaved_stereo);
```

This function should:

* never depend on `ma_device`;
* never apply realtime underrun recovery policy;
* never substitute silence for "background job not finished";
* require source PCM needed for export to be synchronously available or decoded ahead of time.

For export, missing source data should be a hard export failure, not a graceful preview degradation.

#### 5. Add export audio source preparation policy

Before sample mixing begins:

* resolve all referenced imported audio sources;
* fail early on missing/unreadable sources;
* prepare decode/cache state for full deterministic traversal;
* allow full-source decode or bounded chunk traversal, but behavior must be repeatable and gap-free.

This is different from preview policy:

* preview may survive chunk misses with silence;
* export must not.

#### 6. Add audio encode loop

For each export step:

* determine exact composition time range in audio samples;
* mix the next encoder-sized audio block;
* resample/convert if required;
* stamp `AVFrame::pts` in audio stream time base;
* call `avcodec_send_frame(...)`;
* drain packets with `avcodec_receive_packet(...)`;
* rescale packet timestamps if needed;
* write packets with `av_interleaved_write_frame(...)`.

FFmpeg packet write pattern:

```cpp
av_packet_rescale_ts(pkt, codec_ctx->time_base, st->time_base);
pkt->stream_index = st->index;
av_interleaved_write_frame(fmt_ctx, pkt);
```

This is straight out of FFmpeg's muxing example. [doc/examples/mux.c](https://ffmpeg.org/doxygen/6.1/doc_2examples_2mux_8c_source.html)

Encoder send/receive pattern:

```cpp
avcodec_send_frame(codec_ctx, frame);
while (true) {
  int ret = avcodec_receive_packet(codec_ctx, pkt);
  if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
    break;
  }
  ...
}
```

That matches FFmpeg's documented encoder API usage. [doc/examples/mux.c](https://ffmpeg.org/doxygen/6.1/doc_2examples_2mux_8c_source.html)

#### 7. Interleave audio and video correctly

Do not write all video then all audio.

The export loop should interleave streams by timestamp, using the muxer as intended.

Two acceptable V1 strategies:

* step both streams in timestamp order in one loop; or
* generate packets from both sides and submit via `av_interleaved_write_frame(...)` with correct PTS/DTS.

FFmpeg's mux example explicitly demonstrates interleaved write flow and timestamp-domain comparison between streams. [mux.c example](https://ffmpeg.org/doxygen/7.0/mux_8c-example.html)

#### 8. Flush both encoders and write trailer

At export end:

* flush video encoder;
* flush audio encoder;
* drain remaining packets for both;
* call `av_write_trailer(...)`;
* only then mark export completed.

FFmpeg trailer/finalization reference:

```cpp
avcodec_send_frame(video_ctx, nullptr);
avcodec_send_frame(audio_ctx, nullptr);
av_write_trailer(fmt_ctx);
```

`av_write_trailer(...)` is the muxer finalization step in FFmpeg's example flow. [doc/examples/mux.c](https://ffmpeg.org/doxygen/6.1/doc_2examples_2mux_8c_source.html)

#### 9. Wire Flutter export UX to real audio behavior

Update Flutter export UI/controller so it understands:

* composition has audible audio layers or not;
* selected container/codec supports audio export or not;
* export failure reasons from missing audio encoder or missing media sources;
* optional audio include/exclude control if product wants it in V1.

If audio export is mandatory for V1 output, the UI should not imply the file is fully exported when audio was skipped.

### Export timing rules

Video timing:

* same as current composition export path:
  * one rendered frame per composition frame;
  * frame PTS derived from composition frame index and video stream time base.

Audio timing:

* audio sample domain is authoritative for audio stream timestamps;
* total exported audio samples should match composition duration:

```cpp
total_audio_samples =
  round(composition_duration_seconds * 48000.0);
```

Layer evaluation:

* audio properties and trims must evaluate against the same composition timeline time as video export;
* no preview drift heuristics in export;
* no frame dropping;
* no silence-on-cache-miss fallback.

### Failure policy

Export must fail hard when:

* an audio layer references missing media;
* required source audio cannot decode;
* audio encoder is unavailable for selected format;
* mixed audio cannot be converted to encoder input format;
* mux write fails;
* trailer write fails.

Do not convert these into warning-only states in V1.

### Acceptance

* Existing `MediaExportSession` produces muxed audio+video output for compositions with audio layers.
* Video-only compositions still export correctly.
* Export uses shared audio layer model and mixer core, not a second audio implementation.
* Audio stream setup, encode, interleave, flush, and trailer write all complete through FFmpeg.
* Missing audio sources or unsupported encoder combinations fail early with explicit errors.
* Export output duration matches composition duration without preview-style drift behavior.

---

## V1 acceptance checklist

Audio playback V1 is complete when:

1. miniaudio device initializes and plays f32 stereo 48k output.
2. Audio callback never blocks on FFmpeg/render/UI.
3. Test tone playback works.
4. Synthetic multi-clip mixing works.
5. Audio import works for regular audio files.
6. Video import can expose audio-capable placement.
7. FFmpeg decodes source audio and libswresample normalizes it.
8. Project has a real audio layer kind end-to-end.
9. Audio layers save/load correctly.
10. Imported audio sources can be placed on the active composition.
11. Multiple audio layers can play together.
12. Gain/mute/solo/pan work.
13. Gain and pan are animatable through existing property/keyframe plumbing.
14. Audio layer properties appear in the right properties window.
15. Audio layers appear in the timeline with usable editing behavior.
16. Seeking works.
17. Playhead/render follow audio clock.
18. Slow render skips visual frames instead of delaying audio.
19. Severe drift fades/stops audio preview.
20. Long sources can use chunked background cache.
21. Missing chunks produce silence instead of callback stalls.
22. Existing `MediaExportSession` exports muxed audio+video for compositions with audio layers, with explicit failure on missing sources or unsupported audio encoders.

---

## Out of scope for V1

* AE-style audio slowdown/time-stretch.
* Pitch-preserving time stretch.
* Full audio effects stack.
* Waveform-heavy polish if it delays core playback architecture.
* VST/LV2/plugin hosting.
* Surround output.
* Hardware audio acceleration.
* Perfect latency compensation.
* Separate automation framework beyond existing keyframe/property system.

---

## Recommended implementation order

1. miniaudio device wrapper + silence/test tone.
2. audio clock and play/pause/seek.
3. synthetic mixer.
4. immutable snapshots.
5. import/probe contract extension for audio sources.
6. FFmpeg decode + swresample normalization.
7. native audio layer kind + serialization.
8. audio layer placement APIs and `EngineService` wiring.
9. build real audio snapshots from project layers.
10. right-panel audio properties + animatable gain/pan.
11. timeline audio-layer presentation/editing.
12. render follows audio clock.
13. drift handling/fade-stop policy.
14. full audio+video export implementation in `MediaExportSession`.
