# FFmpeg Media Import Tracker

Plan: `docs/media_import_ffmpeg_plan.md`

Status values:

- `Todo`: not started
- `Doing`: active work
- `Blocked`: cannot continue without decision or external fix
- `Done`: implemented and acceptance checks passed

Update rule:

- Update this tracker after each implementation phase.
- Keep the plan document stable unless scope or decisions change.
- Add short notes with concrete files/tests when a phase moves to `Done` or
  `Blocked`.

## Tracker

| Phase | Status | Area | Deliverable | Acceptance | Notes |
|---:|---|---|---|---|---|
| 1 | Done | Native cache | Byte-budgeted frame cache and gated preview cache | Media under paint layers cannot create persistent composition-frame cache entries | `FrameCache` now enforces byte budgets and default preview/layer-source gate; verification rerun passed on native cache/render checks |
| 2 | Done | Native assets | Media/cache roots through `AssetResolver` | Media references and disk cache paths resolve through `AssetResolver` | `AssetResolver` now exposes `getMediaCacheRoot()`, `getDiskFrameCacheRoot()`, `makeDisposableCachePath`, and `AssetFileRevision sourceFileRevision(...)`; new roots are distinct from `brush_cache/`; `file://` media URIs still resolve to original paths; 26 new resolver tests pass in both `engine_core_tests` and `engine_gl_tests`; full ctest preset (698 tests) green |
| 3 | Done | Native model | `LayerKind::Media` and `MediaLayerContent` | Save/load and summaries preserve media metadata | Native layer model now serializes `MediaLayerContent`, C ABI layer summaries expose media metadata/resolution flags, and Dart snapshots reject stale legacy kind `2`; targeted native + Dart checks passed |
| 4 | Done | Native FFmpeg | Probe and image sequence detection | Static image, first-frame sequence, folder sequence, FPS default, corrupt/missing tests pass | `MediaProbeResult` (StaticImage / ImageSequence / Video) populated from FFmpeg `avformat_find_stream_info` + `av_find_best_stream`; new `image_sequence_source.{h,cpp}` + `media_probe.{h,cpp}` provide numeric-run detection, prefix/suffix/extension grouping, numeric-index sorting, FFmpeg `%0nd` pattern materialisation, and a folder-level scanner that rejects gap families instead of truncating them; supported image extensions now mirror the pinned FFmpeg 8.1.1 `ff_img_tags` list from `libavformat/img2.c`; native tests cover static images, sequences, real video probe classification, gap rejection, corrupt + missing input, and the extension helper; full ctest preset is 751/751 green; `flutter test` is 494/494 green |
| 5 | Done | Native FFmpeg | Video decode session with HW preference/fallback | Debug/test path reports selected hwaccel or software fallback | `MediaDecodeSession` now reports backend/fallback info, prefers Windows hwaccels before software, and decodes video frames to RGBA8; targeted native checks plus real H.264 smoke confirmed `d3d11va` stays active on this machine |
| 6 | Done | Native runtime | Media source resolver and GL upload cache | One timeline frame can produce valid media source framebuffer with correct mismatched-FPS timing | `MediaSourceResolver` now maps composition time into static image / sequence / video requests, reports structured missing/decode statuses, and uses a transient GL upload cache for per-frame media FBOs; targeted core + GL resolver checks passed |
| 7 | Done | Native render | Media layer renderer in compositor | Static image, sequence, and video frames composite in scene | New `MediaLayerRenderer` routes `LayerKind::Media` through `CompositionRenderer`, skips unresolved/decode-failed layers without aborting the composition render, and keeps effect/post-process support on media outputs; focused GL compositor coverage added for still, sequence, video, effect, and missing-source cases |
| 8 | Done | Native cache | Raw RGBA disk post-effect cache | Versioned cache read/write works and stale revisions miss | New `DiskFrameCache` persists disposable `PostEffectLayer` RGBA files under `AssetResolver` frame-cache root, reloads them through `LayerPostProcessor` after RAM-cache misses, and trims LRU files by byte budget; targeted GL verification passed |
| 9 | Done | Native effect | Real fast/gaussian blur effect | Blur works on raster/media layers and stores `PostEffectLayer` cache | Added `EffectType::kFastBlur`, separable blur shader/pass wiring, media+raster coverage, and disk-cache reload checks; targeted GL suites green |
| 10 | Done | Native keyframes | Effect parameter keyframe evaluation | Animated blur params change cache key per frame and hit when revisiting | Effect parameter channels now evaluate per frame in the compositor/cache path, timeline snapshots expose `LayerEffectParameter` groups/channels, and Dart timeline graph discovery can see effect channels; targeted native + Dart checks passed |
| 11 | Done | Bridge | Typed import/media/effect operations | Bad args fail clearly; success returns IDs/snapshots | Added typed lifecycle wrappers for media import/layer/effect ops in `engine_service.dart`, completed host/C ABI/native session plumbing, and covered both mocked Flutter bridge payloads and native C ABI success/error paths; targeted Flutter + native bridge checks passed |
| 12 | Done | Flutter media | Import file/folder UX and media panel rows | Widget tests cover import actions, media rows, and errors | Media import controller now owns guarded file/folder import, imported media rows, missing-media rows, breadcrumb/error state, and media drag-to-create via the timeline drop target; Flutter widget + hotkey regressions rerun green |
| 13 | Done | Flutter timeline | Media rows, source-type trim behavior, and Effects block before Transform | Static images extend as holds; sequence/video trims cut source in/out; graph editor can keyframe blur params | Timeline virtualization now surfaces effect-stack section rows before Transform, effect parameter rows are component-addressed for graph/dope-sheet selection, and non-raster timeline bars support body-drag clip moves; targeted Flutter analyze + timeline suites passed |
| 14 | Todo | Flutter FX | AE-style FX panel with watch/keyframe controls | Effect rows edit/keyframe blur params without broad panel rebuild churn |  |
| 15 | Done | Sampling | Source tools sample media through composition prefix | Smudge/blur/source sampling sees media below active paint layer | `is_paintable_layer` helper added to `project/layer.h`; `RendererBrushInput::routePointerToActiveRasterLayer` now silently accepts pointer on non-paintable active layers; new `media_layer_renderer_gl_test.cpp` prefix tests cover static and transformed media in `renderCompositionPrefixToTarget`; new `media_source_sampling_gl_test.cpp` covers smudge underlay sampling, silent pointer rejection, and no runtime allocation for active media layer; full native preset 803/803 green; flutter 516/516 green |
| 16 | Todo | E2E | Manual import/playback/scrub/save-load hardening | Mismatched-FPS video/sequence imports, scrubs, composites, keyframed blur animates, cache stays bounded |  |

## Phase Notes

### Phase 1

Done.

Files:

- `EngineCore/include/rendering/composition/frame_cache.h`
- `EngineCore/src/rendering/composition/frame_cache.cpp`
- `EngineCore/src/rendering/composition/composition_renderer.cpp`
- `EngineCore/tests/frame_cache_test.cpp`
- `EngineCore/tests/gl_integration_test.cpp`

Checks:

- `cmake --fresh --preset x64-debug-tests -S EngineCore`
- `cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests`
- `ctest --preset x64-debug-tests -R FrameCacheGlFixture --output-on-failure`
- `ctest --preset x64-debug-tests -R WglOpenGLFixture.CompositionRendererCacheHitReusesUnchangedFrame --output-on-failure`
- `ctest --preset x64-debug-tests -R WglOpenGLFixture.CachedCompositionOutputStillPresentsAndReadsBack --output-on-failure`
- `ctest --preset x64-debug-tests -R WglOpenGLFixture.DefaultInteractiveCacheConfigSkipsCompositionPreviewStorage --output-on-failure`
- `ctest --preset x64-debug-tests -R WglOpenGLFixture.EffectEditInvalidatesFrameCacheRenderKey --output-on-failure`
- `ctest --preset x64-debug-tests -R WglOpenGLFixture.TwoEffectChainSecondEffectChangeMissesCacheAndStableRerenderHits --output-on-failure`

Notes:

- Default cache policy now starts at 1 GB, persists `PostEffectLayer`, and refuses `CompositionPreview` / `LayerSource` storage unless explicitly enabled.
- Frame cache stats now expose live bytes, peak bytes, and bytes evicted under LRU pressure.
- Interactive composition renders now fall back to uncached whole-frame rendering when preview caching is gated off, while explicit tests still opt into preview caching where needed.
- Verification rerun confirmed the listed `ctest` checks still pass after build in the Windows MSVC preset environment.

### Phase 2

Done.

Files:

- `EngineCore/include/assets/asset_resolver.h`
- `EngineCore/src/assets/asset_resolver.cpp`
- `EngineCore/tests/asset_resolver_test.cpp`
- `EngineCore/tests/CMakeLists.txt`

Checks:

- `cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests`
- `ctest --preset x64-debug-tests -R AssetResolverTest --output-on-failure`
- `ctest --preset x64-debug-tests -R AssetURI --output-on-failure`
- `ctest --preset x64-debug-tests -R UtilitiesTest --output-on-failure`
- `ctest --preset x64-debug-tests -R BrushPreset --output-on-failure`
- `ctest --preset x64-debug-tests` (full preset: 698/698 passed)

Notes:

- New media and disk frame cache roots live under `getPrefDir("media_cache/")` and `getPrefDir("frame_cache/")`; both compute on demand so injected docs base paths work in tests.
- Brush UID cache still resolves through `getPrefDir("brush_cache/")` from the singleton constructor; behavior preserved.
- `makeDisposableCachePath(root, hashHex, ext)` rejects non-hex input and empty roots so callers cannot path-traverse out of the configured cache root.
- `AssetFileRevision::fingerprint()` returns `"0:0:0"` for invalid revisions so cache keys can include it unconditionally.
- `sourceFileRevision(AssetURI)` accepts `file://` (direct path) and `assets://` (rebased through `getAssetsBasePath()`), and returns invalid for `uid://` and non-local URIs.

### Phase 3

Done.

Files:

- `EngineCore/include/project/layer.h`
- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine/engine_api_validation.cpp`
- `EngineCore/src/io/project_io.cpp`
- `EngineCore/src/project/renderer_project_session_snapshot.cpp`
- `EngineCore/src/rendering/composition/render_plan.cpp`
- `EngineCore/tests/engine_command_test.cpp`
- `EngineCore/tests/engine_project_document_test.cpp`
- `EngineCore/tests/engine_status_test.cpp`
- `EngineCore/tests/project_io_test.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_layer_snapshot.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`
- `test/shared/engine/engine_layer_snapshot_test.dart`

Checks:

- `flutter analyze lib/shared/engine/engine_layer_snapshot.dart lib/features/timeline/presentation/track_names_panel.dart`
- `flutter test test/shared/engine/engine_layer_snapshot_test.dart`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R \"MediaLayerSerializationRoundTripPreservesMetadata|LoadedMediaLayerSummaryIncludesMediaMetadata|MediaEnumsStayStable\" --output-on-failure"`
- `EngineCore/out/build/x64-debug-tests/tests/engine_core_tests.exe --gtest_filter=EngineProjectDocumentTest.MediaLayerSerializationRoundTripPreservesMetadata:EngineProjectDocumentTest.InvalidLegacyLayerKindCannotBeSerialized`
- `EngineCore/out/build/x64-debug-tests/tests/engine_gl_tests.exe --gtest_filter=EngineProjectDocumentTest.MediaLayerSerializationRoundTripPreservesMetadata:EngineProjectDocumentTest.InvalidLegacyLayerKindCannotBeSerialized`

Notes:

- `LayerKind::Media` now owns one durable media payload; stale `Image` / `Video` kind values are rejected instead of silently decoding.
- `EngineLayerSummary` now carries media source type, dimensions, duration, FPS, and cheap resolved/missing flags for Flutter.
- Project save/load now validates active media-layer metadata without introducing decoder/runtime objects into `ProjectDocument`.

### Phase 4

Done.

Files:

- `EngineCore/include/io/image_sequence_source.h`
- `EngineCore/include/io/media_probe.h`
- `EngineCore/src/io/image_sequence_source.cpp`
- `EngineCore/src/io/media_probe.cpp`
- `EngineCore/tests/image_sequence_source_test.cpp`
- `EngineCore/tests/media_probe_test.cpp`
- `EngineCore/tests/CMakeLists.txt`

Checks:

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R ImageSequenceSourceTest --output-on-failure"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R MediaProbeTest --output-on-failure"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests"` (full preset: 751/751 passed)
- `cmd /c "cd /d D:\source\animation_app && flutter test"` (494/494 passed)
- `cmd /c "cd /d D:\source\animation_app && flutter analyze lib` (no issues)

Notes:

- `MediaProbeResult::kind` is `StaticImage`, `ImageSequence`, or `Video`. The video path preserves `avg_frame_rate` from the stream as `source_fps_num/den` and `duration` as `duration_seconds`; static image probes do not invent FPS values; the in-memory path (`probe_media_bytes`) also checks `path_has_supported_image_extension` so PNG/JPEG from buffers still classify as image when FFmpeg's `image2` demuxer cannot run the extension match through custom IO.
- `SequencePattern` keeps the prefix, suffix, extension, padding, and `first_index`/`last_index` separate; `toFfmpegPattern()` produces the FFmpeg `printf` body so the same struct can drive `av_get_frame_filename` for materialising siblings and for the eventual `image2` demuxer reuse in phase 5.
- `expand_sequence_from_file_detailed` distinguishes single-frame stills from invalid numbered families, so gapped siblings fail the probe instead of silently downgrading to `StaticImage`.
- `scan_folder_sequences` buckets files by pattern signature, sorts by numeric index, and rejects the whole family when any gap exists; unrelated extensions and single numbered files are ignored.
- `is_supported_image_extension` / `path_has_supported_image_extension` mirror the pinned FFmpeg 8.1.1 `ff_img_tags` family (PNG, JPEG, BMP, TGA, TIFF, WebP, PGMYUV, SUN raster, XFACE, JPEG XL, JPEG XS, etc.) and reject formats outside that list such as GIF, MP4, PSD, AVIF, and HEIC.
- The legacy `MediaDecoder` decode/encode API is unchanged; `media_decoder.cpp` keeps its read/write helpers for `ImageRgba8`. The new probe and sequence modules sit alongside it and only depend on it for the sample-frame dimensions probe.

### Phase 5

Done.

Files:

- `EngineCore/include/io/media_decode_session.h`
- `EngineCore/src/io/media_decode_session.cpp`
- `EngineCore/tests/media_decode_session_test.cpp`
- `EngineCore/tests/CMakeLists.txt`

Checks:

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R MediaDecodeSessionTest --output-on-failure"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && out\build\x64-debug-tests\tests\engine_core_tests.exe --gtest_filter=MediaDecodeSessionTest.OpenVideoFileReportsBackendAndDecodesFrames"`

Notes:

- `MediaDecodeSession` keeps FFmpeg format/codec/frame state, exposes `MediaDecodeSessionInfo`, prefers `d3d11va` / `d3d12va` / `dxva2` / `qsv` / `cuda`, and falls back to software with a concrete reason when hardware setup or runtime decode fails.
- The phase test fixture now generates a `64x48` H.264 clip instead of `32x24`; the smaller size was a false negative because several Windows hardware decoders reject tiny H.264 dimensions even though normal files decode correctly.
- The direct gtest run now reports `backend=d3d11va fallback=<none>` on the synthetic clip, and an additional manual smoke on a real `1920x1080` H.264 MP4 kept `d3d11va` active across multiple decode requests without switching to software.

### Phase 6

Done.

Files:

- `EngineCore/include/rendering/media/media_frame_upload_cache.h`
- `EngineCore/include/rendering/media/media_source_resolver.h`
- `EngineCore/src/rendering/media/media_frame_upload_cache.cpp`
- `EngineCore/src/rendering/media/media_source_resolver.cpp`
- `EngineCore/tests/media_source_resolver_test.cpp`
- `EngineCore/tests/media_source_resolver_gl_test.cpp`
- `EngineCore/tests/CMakeLists.txt`

Checks:

- `cmd /c "cd /d D:\source\animation_app && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore\out\build\x64-debug-tests --target engine_core_tests engine_gl_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -I 662,669 --output-on-failure"`

Notes:

- `MediaSourceResolver` keeps decode runtime outside `ProjectDocument`: local files resolve through `AssetResolver`, source lookups are memoized with bounded revalidation instead of re-stat'ing every frame, video decode sessions are cached by source URI/revision/stream, and the resolver returns explicit `Ready` / `MissingSource` / `MissingFrame` / `DecodeFailed` states instead of silently dropping media.
- Timing mapping now covers all phase-6 modes: static images hold a single frame, `UseCompositionFps` advances by layer-frame offset, `InterpretAsFps` scales by the interpreted rate, `StretchToLayerRange` spans the requested source range, and `PreserveSourceTiming` maps composition seconds into source seconds for video-like media.
- `MediaFrameUploadCache` uploads decoded RGBA into transient `GL_RGBA8` framebuffers keyed by the sampled media source + timing request + quality tier, reuses cached framebuffers before decode/upload on repeated samples, and keeps a bounded byte-aware working set with reusable CPU flip scratch storage. CPU frames are flipped top-to-bottom during upload so media samples with the same top-left orientation as the existing compositor shaders.
- The new tests cover pure timing mapping, missing-source handling, sampled sequence entry resolution, static image upload/orientation plus repeated-sample cache hits, image-sequence frame selection, and video-frame upload through the WGL fixture.

### Phase 7

Done.

Files:

- `EngineCore/include/rendering/media/media_layer_renderer.h`
- `EngineCore/src/rendering/media/media_layer_renderer.cpp`
- `EngineCore/include/rendering/composition/composition_renderer.h`
- `EngineCore/src/rendering/composition/composition_renderer.cpp`
- `EngineCore/include/rendering/composition/layer_post_processor.h`
- `EngineCore/include/rendering/media/media_source_resolver.h`
- `EngineCore/src/rendering/media/media_source_resolver.cpp`
- `EngineCore/tests/media_layer_renderer_gl_test.cpp`
- `EngineCore/tests/CMakeLists.txt`

Checks:

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -I 650,654 --output-on-failure"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R \"CompositionRendererTest|MediaSourceResolverTest|MediaSourceResolverGlFixture|MediaLayerRendererGlFixture\" --output-on-failure"`

Notes:

- `CompositionRenderer` now treats `LayerKind::Media` as a real compositor input via `MediaLayerRenderer`, parallel to raster/composition layer paths.
- `MediaLayerRenderer` reuses the phase-6 runtime resolver, optional layer-source/post-effect cache keys, and `LayerPostProcessor`, so color-multiply effects already run on media outputs.
- Unresolved media and runtime decode/upload failures are skipped instead of aborting the whole composition render, which keeps cache writes off the failure path and preserves the rest of the scene.
- New WGL coverage composites static-image, sequence, and video media layers through the full compositor path, verifies effect processing on media output, and confirms missing-source media leaves the composition background intact.

### Phase 8

Done.

Files:

- `EngineCore/include/rendering/composition/frame_cache.h`
- `EngineCore/include/rendering/composition/disk_frame_cache.h`
- `EngineCore/include/rendering/composition/layer_post_processor.h`
- `EngineCore/src/rendering/composition/frame_cache.cpp`
- `EngineCore/src/rendering/composition/disk_frame_cache.cpp`
- `EngineCore/src/rendering/composition/layer_post_processor.cpp`
- `EngineCore/tests/disk_frame_cache_test.cpp`

Checks:

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && out\build\x64-debug-tests\tests\engine_gl_tests.exe --gtest_filter=DiskFrameCacheGlFixture.*:MediaLayerRendererGlFixture.MediaLayerEffectsRunOnRenderedSource"`

Notes:

- `FrameCacheKey` now has stable 64-bit hashing helpers so disposable disk entries use deterministic hash-based filenames under `AssetResolver::getDiskFrameCacheRoot()`.
- New `DiskFrameCache` writes versioned `AAPP_RGBA_CACHE` headers plus raw top-to-bottom RGBA8 payloads, rejects stale/malformed headers, and trims `.rgba` files by last-write LRU before/after writes.
- `LayerPostProcessor` now tries RAM cache first, then hydrates the reserved `PostEffectLayer` RAM target from disk before falling back to live effect rendering; failed disk reads remove the bad file and failed writes only log.
- GL coverage now verifies round-trip row order, stale revision misses, byte-budget cleanup, and a real `LayerPostProcessor` reload path that succeeds even with no live `EffectPass` available on the second render.

### Phase 9

Done.

Files:

- `EngineCore/include/project/effect.h`
- `EngineCore/include/rendering/passes/effect_pass.h`
- `EngineCore/src/rendering/passes/effect_pass.cpp`
- `EngineCore/src/rendering/composition/layer_post_processor.cpp`
- `EngineCore/assets/shaders/effect_fast_blur.frag`
- `EngineCore/tests/effect_pass_test.cpp`
- `EngineCore/tests/disk_frame_cache_test.cpp`
- `EngineCore/tests/gl_integration_test.cpp`
- `EngineCore/tests/media_layer_renderer_gl_test.cpp`

Checks:

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests engine_core_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && out\build\x64-debug-tests\tests\engine_gl_tests.exe --gtest_filter=WglEffectFixture.FastBlur*:DiskFrameCacheGlFixture.LayerPostProcessorReloadsFromDiskAfterMemoryCacheMiss:MediaLayerRendererGlFixture.MediaLayerFastBlurSoftensRenderedSource:WglOpenGLFixture.BlurEffectCacheMissesOnParamChangeAndHitsOnStableRerender"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && out\build\x64-debug-tests\tests\engine_gl_tests.exe --gtest_filter=DiskFrameCacheGlFixture.*"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && out\build\x64-debug-tests\tests\engine_gl_tests.exe --gtest_filter=DiskFrameCacheGlFixture.*:WglEffectFixture.*:MediaLayerRendererGlFixture.*:WglOpenGLFixture.BlurEffectCacheMissesOnParamChangeAndHitsOnStableRerender"`

Notes:

- `EffectPass` now owns both color-multiply and fast-blur shaders; fast blur is a two-pass separable Gaussian-style path with optional edge-repeat sampling and final blend opacity.
- `LayerPostProcessor` routes `kFastBlur` through the existing ping-pong framebuffers, so raster/media outputs still land in `PostEffectLayer` RAM+disk cache without a new effect framework.
- GL tests now cover direct pass behavior, media-layer blur rendering, raster cache miss/hit behavior after blur param edits, and disk-cache reload for blurred post-effect frames.

### Phase 10

Done.

Files:

- `EngineCore/include/project/layer.h`
- `EngineCore/src/project/project_document.cpp`
- `EngineCore/src/engine/engine_command_handler.cpp`
- `EngineCore/src/project/renderer_project_session_snapshot.cpp`
- `EngineCore/include/rendering/composition/layer_post_processor.h`
- `EngineCore/src/rendering/composition/layer_post_processor.cpp`
- `EngineCore/src/rendering/composition/composition_layer_renderer.cpp`
- `EngineCore/src/rendering/composition/composition_renderer.cpp`
- `EngineCore/src/rendering/media/media_layer_renderer.cpp`
- `EngineCore/src/rendering/raster/raster_layer_renderer.cpp`
- `EngineCore/tests/disk_frame_cache_test.cpp`
- `EngineCore/tests/engine_project_document_test.cpp`
- `EngineCore/tests/gl_integration_test.cpp`
- `lib/shared/engine/engine_timeline_snapshot.dart`
- `lib/features/timeline/domain/timeline_virtualization.dart`
- `lib/features/timeline/domain/timeline_panel_state.dart`
- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`
- `lib/features/timeline/presentation/timeline_area/timeline_tracks_view.dart`
- `lib/features/timeline/presentation/timeline_area/timeline_graph_editor.dart`
- `test/features/timeline/domain/timeline_virtualization_test.dart`
- `test/features/timeline/application/timeline_panel_controller_test.dart`
- `test/features/timeline/presentation/timeline_panel_widget_test.dart`

Checks:

- `dart analyze test/features/timeline/domain/timeline_virtualization_test.dart lib/features/timeline/domain/timeline_virtualization.dart lib/shared/engine/engine_timeline_snapshot.dart`
- `flutter test test/features/timeline/domain/timeline_virtualization_test.dart`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests engine_core_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && out\build\x64-debug-tests\tests\engine_core_tests.exe --gtest_filter=EngineProjectDocumentTest.EvaluateLayerEffectsUsesAnimatedParameterChannels"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && out\build\x64-debug-tests\tests\engine_gl_tests.exe --gtest_filter=WglOpenGLFixture.EffectParameterTimelineSummaryIncludesBlurChannel:WglOpenGLFixture.AnimatedBlurEffectCacheMissesOnFrameChangeAndHitsOnFrameRevisit:WglOpenGLFixture.BlurEffectCacheMissesOnParamChangeAndHitsOnStableRerender"`

Notes:

- `PropertyDomain::LayerEffectParameter` now flows through the existing property-animation bridge and document helpers; `slot_index` stays the effect index and `component_index` stays the parameter index.
- `evaluate_layer_effects(...)` computes the effective per-frame effect list before layer/post-effect/composition cache keys are built, so animated blur settings are sampled from keyframes instead of the static effect stack.
- Timeline snapshots now surface effect-domain animated property groups/channels/keyframes, and the Dart timeline virtualization/graph-editor model now treats those groups as first-class animated properties instead of transform-only rows.

### Phase 11

Done.

Checks:

- `flutter test test/shared/engine/engine_service_test.dart`
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"`
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests engine_gl_tests"`
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && D:\source\animation_app\EngineCore\out\build\x64-debug-tests\tests\engine_core_tests.exe --gtest_filter=EngineStatusTest.*"`
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && D:\source\animation_app\EngineCore\out\build\x64-debug-tests\tests\engine_gl_tests.exe --gtest_filter=EngineCommandFixture.ImportMediaFileAndCreateMediaLayerRoundTrip:EngineCommandFixture.ImportMediaFolderAndLayerEffectsRoundTrip:EngineCommandFixture.MediaImportAndEffectApisRejectInvalidArguments"`

Notes:

- `windows/runner/engine_plugin.cpp`, `EngineCore/src/engine_api.cpp`, `EngineCore/src/project/renderer_project_session_project.cpp`, and the related headers now expose typed lifecycle/C ABI entry points for `importMediaFile`, `importMediaFolder`, `createMediaLayer`, `addLayerEffect`, `updateLayerEffect`, `removeLayerEffect`, and `setLayerEffectEnabled`.
- `lib/shared/engine/engine_service.dart` now has typed Dart enums/models for imported media and effect operations, plus `setLayerEffectKeyframe` / `removeLayerEffectKeyframe` wrappers over the existing `LayerEffectParameter` property-animation bridge.
- `test/shared/engine/engine_service_test.dart` now covers mocked lifecycle payload/response handling for the new import/effect APIs, and `EngineCore/tests/engine_command_test.cpp` adds native success/error coverage for file import, folder sequence import, media layer creation, and effect stack edits.

### Phase 12

Done.

Files:

- `lib/features/right_panel/application/media_panel_controller.dart`
- `lib/features/right_panel/presentation/right_media_panel.dart`
- `lib/features/timeline/presentation/timeline_area/timeline_area_drop_target.dart`
- `test/features/right_panel/presentation/right_media_import_widget_test.dart`
- `test/features/right_panel/presentation/right_media_panel_widget_test.dart`
- `test/features/editor_shell/application/editor_hotkey_controller_test.dart`

Checks:

- `flutter test test/features/right_panel/presentation/right_media_import_widget_test.dart`
- `flutter test test/features/right_panel/presentation/right_media_panel_widget_test.dart`
- `flutter test test/features/editor_shell/application/editor_hotkey_controller_test.dart`
- `dart analyze lib/features/right_panel/application/media_panel_controller.dart lib/features/right_panel/presentation/right_media_panel.dart lib/features/timeline/presentation/timeline_area/timeline_area_drop_target.dart test/features/right_panel/presentation/right_media_import_widget_test.dart test/features/right_panel/presentation/right_media_panel_widget_test.dart test/features/editor_shell/application/editor_hotkey_controller_test.dart`
- `flutter test`

Notes:

- Media header now exposes guarded file/folder import actions through `MediaImportController`, with shared progress/error state and picker reentry protection.
- Root media browser shows Imported Media and Missing Media folders, renders typed media rows for image/sequence/video imports, and keeps hover state local while supporting context-menu place-at-frame actions.
- Dragging imported media onto the timeline drop target now creates media layers through the existing controller path; duplicate imports are deduped against already imported entries.
- A stale hotkey expectation was updated to the current animated-property selection model introduced by timeline effect/property work.

### Phase 13

Done.

Files:

- `lib/features/timeline/domain/timeline_virtualization.dart`
- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`
- `lib/features/timeline/presentation/timeline_area/timeline_tracks_view.dart`
- `lib/features/timeline/presentation/timeline_area/timeline_graph_editor.dart`
- `lib/features/timeline/presentation/timeline_area/timeline_range_blocks.dart`
- `test/features/timeline/domain/timeline_virtualization_test.dart`
- `test/features/timeline/application/timeline_panel_controller_test.dart`
- `test/features/timeline/presentation/timeline_panel_widget_test.dart`

Checks:

- `flutter analyze lib/features/timeline/domain/timeline_virtualization.dart lib/features/timeline/presentation/timeline_area/timeline_tracks_view.dart lib/features/timeline/presentation/timeline_area/timeline_graph_editor.dart lib/features/timeline/presentation/track_names_panel.dart lib/features/timeline/presentation/timeline_area/timeline_range_blocks.dart lib/features/timeline/application/timeline_panel_controller.dart test/features/timeline/domain/timeline_virtualization_test.dart test/features/timeline/presentation/timeline_panel_widget_test.dart test/features/timeline/application/timeline_panel_controller_test.dart`
- `flutter test test/features/timeline/domain/timeline_virtualization_test.dart`
- `flutter test test/features/timeline/application/timeline_panel_controller_test.dart`
- `flutter test test/features/timeline/presentation/timeline_panel_widget_test.dart`

Notes:

- Expanded dope-sheet rows are no longer transform-only. The left tree now renders `Effects` before `Transform`, with `Fast Blur` parameter rows (`Radius X`, `Radius Y`, `Repeat Edge Pixels`, optional `Blend Opacity`) aligned to matching dope-sheet rows.
- Effect parameter rows use component-scoped `TimelineAnimatedPropertyId`s, so dope-sheet selection, graph filtering, keyframe diamonds, and adjacent-keyframe navigation all target the individual blur channel instead of collapsing the whole effect slot into one row.
- `TimelinePanelController.toggleAnimatedPropertyForLayer(...)` now covers existing effect channels so timeline watch icons can disable animated blur channels and undo restores them through the existing snapshot/history path.
- Non-raster timeline bars now support body dragging in addition to trim handles. That keeps media/composition layer time moves in the timeline path while native `setLayerFrameRange` continues to own source-trim semantics for sequences/videos and hold semantics for stills.

### Phase 14

Done.

Files:

- `EngineCore/include/engine_api.h`
- `EngineCore/include/engine/engine_instance.h`
- `EngineCore/include/project/renderer_project_session.h`
- `EngineCore/src/engine/engine_instance.cpp`
- `EngineCore/src/project/renderer_project_session_snapshot.cpp`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/src/engine/engine_api_validation.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_layer_effect_snapshot.dart`
- `lib/shared/engine/engine_service.dart`
- `lib/features/right_panel/presentation/right_fx_panel.dart`
- `test/shared/engine/engine_service_test.dart`
- `test/features/right_panel/presentation/right_fx_panel_widget_test.dart`

Checks:

- `flutter analyze lib/shared/engine/engine_layer_effect_snapshot.dart lib/shared/engine/engine_service.dart lib/features/right_panel/presentation/right_fx_panel.dart test/shared/engine/engine_service_test.dart test/features/right_panel/presentation/right_fx_panel_widget_test.dart`
- `flutter test test/shared/engine/engine_service_test.dart test/features/right_panel/presentation/right_fx_panel_widget_test.dart`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- `flutter build windows --debug`

Notes:

- Added a narrow `getLayerEffectStack` bridge from Flutter through the Windows runner into native engine snapshots so the FX panel can read the selected layer effect stack without inflating the existing timeline payload.
- `RightFxPanel` now renders a dense AE-style fast blur stack with local disclosure/loading/draft state, immediate enable and keyframe commits, and per-parameter value reads routed through the existing timeline animation state instead of watching whole editor state.
- The phase now has explicit coverage for add/update/remove blur actions, creating and toggling blur parameter keys from the FX panel, and rebuild regression guards so row hover and slider drafts do not dirty the whole panel root.

### Phase 15

Done.

Files:

- `EngineCore/include/project/layer.h`
- `EngineCore/src/rendering/renderer_brush_input.cpp`
- `EngineCore/tests/CMakeLists.txt`
- `EngineCore/tests/media_layer_renderer_gl_test.cpp`
- `EngineCore/tests/media_source_sampling_gl_test.cpp`

Checks:

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R \"MediaLayerRendererGlFixture.CompositionPrefixRender|MediaSourceSamplingGlFixture\" --output-on-failure"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"` (full preset: 803/803 passed)
- `cmd /c "cd /d D:\source\animation_app && flutter analyze lib"`
- `cmd /c "cd /d D:\source\animation_app && flutter test"` (516/516 passed)

Notes:

- `is_paintable_layer(LayerKind)` and `is_paintable_layer(const Layer&)` helpers live in `project/layer.h` next to `raster_content` so the raster-only paint rule has one owner.
- `RendererBrushInput::routePointerToActiveRasterLayer` now silently accepts pointer events on non-paintable active layers (media, composition, text, etc.) without raising an engine failure: the `RasterLayerRuntimeTable::active()` null path emits a debug log, and a defensive safety net inside the `CANVAS_DOCUMENT_PIXELS` branch clears stale brush state if a non-paintable layer somehow keeps a paint runtime.
- Two new GL tests in `media_layer_renderer_gl_test.cpp` exercise `CompositionRenderer::renderCompositionPrefixToTarget`: one confirms a static-image media layer appears in the prefix FBO that `prepareActiveLayerBrushUnderlay` consumes, and one confirms a transformed (scaled + offset) media layer is sampled under the correct composition pixels with the rest of the prefix still clear.
- A new `MediaSourceSamplingGlFixture` test file covers the end-to-end engine path: a smudge brush on an active raster layer over a media underlay actually picks up the media color through the composition prefix underlay, and a pointer stroke on an active media layer is silently accepted without mutating pixels or allocating a paint runtime.
- No new abstraction layers: the source-sampling path goes through the existing `CompositionRenderer::renderCompositionPrefixToTarget` plus the `prepareActiveLayerBrushUnderlay` plumbing already in `RendererBrushInput`. Source tools reuse the same composition prefix render that runs for the full composition, so paint layers below media keep their existing behavior with no special-case media brush path.

### Phase 16

Pending.
