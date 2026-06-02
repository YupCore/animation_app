# FFmpeg Media Import Implementation Plan

Status: planned

Tracker: `docs/media_import_ffmpeg_tracker.md`

## Purpose

Implement real project media import through the existing FFmpeg dependency:
static images, numbered image sequences, folder image sequences, and video.

Target outcome:

- one real `MediaLayer` layer kind with source subtype metadata
- imported media referenced through `AssetResolver`
- hardware-accelerated FFmpeg video decode where available
- media layers render through the native compositor at the current timeline frame
- media layers are immutable for paint edits, but sampleable through composition
  prefix rendering for smudge/blur/source tools
- first real effect and effect keyframing stress the frame cache under animated
  layer output

## Locked Decisions

1. Add one `MediaLayer`, not separate image/video layer render paths.
2. Reference original media files for now. Do not copy media into the project by
   default.
3. Runtime frame/effect cache budget starts at 1 GB for PC builds.
4. Image sequence import supports both:
   - selecting one numbered frame and auto-detecting sibling frames
   - selecting a folder and grouping numbered image families
5. First decode path prioritizes FFmpeg hardware decode, then transfers to CPU
   RGBA for current OpenGL upload. Zero-copy GPU interop is later work.

## Current Findings

Useful existing seams:

- `EngineCore/vendor/ffmpeg-win64-lgpl/` is already linked and used by
  `io/media_decoder`.
- FFmpeg headers include Windows hardware contexts such as `d3d11va`,
  `d3d12va`, `dxva2`, `qsv`, and `cuda`.
- `LayerKind` already reserves image/video values, but native C ABI currently
  exposes only raster and composition kinds.
- `LayerContent` currently stores raster and composition content only.
- `EffectStack` exists on `Layer`; current concrete effect path is
  `kColorMultiply`.
- `FrameCacheKey` already carries `quality_tier`, layer revisions, effect
  revision, output size, and frame index.
- Current `FrameCache` is entry-count and per-entry-megapixel limited, not
  byte-budgeted.
- `CompositionRenderer` currently renders raster and composition layers only.
- `LayerPostProcessor` already has mask/effect/adjustment stages and caches
  post-effect output when a cache key is supplied.
- `RightFxPanel` is still a scaffold.
- Timeline already has transform/keyframe concepts and a graph editor direction;
  media effect parameters must join that model instead of living only in the FX
  panel.

Important read:

- the core compositor shape is good enough to extend
- the existing frame cache is close, but current whole-composition preview cache
  behavior conflicts with the media policy
- decode and render runtime state must stay outside `ProjectDocument`
- `AssetResolver` must be the central path resolver for every durable media
  reference

## Hard Rules

1. Do not add a generic command bus or plugin-like media framework.
2. Do not let Flutter widgets call platform channels directly.
3. Do not store decoded media frames in project files.
4. Do not create persistent RAM/VRAM cache entries merely because imported media
   exists.
5. Do not make media layers paint-editable in this implementation.
6. Do not duplicate composition width/height/fps/duration outside composition
   settings.
7. Do not silently invent missing image sequence frames.
8. Do not build zero-copy D3D/OpenGL interop in this plan.
9. Do not hide FFmpeg hardware fallback. Log selected hwaccel and fallback
   reason in debug builds.
10. Do not let effect keyframing become separate from the timeline graph editor
    model.

## Target Boundary

Use this mental model:

```text
Flutter chooses what user imports and edits.
Windows host validates transport.
EngineCore owns media metadata, decode, upload, render, cache, and save/load.
```

Native render path:

```text
ProjectDocument Layer(Media)
  -> MediaLayerRenderer
  -> MediaSourceResolver
  -> AssetResolver
  -> MediaDecodeSession / ImageSequenceSource
  -> MediaFrameUploadCache
  -> LayerPostProcessor
  -> CompositionCompositor
```

Bridge path:

```text
Flutter UI/controller
  -> EngineService typed method
  -> MethodChannel lifecycle method
  -> windows/runner/engine_plugin.cpp parser
  -> EngineCore C ABI params
  -> EngineInstance / RendererProjectSession
  -> ProjectDocument + runtime resolver
```

## Durable Model

Add one media layer kind.

Suggested native enum direction:

```cpp
enum class LayerKind : std::uint8_t {
  Raster = 0u,
  Media = 1u,
  Text = 3u,
  Shape = 4u,
  Adjustment = 5u,
  Audio = 6u,
  Composition = 7u,
};
```

Exact numeric reuse can be adjusted, but Dart/native/C ABI must match. Early
development policy allows replacing stale image/video placeholders with one
real media kind.

Suggested media content:

```cpp
enum class MediaSourceType : std::uint8_t {
  StaticImage = 0u,
  ImageSequence = 1u,
  Video = 2u,
};

enum class MediaAlphaMode : std::uint8_t {
  Opaque = 0u,
  Straight = 1u,
  Premultiplied = 2u,
};

enum class MediaTimingMode : std::uint8_t {
  PreserveSourceTiming = 0u,
  UseCompositionFps = 1u,
  InterpretAsFps = 2u,
  StretchToLayerRange = 3u,
};

struct MediaLayerContent {
  MediaSourceType source_type;
  std::string primary_uri;
  std::string sequence_pattern;
  std::vector<std::string> sequence_entries;
  std::uint32_t stream_index;
  std::uint32_t width;
  std::uint32_t height;
  std::uint32_t source_fps_num;
  std::uint32_t source_fps_den;
  std::uint32_t interpret_fps_num;
  std::uint32_t interpret_fps_den;
  std::uint32_t duration_frames;
  std::int64_t source_in_frame;
  std::int64_t source_out_frame_exclusive;
  double source_in_seconds;
  double source_out_seconds;
  float playback_rate;
  MediaTimingMode timing_mode;
  std::uint64_t source_revision;
  MediaAlphaMode alpha_mode;
};
```

Durable state stores references and probe metadata. Runtime decoder handles,
AVFrames, GL textures, and cache buffers are not serialized.

## Media Timing And FPS Mismatch

Composition FPS is timeline truth. Media FPS is source timing metadata.

Default timing modes:

- Video defaults to real-time preservation. The renderer maps composition frame
  time to media timestamp.
- Image sequences default to active composition FPS because many sequences are
  frame-authored rather than real-time video.
- Static images have no source FPS. Their layer duration defaults to the current
  composition duration or the user-specified layer range.

Timing mode uses `MediaTimingMode` from the media layer model above.

Mapping for video and source-timed media:

```text
composition_seconds =
  (composition_frame - layer.frame_range.start_frame) / composition_fps

media_seconds =
  source_in_seconds + composition_seconds * playback_rate

source_frame =
  media_seconds * source_fps
```

Mapping for frame-interpreted sequences:

```text
layer_frame = composition_frame - layer.frame_range.start_frame
source_frame = source_in_frame + layer_frame * playback_rate
```

First implementation sampling policy:

- use nearest/hold frame
- no optical flow
- no frame blending unless a later explicit interpolation mode is added

Import UI defaults:

- video: `Preserve source timing`
- image sequence: `Use composition FPS`
- optional advanced choices: `Use source FPS`, `Interpret as custom FPS`,
  `Stretch to layer range`

Cache keys must include:

- timing mode
- source FPS
- interpreted FPS
- playback rate
- source in/out frame/time

Changing any of those fields changes which source frame appears at a composition
frame and must invalidate source/effect cache keys.

## Single Image Vs Sequence/Video Duration

Static image media behaves like a holdable still layer on the timeline.

Rules for `MediaSourceType::StaticImage`:

- The source has one frame.
- Extending the layer out point keeps showing the same image.
- Shrinking the layer changes only the visible layer range.
- Moving the in/out handles never consumes source time because no source time
  exists.
- Default layer duration can be the active composition duration, current work
  area, or user-selected duration.

Sequences and videos behave like time-based source media.

Rules for `MediaSourceType::ImageSequence` and `MediaSourceType::Video`:

- Default layer duration is derived from source duration after timing mode and
  interpreted FPS are applied.
- Trimming the start handle cuts the source in point.
- Trimming the end handle cuts the source out point.
- Moving the whole layer in time preserves source in/out.
- Extending past available source duration is not a still hold by default.
  First pass should clamp or reject the trim unless a future explicit
  pre/post-hold or loop policy is added.
- Stretching source media to a different duration is a retime operation, not a
  normal trim. Use `MediaTimingMode::StretchToLayerRange` or an explicit retime
  command for that behavior.

This distinction must be visible in timeline behavior. Static image media can
feel like paint-layer exposure duration. Sequence/video media should feel like
cutting a clip.

## Cache Policy

Principle:

- imported media is a source, not a cache entitlement
- persistent cache is for expensive or dirty output, especially effects
- plain media under unchanged paint layers should render and be discarded

Runtime cache tiers:

- `TransientMediaFrame`: short-lived decode/upload working set, not durable
- `PostEffectLayer`: baked layer output after effects
- `CompositionExport`: export-only frame cache
- `DiskPostEffect`: raw RGBA disk cache for expensive baked layer frames

Required changes:

- change cache budgeting from entry-count-first to byte-budget-aware
- default PC budget: 1 GB
- keep per-entry megapixel guard as secondary safety
- include `quality_tier`, output size, source revision, content revision, effect
  revision, timing fields, and current frame in keys
- disable or strictly gate current whole-composition preview cache for normal
  viewport playback

Do not remove useful cache tests; update them around byte budgets and tier
policy.

Disk cache format:

```text
magic = AAPP_RGBA_CACHE
version = 1
width
height
row_bytes
pixel_format = rgba8
color_space
cache_key_hash
source_revision
effect_revision
payload_bytes
payload = raw RGBA8 top-to-bottom rows
```

Disk cache root must be resolved through `AssetResolver`; raw media references
also resolve through `AssetResolver`.

## Phase 0: Baseline And Guardrails

Goal:

- lock current behavior and prevent cache/media work from drifting into a large
  renderer rewrite

Read before implementation:

- `docs/flutter_guidance.md`
- `docs/native_core.md`
- `docs/cpp_flutter_bridge.md`
- `EngineCore/include/project/layer.h`
- `EngineCore/include/rendering/composition/frame_cache.h`
- `EngineCore/src/rendering/composition/composition_renderer.cpp`
- `EngineCore/include/assets/asset_resolver.h`
- `EngineCore/include/io/media_decoder.h`
- `lib/shared/engine/engine_service.dart`
- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/right_panel/presentation/right_fx_panel.dart`

Exit criteria:

- tracker has phase owner/status updates
- current tests still pass before work starts, or known failures are recorded
- implementation branch has no unrelated refactors

## Phase 1: Frame Cache Policy And Byte Budget

Goal:

- make cache policy safe for 60 fps raw RGBA media and animated effects

Scope:

- `EngineCore/include/rendering/composition/frame_cache.h`
- `EngineCore/src/rendering/composition/frame_cache.cpp`
- `EngineCore/tests/frame_cache_test.cpp`
- `EngineCore/src/rendering/composition/composition_renderer.cpp`
- `EngineCore/src/rendering/composition/layer_post_processor.cpp`

Add or change:

- byte accounting per entry: `width * height * 4`
- `FrameCacheConfig::max_bytes`
- stats for current bytes, peak bytes, byte evictions
- tier-aware admission policy
- preview-composition cache gate for normal viewport

Suggested policy:

```text
PostEffectLayer: admit if byte budget allows
CompositionExport: admit if export job asks for it
CompositionPreview: disabled by default for interactive media path
LayerSource: transient only unless explicitly needed by source tools
```

Tests:

- 1 GB budget admits expected RGBA targets
- over-budget write chooses LRU eviction
- over-budget single frame refuses cache instead of evicting everything
- `PostEffectLayer` cache survives revisiting same frame/key
- `CompositionPreview` does not store during normal render path when gate is off

Exit criteria:

- media under paint layers cannot fill cache with whole-composition preview
  frames
- cache stats show byte accounting in debug/test access

## Phase 2: Asset Resolver Media Roots

Goal:

- make all durable media paths and media caches resolve through
  `AssetResolver`

Scope:

- `EngineCore/include/assets/asset_resolver.h`
- `EngineCore/src/assets/asset_resolver.cpp`
- `EngineCore/include/assets/asset_uri.h`
- native tests for resolver behavior

Add:

- media cache root under app support area
- disk frame cache root under app support area
- helper for disposable cache path creation
- source file revision helper using at least size + modified time; hash can be
  added where needed for stronger validation

Rules:

- `file://` media URI resolves to original file path
- project save stores URI, not absolute internal cache path for disposable cache
- cache roots must not reuse `brush_cache/`

Exit criteria:

- media file references resolve through `AssetResolver`
- disk frame cache path is available without hard-coded user folders
- existing brush cache behavior still works

## Phase 3: Media Layer Document Model

Goal:

- add durable `MediaLayer` state and summaries without runtime decode objects

Scope:

- `EngineCore/include/project/layer.h`
- `EngineCore/src/project/project_document.cpp`
- `EngineCore/include/project/project_document.h`
- `EngineCore/src/project/renderer_project_session_project.cpp`
- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine/engine_api_validation.cpp`
- `EngineCore/src/engine_api.cpp`
- `lib/shared/engine/engine_layer_snapshot.dart`

Add:

- `LayerKind::Media`
- `MediaLayerContent`
- `media_content(layer)` helpers
- serialization of media content
- C ABI layer kind value
- layer summary fields needed by UI:
  - media source type
  - width/height
  - duration
  - fps
  - missing/resolved flag if cheap

Do not add:

- decoder session in document
- raw frame bytes in document
- separate `ImageLayerContent` and `VideoLayerContent`

Tests:

- media layer saves/loads metadata
- media layer appears in layer summaries
- stale image/video kind values cannot sneak through Dart/native mismatch

Exit criteria:

- new media layer can exist in project snapshots
- save/load preserves media references and metadata

## Phase 4: FFmpeg Probe And Image Sequence Detection

Goal:

- reliably classify static images, image sequences, and videos before adding
  timeline layers

Scope:

- `EngineCore/include/io/media_decoder.h`
- `EngineCore/src/io/media_decoder.cpp`
- new focused files if needed:
  - `EngineCore/include/io/media_probe.h`
  - `EngineCore/src/io/media_probe.cpp`
  - `EngineCore/include/io/image_sequence_source.h`
  - `EngineCore/src/io/image_sequence_source.cpp`
- `EngineCore/tests/media_decoder_test.cpp`
- new sequence tests

Add:

- `MediaProbeResult`
- file probe through FFmpeg stream metadata
- first-numbered-frame sequence auto-detect
- folder sequence grouping
- supported image extension list guided by FFmpeg path, not hard-coded PNG only
- source FPS and duration extraction for video
- interpreted FPS defaulting for image sequences

Sequence detection rules:

- detect the last numeric run in the filename first
- preserve padding width for pattern display
- group siblings by prefix/suffix/extension
- sort by numeric index, not lexicographic string
- reject gaps for first pass unless a gap policy is explicitly added

Exit criteria:

- static images probe as static images
- numbered frame selection builds sequence metadata
- folder import finds numbered sequence families
- video imports preserve real-time source timing by default
- image sequence imports default to active composition FPS
- corrupt/missing/unsupported media returns clear failure

## Phase 5: FFmpeg Video Decode Session With HW Fallback

Goal:

- decode requested video frames to RGBA8 with hardware decode preference

Scope:

- FFmpeg wrapper code from Phase 4
- `EngineCore/tests/media_decoder_test.cpp`
- possible integration test assets under a small test fixture folder

Add:

- `MediaDecodeSession`
- seek by media frame/time
- decode-forward from keyframe
- transient frame reuse for nearby scrubbing
- hardware selection:
  1. `d3d11va`
  2. `d3d12va` if stable with current build
  3. `dxva2`
  4. `qsv`
  5. `cuda`
  6. software fallback

Implementation details:

- use `av_hwdevice_ctx_create`
- use `AVCodecContext::get_format`
- if frame is hardware-backed, call `av_hwframe_transfer_data`
- convert final decoded frame to RGBA8 through swscale
- include alpha when FFmpeg gives meaningful alpha; otherwise output opaque alpha

Logging:

- codec name
- selected stream
- selected hwaccel or software fallback
- fallback reason
- resolution
- frame decode timing in debug mode

Exit criteria:

- decode static image, sequence frame, and video frame into `ImageRgba8` or
  equivalent media frame payload
- HW fallback does not fail import when device init fails
- software fallback remains deterministic in tests

## Phase 6: Media Runtime Resolver And GL Upload

Goal:

- keep decoder sessions and GL uploads outside project state

Scope:

- new native files:
  - `EngineCore/include/rendering/media/media_source_resolver.h`
  - `EngineCore/src/rendering/media/media_source_resolver.cpp`
  - `EngineCore/include/rendering/media/media_frame_upload_cache.h`
  - `EngineCore/src/rendering/media/media_frame_upload_cache.cpp`
- `EngineCore/CMakeLists.txt` if explicit source additions are needed

Responsibilities:

- resolve `MediaLayerContent` URI through `AssetResolver`
- keep decode sessions keyed by source URI/revision/stream
- map composition frame to media source frame/time
- upload RGBA8 into GL texture/FBO
- keep only transient frame/upload working set

Frame mapping:

```text
video/source-timed:
  media_seconds = source_in_seconds
    + ((composition_frame - layer_start) / composition_fps) * playback_rate

frame-interpreted sequence:
  media_frame = source_in_frame
    + (composition_frame - layer_start) * playback_rate
```

Quality tier:

- include quality tier in upload/cache keys
- first pass can always upload full source resolution and let layer compositor
  scale; proxy/fractional render comes later

Exit criteria:

- media runtime can produce a valid GL source framebuffer for one timeline frame
- mismatched project/media FPS maps by the timing mode above
- missing source returns a structured missing-media result
- runtime shutdown releases FFmpeg and GL resources

## Phase 7: Media Layer Renderer Integration

Goal:

- render media layers through the existing compositor and post-processor

Scope:

- new native files:
  - `EngineCore/include/rendering/media/media_layer_renderer.h`
  - `EngineCore/src/rendering/media/media_layer_renderer.cpp`
- `EngineCore/include/rendering/composition/composition_renderer.h`
- `EngineCore/src/rendering/composition/composition_renderer.cpp`
- `EngineCore/include/rendering/layer_render_output.h` if needed
- render tests

Add:

- `MediaLayerRenderer::renderLayer`
- media composite state builder parallel to raster/composition paths
- `is_renderable_layer` support for media
- render plan nodes with `LayerKind::Media`
- `LayerPostProcessor` request support for media sources

Rules:

- media source dimensions define source rect
- layer transform/opacity/frame range work like other layers
- media layers are skipped when not resolved or outside frame range
- decode failures do not poison frame cache

Exit criteria:

- static image layer composites
- video layer displays correct requested frame
- sequence layer displays correct sequence frame
- effects can run on media source output

## Phase 8: Disk Post-Effect Cache

Goal:

- make expensive baked frames durable enough for cache stress and later export

Scope:

- new native files:
  - `EngineCore/include/rendering/composition/disk_frame_cache.h`
  - `EngineCore/src/rendering/composition/disk_frame_cache.cpp`
- `LayerPostProcessor`
- `FrameCache`
- tests

Add:

- raw RGBA read/write
- versioned header
- LRU cleanup by byte budget
- cache key hash file naming
- invalidation by source/effect/content revision

Rules:

- disk cache is disposable
- project files do not depend on disk cache existing
- failed cache read falls back to render
- failed cache write logs but does not fail render

Exit criteria:

- `PostEffectLayer` can load from disk after runtime cache miss
- source/effect revision changes avoid stale disk frames
- raw cache size cannot exceed configured budget after cleanup

## Phase 9: Real Blur Effect

Goal:

- add one meaningful effect that exercises GPU passes and cache invalidation

Scope:

- `EngineCore/include/project/effect.h`
- `EngineCore/include/rendering/passes/effect_pass.h`
- `EngineCore/src/rendering/passes/effect_pass.cpp`
- shader assets under `EngineCore/assets/shaders/` if current pass uses assets
- `LayerPostProcessor`
- effect tests

Add:

- `EffectType::kFastBlur`
- parameters:
  - `radiusX`
  - `radiusY`
  - `repeatEdgePixels`
  - optional `blendOpacity`
- two-pass separable blur
- ping-pong FBO use through existing effect output/scratch targets

Cache requirement:

- blur output stores in `PostEffectLayer`
- changing blur params changes effect revision/key
- revisiting an already rendered frame with same animated/evaluated params hits
  cache

Exit criteria:

- visible blur effect works on raster and media layers
- cache hit/miss behavior is testable and logged in debug/test path

## Phase 10: Effect Parameter Keyframes

Goal:

- make effect animation a first-class timeline/graph-editor concept

Scope:

- `EngineCore/include/project/layer.h`
- animation evaluation helpers
- `EffectStack`
- bridge summaries for effect parameters
- timeline/graph editor model files

Use existing address model:

```text
PropertyDomain::LayerEffectParameter
slot_index = effect index
component_index = parameter index
```

Add:

- evaluate effect parameter at current `FrameTime`
- build effective `Effect` list per frame before cache key creation
- keyframe CRUD bridge operations if existing animation commands cannot express
  effect params cleanly
- effect parameter summaries for UI

Rules:

- effect stack order changes must preserve or intentionally remap animation
  channels
- disabled effects can keep keyframes
- evaluated effect params, not default params, participate in cache keys

Exit criteria:

- blur radius can be keyframed
- cache changes per animated frame and hits when revisiting same frame
- graph editor can discover effect parameter channels

## Phase 11: Bridge Import And Effect Operations

Goal:

- expose explicit operations without turning bridge into a generic command bus

Scope:

- `lib/shared/engine/engine_service.dart`
- `windows/runner/engine_plugin.cpp`
- `windows/runner/engine_plugin.h`
- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/engine/engine_instance.h`
- `EngineCore/src/engine/engine_instance.cpp`
- `EngineCore/include/project/renderer_project_session.h`
- `EngineCore/src/project/renderer_project_session_project.cpp`

Add typed operations:

```text
importMediaFile
importMediaFolder
createMediaLayer
addLayerEffect
updateLayerEffect
removeLayerEffect
setLayerEffectEnabled
setLayerEffectKeyframe / removeLayerEffectKeyframe if needed
```

C ABI structs:

- versioned import file params
- versioned import folder params
- versioned media layer create params
- versioned effect edit params
- optional media/effect summary structs

Rules:

- no STL across ABI
- no exceptions across ABI
- Windows host validates method-channel argument shape
- EngineCore validates path resolution and media probe success
- Flutter updates project state only after native success

Exit criteria:

- mocked Flutter bridge and native bridge tests cover bad args and success
- imported media returns an asset/media ID or enough metadata to create layer
- create media layer returns layer ID and refreshed snapshot path remains stable

## Phase 12: Flutter Media Panel And Import UX

Goal:

- make import usable without bloating editor state

Scope:

- `lib/features/right_panel/application/media_panel_controller.dart`
- `lib/features/right_panel/presentation/right_media_panel.dart`
- `lib/shared/engine/engine_service.dart`
- tests under `test/features/right_panel/presentation/`

Add:

- import file action
- import folder action
- media asset rows for static image, sequence, video
- missing-media state
- drag media asset into timeline/viewport to create media layer

State rules:

- import progress/errors are shared editor state
- hover, row expansion, local sort/filter drafts stay local
- no broad media panel rebuilds on row hover

Exit criteria:

- widget tests for file/folder import commands
- media rows render from project snapshot/summaries
- drag-to-create media layer calls timeline/controller path

## Phase 13: Timeline Media Rows And Effect Stack Rows

Goal:

- make media and effect animation natural in the timeline

Scope:

- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`
- timeline graph editor files
- timeline tests

Media rows:

- `Media` kind label
- static image duration behaves like a holdable still; extending/shrinking the
  layer changes visible duration only
- sequence/video duration defaults to source duration after timing interpretation
- sequence/video trim handles cut source in/out, not retime the clip
- moving a sequence/video layer preserves source in/out
- no cel exposure controls for media layers
- layer frame range trim remains supported with the source-type rules above

Effect rows:

```text
Layer
  Effects
    Fast Blur
      Radius X
      Radius Y
      Repeat Edge Pixels
  Transform
    Position
    Scale
    Rotation
    Anchor
    Opacity
```

Rules:

- `Effects` block appears before `Transform`
- effect row order matches native stack order and FX panel order
- parameter rows use same watch/keyframe affordance as transform rows
- graph editor discovers effect parameter channels through the same channel
  addressing model
- local disclosure state should not dirty entire timeline chrome

Exit criteria:

- keyframed blur params show in timeline
- graph editor can target blur channels
- timeline tests cover effect disclosure before transform

## Phase 14: Right FX Panel

Goal:

- replace scaffold with dense AE-style effect stack editing

Scope:

- `lib/features/right_panel/presentation/right_fx_panel.dart`
- new right panel effect widgets/controllers as needed
- `lib/features/right_panel/application/`
- tests under `test/features/right_panel/presentation/`

UI structure:

- selected layer effect stack
- effect row:
  - enable checkbox
  - disclosure arrow
  - effect name
  - reset action
- parameter row:
  - watch/keyframe icon
  - label
  - value field/slider/toggle
  - optional reset

Riverpod/rebuild rules:

- panel shell does not watch whole editor state
- leaf widgets select exact values
- slider/text drafts stay local until commit
- checkbox and keyframe actions commit immediately

Exit criteria:

- add/remove/update blur effect from FX panel
- keyframe blur params from FX panel
- rebuild regression test prevents row hover/slider draft from rebuilding whole
  right panel

## Phase 15: Source Tool Sampling

Goal:

- prove immutable media layers still participate in paint source sampling

Scope:

- `CompositionRenderer::renderCompositionPrefixToTarget`
- source tool paths for smudge/blur/clone-style tools
- native/Flutter integration tests as available

Expected behavior:

- active paint layer can sample composited media below it
- media layer itself rejects paint edits
- source sampling uses existing composition prefix rendering, not a special
  media brush path

Exit criteria:

- source sample sees media below active paint layer
- pointer painting against active media layer does nothing or is rejected clearly
- source sampling remains correct with transformed media layer

## Phase 16: End-To-End Hardening

Goal:

- make the feature reliable enough to become the base for export/proxy work

Manual pass:

- import static PNG/JPEG/TIFF if supported by FFmpeg build
- import numbered sequence by selecting one frame
- import folder sequence
- import video
- scrub timeline
- playback short video
- add media layer under paint layer
- sample/smudge from media below paint layer
- add blur effect
- keyframe blur radius
- revisit frames and inspect cache hit behavior
- save/load project
- move/delete source file and verify missing-media state

Performance checks:

- cache stays under 1 GB
- transient frame working set remains bounded
- debug logs show HW decode or fallback reason
- no broad Flutter panel rebuilds from row hover or slider draft

Exit criteria:

- media import survives save/load
- keyframed blur animates and caches correctly
- missing media is visible and non-crashing
- tracker marks all phase acceptance checks complete

## Future Follow-Up: Proxy And Fractional Resolution

Proxy cache and half/third/quarter rendering should follow this plan.

This plan already prepares for it by requiring:

- `quality_tier` in cache keys
- source revisions in media/effect caches
- byte-budgeted caches
- separate transient source frames from baked post-effect frames

Do not implement proxies in this plan.

## Testing Commands

Native configure/build/tests on Windows:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests"
```

Flutter:

```bash
flutter analyze
flutter test
```

Regenerate Riverpod code when providers change:

```bash
dart run build_runner build --delete-conflicting-outputs
```

## Risks

- `glReadPixels` and CPU RGBA upload/readback can become bandwidth-bound. Accept
  for first media layer; optimize later with async PBO/proxy/zero-copy work.
- Hardware decode device init can vary by machine. Software fallback must remain
  robust.
- Exact random-access video frame seeking can be slow. Decode-forward windows
  are expected for scrubbing.
- Raw RGBA disk cache can grow fast. Enforce byte budget before and after writes.
- Effect stack reordering can make animation channel mapping tricky. First pass
  can restrict reorder behavior or remap deliberately.
