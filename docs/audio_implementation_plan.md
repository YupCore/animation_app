# Audio Playback + Mixing Architecture Plan — V1 Target

## Goal

Implement native editor audio preview for AnimationAPP with the smallest contract that still delivers the intended V1 behavior:

* import audio from audio files and from video files with audio streams;
* place imported audio as first-class audio layers;
* play multiple audio layers together during preview;
* support gain, pan, mute, solo, seek, play, pause, and stop;
* let render/playhead follow an audio-master clock;
* keep decoding and file IO out of the realtime audio callback;
* expose audio layer properties in the existing timeline/properties UI;
* keyframe V1-critical audio properties through the existing property/keyframe system;
* export muxed audio+video through the existing native export path.

V1 includes editor preview and final muxed export. KISS means export reuses the same audio layer model, decoder, cache, and mixer core instead of adding a second audio implementation.

Do not implement realtime time-stretching, pitch correction, waveform polish, plugin hosting, or a separate automation system in V1.

---

## KISS Findings

The previous plan had the right direction but too much contract surface for V1. These parts are redundant or should be deferred.

### Redundant structs and fields

* `AudioTrack` plus `AudioClip` duplicates the app's existing layer model. V1 has one clip per audio layer. Use one `AudioLayerMixItem` per audible audio layer.
* Track-level `gain`, `pan`, `muted`, and `solo` duplicate `AudioLayerContent`. Keep them on the audio layer only.
* Clip-level `gain`, `pan`, and `muted` duplicate layer properties. Remove them until multiple clips per layer exist.
* `primary_uri` inside `AudioLayerContent` duplicates imported-source registry ownership. Store an imported source id plus stream index on the layer.
* `source_revision` is premature unless the imported-source registry already has mutable replacement/version semantics. Add later when source replacement exists.
* Per-list `sample_rate` and `channels` are constants for V1. Keep them as compile-time/audio constants, not fields on another wrapper.
* `mixed_frame_count` in playback status is debug-only and not needed for UI behavior. Keep `underrun_count` if useful for diagnostics.

### Redundant components

* `AudioPreviewController`, `AudioPlaybackEngine`, `AudioMixer`, `AudioSourceCache`, and `AudioDecodeWorker` describe too many named owners upfront. V1 needs:
  * one playback device/clock owner;
  * one pure mixer function/module;
  * one decode/cache owner.
* Do not add a Flutter audio facade unless `EngineService` becomes messy. Start with explicit typed methods on `EngineService`.
* Do not add a generic audio command bus. Audio commands should be explicit bridge calls or existing engine commands, matching current bridge rules.

### Redundant implementation steps

* Separate "device wrapper", "audio clock", "synthetic mixer", and "mix item list publish" phases are too granular. Implement them as one native preview core milestone.
* Synthetic `noise/test pattern` is not needed. Silence plus sine tone is enough to validate callback and mixing.
* A sophisticated chunk/cache subsystem is too much for first behavior, but V1 still needs decode-ahead caching so miniaudio never waits on FFmpeg during playback.
* Export implementation is part of V1 behavior, but the old plan over-specified FFmpeg sample code and progress fields. Keep export in V1 with a smaller contract.
* Detailed FFmpeg muxing recipes do not need to live in this plan. The implementation should follow FFmpeg's normal stream/encoder/interleaved-write flow inside existing `MediaExportSession`.
* Fine-grained drift bands are too specific. V1 only needs: render follows audio; severe drift stops or fades preview.

---

## Ownership Contract

Flutter owns:

* import and placement UX;
* timeline row presentation for audio layers;
* right-panel audio properties;
* playback UI commands;
* high-level state and keyframe authoring through existing controllers.

C++ owns:

* probing audio streams;
* decoding and resampling to the canonical playback format;
* source PCM cache;
* miniaudio playback device;
* audio clock;
* mixer;
* render/playback sync policy.
* deterministic export mixing and audio encoder/muxer integration.

Bridge rule:

* Flutter widgets do not call platform channels directly.
* Audio commands go through `EngineService`.
* Windows host glue parses method calls and queues native work, but does not own audio policy.

---

## Core V1 Decisions

### Audio is master clock

During preview:

```text
audio device sample cursor = source of truth
render loop follows current audio timeline time
audio callback never waits for render
visual frames may skip/drop
```

### One playback device

Use one miniaudio playback device:

```text
one ma_device
one callback
one mixer
many audio layers mixed into one output buffer
```

### One playback format

Decode and resample all sources before callback access:

```text
sample rate: 48000 Hz
channels: stereo
sample format: float32
layout: interleaved
```

### Callback rules

The callback may:

* read atomics;
* read the current immutable audio layer mix item list;
* read already-decoded PCM;
* mix into output;
* write silence only as a last-resort fallback if preview cache data is unexpectedly missing;
* advance the submitted-frame counter.

The callback must not:

* call FFmpeg;
* open files;
* allocate;
* take blocking locks;
* wait for render/UI/background jobs;
* mutate project/timeline state.

### Dedicated audio layer kind

Add `LayerKind::Audio`. Do not overload `Media` for audio policy.

Reason:

* current media layers are render-first;
* audio needs different timeline/properties behavior;
* video with embedded audio can become visual media plus a separate audio layer.

### Existing keyframe system only

V1 animatable audio properties:

* `gain`;
* `pan`.

Static V1 booleans:

* `muted`;
* `solo`.

Use existing `LayerAnimation`, `AnimationChannel`, `PropertyDomain`, and property command plumbing. Do not add audio automation lanes.

### Preview and export share audio core

Preview and export should share:

* audio layer model;
* imported-source ownership;
* FFmpeg decode/resample path;
* timeline sample math;
* gain/pan/mute/solo evaluation;
* pure mixer entry point.

Preview owns realtime policy:

* miniaudio callback;
* audio clock;
* underrun counter;
* decode-ahead cache policy that keeps FFmpeg ahead of playback;
* silence on unexpected cache misses as a failure fallback;
* severe drift fade/stop.

Export owns deterministic file output:

* no miniaudio dependency;
* no preview drift policy;
* no silence fallback for missing source data;
* hard failure on missing media, decode failure, unavailable encoder, mux write failure, or trailer failure.

---

## Minimal Native Model

Add a compact audio content block to `EngineCore/include/project/layer.h`:

```cpp
struct AudioLayerContent {
  std::uint64_t imported_source_id = 0;
  std::uint32_t stream_index = 0;

  std::int64_t source_start_sample = 0;
  std::int64_t source_length_samples = 0;

  float gain = 1.0f;
  float pan = 0.0f;
  bool muted = false;
  bool solo = false;
};
```

Rules:

* Layer `frame_range` places the audio layer on the composition timeline.
* Imported-source registry owns URI/path, missing state, duration, sample rate, channel count, and source identity.
* `source_length_samples == 0` can mean "use remaining source duration" if that matches local serialization style.
* Add source revision only when source replacement exists.

Property additions:

```cpp
enum class PropertyDomain : std::uint8_t {
  LayerTransform = 0u,
  LayerOpacity = 1u,
  LayerEffectParameter = 2u,
  LayerAudio = 3u,
};
```

```cpp
enum class LayerAnimationChannelId : std::uint8_t {
  // existing values...
  AudioGain,
  AudioPan,
};
```

---

## Minimal Mixer Input

Use a flat immutable list of mix items. No `AudioTimelineSnapshot`, `AudioTrack`, or `AudioClip` wrapper until V2 needs real metadata or multiple clips per layer.

```cpp
using AudioSourceId = std::uint64_t;

struct AudioLayerMixItem {
  std::uint32_t layer_id = 0;
  AudioSourceId source_id = 0;
  std::uint32_t stream_index = 0;

  std::int64_t timeline_start_sample = 0;
  std::int64_t timeline_end_sample = 0;
  std::int64_t source_start_sample = 0;

  float gain = 1.0f;
  float pan = 0.0f;
  bool muted = false;
  bool solo = false;
};
```

Mixer entry point:

```cpp
void mix_timeline_audio(
  const std::vector<AudioLayerMixItem>& layers,
  std::int64_t timeline_start_sample,
  std::uint32_t frame_count,
  float* out_interleaved_stereo);
```

Mixer behavior:

```text
clear output buffer
detect whether any layer is soloed
for each layer:
  skip muted layers
  skip non-solo layers when solo mode is active
  intersect layer sample range with requested sample range
  read source PCM from decoded cache
  apply gain and pan
  accumulate
soft-limit/clamp output
```

Pan formula for first pass:

```cpp
left_gain = pan <= 0 ? 1.0f : 1.0f - pan;
right_gain = pan >= 0 ? 1.0f : 1.0f + pan;
```

---

## Import and Probe Contract

Extend existing imported media models instead of adding a second audio registry.

Imported source summary should include:

* source kind: image, image sequence, video, audio;
* `has_video`;
* `has_audio`;
* selected or default audio `stream_index`;
* audio duration;
* source sample rate;
* source channel count;
* capability: can create media layer;
* capability: can create audio layer.

Avoid vague Flutter inference. Native probe/import should return explicit capabilities.

Placement rules:

* audio file -> create audio layer;
* video with audio -> allow visual layer, audio layer, or both;
* one imported source can back both a media layer and an audio layer.

---

## Bridge Surface

Keep bridge narrow and typed. Add only methods needed by UI behavior.

Native preview API shape:

```cpp
bool initialize_audio_playback();
void shutdown_audio_playback();

void play_audio_from(double timeline_seconds);
void pause_audio();
void stop_audio();
void seek_audio(double timeline_seconds);

AudioPlaybackStatus query_audio_playback_status();
```

Status:

```cpp
enum class AudioPlaybackState : std::uint8_t {
  Stopped,
  Playing,
  Paused,
};

struct AudioPlaybackStatus {
  bool device_ready = false;
  AudioPlaybackState state = AudioPlaybackState::Stopped;
  double timeline_seconds = 0.0;
  std::uint64_t underrun_count = 0;
};
```

Flutter-facing methods should live on `EngineService`. Add a separate Dart controller only when UI state needs one; do not add a forwarding facade.

---

## Implementation Phases

### Phase 1 - Native preview core

Build the smallest callback-safe audio engine:

* integrate miniaudio if not already wired into the build;
* initialize one f32 stereo 48 kHz playback device;
* output silence;
* output a sine test tone behind debug/test code;
* add play/pause/stop/seek atomics;
* expose current audio timeline sample/seconds;
* publish the immutable `AudioLayerMixItem` list;
* implement mixer with synthetic sine source first.

Acceptance:

* device initializes;
* callback fills exactly requested frames;
* tone plays;
* play/pause/seek updates audio time;
* synthetic overlapping layers mix with gain, pan, mute, and solo.

### Phase 2 - Audio import, decode, and cache

Extend current import/probe path:

* probe audio-only files and video files with audio streams;
* return explicit audio capabilities in imported media summaries;
* decode chosen audio stream with FFmpeg;
* resample with libswresample into f32 stereo 48 kHz interleaved PCM;
* store decoded PCM in native cache by imported source id and stream index;
* prefetch around playback so decoded PCM stays ahead of the audio device cursor.

V1 cache policy:

* full-source decode is acceptable for short sources;
* for longer sources, keep a simple rolling decoded PCM cache ahead of playback;
* seek/play should request or wait for a small primed PCM window before starting device playback when practical;
* callback reads cache only and never calls FFmpeg;
* normal playback should not have audible hiccups from decode stalls;
* callback writes silence only for unexpected misses or severe realtime failure, and increments underrun diagnostics.

Acceptance:

* audio file import works;
* video import exposes audio-capable placement;
* decoded PCM plays through mixer;
* FFmpeg decode stays ahead of playback during normal preview;
* callback never touches FFmpeg;
* no audible hiccups occur in normal cached playback.

### Phase 3 - Audio layer model and placement

Make audio first-class:

* add `LayerKind::Audio`;
* add `AudioLayerContent`;
* update project save/load;
* update native layer summaries;
* update `lib/shared/engine/engine_layer_snapshot.dart`;
* add create-audio-layer API through existing bridge path;
* build the immutable `AudioLayerMixItem` list from audio layers and animation channels.

Defaults:

* start at active frame;
* gain `1.0`;
* pan `0.0`;
* muted `false`;
* solo `false`;
* source start `0`;
* source length from source duration unless explicitly trimmed.

Acceptance:

* project saves/loads audio layers;
* imported audio can be placed on active composition timeline;
* moving/trimming a layer changes playback timing;
* multiple real audio layers play together.

### Phase 4 - Flutter timeline and properties UI

Add only visible/editor-needed UI:

* audio layer row/icon/label in timeline;
* range/move editing through existing timeline mechanisms;
* right-panel audio properties for gain, pan, mute, solo, and source summary;
* gain/pan keyframe controls through existing property/keyframe plumbing.

Rules:

* keep slider/text drafts local;
* commit edits through controller/engine commands;
* do not add a separate audio automation UI;
* do not add waveform rendering in V1 unless core playback is complete and the implementation is cheap.

Acceptance:

* selecting an audio layer shows audio properties;
* gain/pan/mute/solo edits work;
* gain/pan can be keyed;
* audio layers are usable in timeline.

### Phase 5 - Preview sync and drift handling

Connect preview rendering to audio time:

* retarget the existing native preview playback clock/cadence from independent frame advance to audio-master time when audible audio preview is active;
* render loop queries audio clock while audio preview is playing;
* playhead follows audio timeline time;
* visual frames skip/drop rather than delay audio;
* when no audible audio is active, keep the existing video-only preview cadence behavior;
* severe drift fades or stops audio preview and surfaces a clear preview failure state.

Acceptance:

* current independent preview timing is not used as master while audio preview is active;
* audio does not stutter because render is slow;
* render/playhead follow audio;
* video-only preview still works without requiring an audio device clock;
* severe overload does not drift forever.

### Phase 6 - Muxed export

Extend the existing native `MediaExportSession` instead of adding a new export subsystem:

* detect whether the composition has audible audio layers;
* prepare all referenced audio sources before export starts;
* fail early on missing media, decode failure, or unsupported audio encoder;
* add one audio stream when audible audio exists and `include_audio` is enabled;
* mix exact audio sample ranges with the shared mixer;
* convert mixer f32 stereo 48 kHz output to encoder input format when needed;
* encode audio packets and interleave them with video packets by timestamp;
* flush video and audio encoders;
* write trailer before marking export complete.

Container/codec policy:

* MP4 uses AAC when available in the bundled FFmpeg build.
* WebM uses Opus when available in the bundled FFmpeg build.
* If required encoder is unavailable, fail with explicit error or expose capability so Flutter can disable the combination.
* Do not silently export video-only when audible audio layers exist and audio export was requested.

Flutter export UI/controller should understand:

* composition has audible audio layers;
* selected export format supports audio or not;
* audio export can be included/excluded if the product wants that control;
* native failure reasons for missing sources and unsupported encoders.

Acceptance:

* video-only compositions still export correctly;
* compositions with audible audio layers export muxed audio+video;
* output duration matches composition duration;
* export uses shared audio model/mixer/decode path;
* export fails loudly instead of hiding missing or unsupported audio.

---

## V1 Acceptance Checklist

V1 is complete when:

1. One miniaudio device initializes and outputs f32 stereo 48 kHz.
2. Audio callback never blocks on FFmpeg/render/UI.
3. Silence and debug sine tone work.
4. Synthetic multi-layer mixing validates gain, pan, mute, and solo.
5. Audio file import works through existing import UX.
6. Video import exposes audio-capable placement.
7. FFmpeg decode and libswresample normalization produce cached PCM ahead of playback.
8. Project has `LayerKind::Audio` end-to-end.
9. Audio layers save/load.
10. Imported audio sources can be placed on the active composition.
11. Multiple audio layers play together.
12. Gain, pan, mute, and solo work.
13. Gain and pan are animatable through existing keyframe/property plumbing.
14. Audio layer properties appear in the right properties window.
15. Audio layers appear in the timeline with basic range/move editing.
16. Seeking works.
17. Existing native preview playback timing retargets to audio-master clock while audible audio preview is active.
18. Slow render skips visual frames instead of delaying audio.
19. Severe drift fades/stops audio preview.
20. Existing `MediaExportSession` exports muxed audio+video for compositions with audible audio layers.
21. Video-only compositions still export correctly.
22. Export fails early with explicit errors for missing audio sources, decode failure, unsupported audio encoders, mux write failure, or trailer failure.

---

## Deferred After V1

* More advanced cache eviction/streaming policy for very large sources.
* Waveform generation and cached waveform LODs.
* Multiple clips per audio layer.
* Clip-level gain/pan/mute.
* Source replacement revisions.
* Audio effects stack.
* Time-stretch and pitch-preserving stretch.
* Precise output-latency compensation.
* Additional playback diagnostics beyond `underrun_count`.

---

## Recommended Order

1. Native preview core: device, clock, immutable `AudioLayerMixItem` list, synthetic mixer.
2. Import/probe audio metadata and capabilities.
3. FFmpeg decode plus f32 stereo 48 kHz PCM cache.
4. Audio layer kind, serialization, summaries, placement API.
5. Build real `AudioLayerMixItem` lists from project audio layers.
6. Right-panel properties and keyframed gain/pan.
7. Timeline row/range integration.
8. Render/playhead sync to audio clock.
9. Severe drift fade/stop policy.
10. Muxed audio+video export in existing `MediaExportSession`.
