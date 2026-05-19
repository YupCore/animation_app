# Paint Layer Animation Progress Tracker

Last updated: 2026-05-19

This file tracks implementation status for `docs/paint_layer_animation_plan.md`.

Use this tracker before starting work so agents do not repeat codebase analysis or reintroduce stale point-exposure behavior.

## Phase Status

- Phase 1: Completed on 2026-05-19
- Phase 2: Completed on 2026-05-19
- Phase 3: Completed on 2026-05-19
- Phase 4: Completed on 2026-05-19
- Phase 5: Completed on 2026-05-19
- Phase 6: Completed on 2026-05-19
- Phase 7: Completed on 2026-05-19
- Phase 8: Completed on 2026-05-19

## Baseline Analysis

Status: Completed on 2026-05-19.

### Relevant Guidance Read

- `docs/index.md`
- `docs/flutter_guidance.md`
- `docs/native_core.md`
- `docs/cpp_flutter_bridge.md`
- Flutter Riverpod practices skill
- Native OpenGL / shader-dev skill
- Frontend/app UI guidance skill

### Current Useful Seams

- `EngineCore/include/project/layer.h`
  - Owns `RasterLayer`, `RasterFrameExposure`, `RasterExposureMode`, and `kInvalidRasterPayloadId`.
- `EngineCore/src/project/project_document.cpp`
  - Owns raster payload resolution, edit-payload creation, layer creation, and schema validation.
- `EngineCore/include/rendering/raster_layer_runtime.h`
  - Runtime table already binds paint runtimes by composition/layer/payload identity.
- `EngineCore/src/rendering/raster_layer_runtime.cpp`
  - Rebuilds runtime state from unique payload ids in current point exposures.
- `EngineCore/include/rendering/paint_layer_runtime.h`
  - Owns actual paint GPU/runtime state for one drawing payload.
- `EngineCore/src/rendering/composition_renderer.cpp`
  - Resolves layer render sources, collects onion payloads, renders through `FrameCache`, and composites layers.
- `EngineCore/include/rendering/frame_cache.h`
  - Existing LRU cache key includes frame, output size, composition/settings/layer/onion revisions.
- `EngineCore/src/rendering/renderer.cpp`
  - Owns active frame render orchestration, active layer runtime selection, cache invalidation, and paint edit routing.
- `lib/features/timeline`
  - Timeline controller and panels already own layer list, selection, creation, rename, visibility, delete, and reorder.
- `lib/shared/engine/engine_service.dart`
  - Existing explicit lifecycle bridge methods are the right place to add active-frame and exposure commands.
- `windows/runner/engine_plugin.cpp`
  - Existing typed method-channel parsing should be extended for new timeline/exposure methods.

### Current Blockers

- Point exposures: `RasterFrameExposure { frame_index, payload_id }` cannot represent explicit lengths, fixed holds, loop/ping-pong behavior, or clean blank spans.
- Stale modes: `ExactFrame` and `DuplicateOnCreate` do not match target workflow.
- Scrub side effect: `Renderer::setActiveFrame()` can call `ensure_raster_payload_for_edit(...)`, allocating payloads during frame changes.
- No bridge active frame method: `Renderer::setActiveFrame` is native-only today.
- No exposure command bridge: timeline cannot create blank frames, duplicate drawings, linked drawings, holds, or clear exposure.
- Timeline UI is static and does not show native exposure truth.

## Phase 1 Checklist: Pure Exposure Span Model

Status: Completed on 2026-05-19.

### Planned Files

- `EngineCore/include/project/layer.h`
- `EngineCore/include/project/project_document.h`
- `EngineCore/src/project/project_document.cpp`
- `EngineCore/src/io/project_io.cpp`
- `EngineCore/tests/paint_exposure_resolver_test.cpp`
- `EngineCore/tests/engine_project_document_test.cpp`
- `EngineCore/tests/onion_skin_test.cpp`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/src/rendering/raster_layer_runtime.cpp`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/src/io/project_runtime_payload_io.cpp`
- `EngineCore/tests/gl_integration_test.cpp`
- `EngineCore/tests/project_io_test.cpp`
- `EngineCore/tests/renderer_raster_layer_test.cpp`

### Tasks

- [x] Add `FrameIndex`, `DrawingId`, `ExposureSpan`, `PrePostBehavior`, `ExposureCreationMode`, and `OnionSkinSampling`.
- [x] Replace point resolver with span resolver.
- [x] Add pre/post behavior resolution.
- [x] Add blank span resolution.
- [x] Add span schema validation.
- [x] Convert default raster layer creation to one span.
- [x] Keep `RasterLayer` naming unless the phase explicitly accepts wider rename churn.

### Implementation Notes

- `DrawingId` is currently a `uint32_t` compatibility alias over the existing payload-id width. This keeps C ABI/runtime payload surfaces stable for Phase 1 while moving the document model to drawing/span semantics.
- `RasterExposureMode` remains only as a bridge/create-layer compatibility input. New `RasterLayer` state uses `creation_mode`, `fixed_exposure_length`, `pre_behavior`, `post_behavior`, `drawing_token`, and `ExposureSpan`.
- Runtime, frame-cache revision, and project IO callers now read unique non-blank `ExposureSpan::drawing_id` values while retaining `payload_id` field names at older runtime/IO boundaries.
- `Renderer::setActiveFrame` no longer calls `ensure_raster_payload_for_edit`; this removes scrub-time drawing allocation ahead of the Phase 3 bridge work.

### Verification

- [x] Native resolver tests pass.
- [x] Existing project document tests updated and pass.
- [x] Full native CTest, including rebuilt GL target, passes.

### Validation Run

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`: `233/233` tests passed.

## Phase 2 Checklist: Drawing Runtime Binding Migration

Status: Completed on 2026-05-19.

### Planned Files

- `EngineCore/include/rendering/raster_layer_runtime.h`
- `EngineCore/src/rendering/raster_layer_runtime.cpp`
- `EngineCore/src/io/project_runtime_payload_io.cpp`
- `EngineCore/tests/project_io_test.cpp`
- `EngineCore/tests/raster_layer_runtime_test.cpp`

### Tasks

- [x] Replace runtime key `payload_id` with `DrawingId` semantics.
- [x] Rebuild runtime table from unique non-invalid drawing ids.
- [x] Ensure linked spans share one runtime binding.
- [x] Ensure blank spans create no runtime binding.
- [x] Save/load drawing payloads by drawing id.
- [x] Add drawing content revision/token to cache-visible revision path.

### Implementation Notes

- Added `collect_raster_drawing_ids(...)` as the single pure helper for unique nonblank drawing ids.
- `RasterLayerRuntimeKey` and runtime bindings now carry `drawing_id`; the old active-payload resolver remains as a compatibility wrapper over `resolve_active_raster_drawing_id(...)`.
- Project runtime payload IO and project file raster chunk naming now treat the id as a drawing id while preserving the same binary width.
- Cache-visible revision path already includes `Layer::content_revision`, `RasterLayer::drawing_token`, and every exposure span `{start, length, drawing_id}` in `CompositionRenderer`.

### Verification

- [x] Runtime table tests cover linked, duplicate, and blank spans.
- [x] Save/load tests preserve drawing ids and payload pixels.
- [x] Context restore tests still pass.

### Validation Run

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`: `237/237` tests passed.

## Phase 3 Checklist: Read-Only Frame Scrub

Status: Completed on 2026-05-19.

### Planned Files

- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_service.dart`
- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/domain/timeline_panel_state.dart`

### Tasks

- [x] Make `Renderer::setActiveFrame()` read-only with respect to drawings/exposures.
- [x] Add C ABI `engine_set_active_frame`.
- [x] Add lifecycle method `setActiveFrame`.
- [x] Add Dart `EngineService.setActiveFrame`.
- [x] Add timeline controller active frame state and command.

### Implementation Notes

- `Renderer::setActiveFrame(composition_id, frame)` now only updates the composition frame, resets active edit preview state when the active composition is scrubbed, and requests render. It no longer ensures or initializes paint runtimes during scrub.
- Added explicit `engine_set_active_frame(handle, composition_id, frame_index)` C ABI and Windows lifecycle `setActiveFrame` method with typed `compositionId` / `frameIndex` payload parsing.
- Added `EngineService.setActiveFrame(...)` and `TimelinePanelState.activeFrame`; `TimelinePanelController.setActiveFrame(...)` updates shared timeline state only after native success and preserves state on failure.

### Verification

- [x] Native test proves scrub does not change exposure count or drawing ids.
- [x] Dart service test proves typed payload and native failure surfacing.
- [x] Timeline controller test proves state update and error path.

### Validation Run

- `flutter test -r compact test/shared/engine/engine_service_test.dart test/features/timeline/application/timeline_panel_controller_test.dart`: passed.
- `flutter analyze`: no issues found.
- `flutter build windows --debug`: passed.
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`: `238/238` tests passed.

## Phase 4 Checklist: Paint-On-Blank And Explicit Frame Commands

Status: Completed on 2026-05-19.

### Planned Files

- `EngineCore/include/project/project_document.h`
- `EngineCore/src/project/project_document.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_service.dart`
- `lib/features/timeline/application/timeline_panel_controller.dart`

### Tasks

- [x] Move drawing allocation into first paint/edit on blank frame.
- [x] Add create blank frame command.
- [x] Add duplicate drawing command.
- [x] Add duplicate linked drawing command.
- [x] Add insert hold frame command.
- [x] Add clear exposure command.
- [x] Copy duplicate pixels with existing paint runtime export/import path for MVP.
- [x] Invalidate cache and request render after every command.

### Implementation Notes

- `ensure_raster_payload_for_edit(...)` now creates a drawing only for the first edit on an empty/blank frame and uses the layer exposure creation mode to size the new span.
- Frame command helpers live in `ProjectDocument` and use one-frame replacement for blank, duplicate, linked duplicate, and clear commands; insert hold extends the resolved span and clamps overflow at composition end.
- `Renderer` wraps the helpers with runtime rebuild/allocation, duplicate pixel copy via `exportSrgbRgba8` / `importSrgbRgba8`, cache invalidation, and frame requests.
- Added explicit C ABI, Windows plugin, Dart `EngineService`, and timeline controller methods for all five frame commands.

### Verification

- [x] Native frame-command tests pass.
- [x] GL/ABI tests verify commands persist and first pointer-down on a blank frame creates a drawing.
- [x] Dart service and timeline controller command tests pass.

### Validation Run

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && out\build\x64-debug-tests\tests\engine_core_tests.exe --gtest_filter=EngineProjectDocumentTest.*"`: passed.
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && out\build\x64-debug-tests\tests\engine_gl_tests.exe --gtest_filter=EngineCommandFixture.FrameExposureCommandsCrossAbiAndPersist:EngineCommandFixture.FirstPointerDownOnBlankFrameCreatesDrawing"`: passed.
- `flutter test -r compact test/shared/engine/engine_service_test.dart test/features/timeline/application/timeline_panel_controller_test.dart`: passed.
- `flutter analyze`: no issues found.

## Phase 5 Checklist: Onion Skin Resolver And Pass Fix

Status: Completed on 2026-05-19.

### Planned Files

- `EngineCore/include/project/composition.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/rendering/onion_skin_pass.h`
- `EngineCore/src/rendering/onion_skin_pass.cpp`
- `EngineCore/include/rendering/layer_composite_pass.h`
- `EngineCore/src/rendering/layer_composite_pass.cpp`
- `EngineCore/assets/shaders/onion_skin.frag`
- `EngineCore/tests/onion_skin_test.cpp`
- `EngineCore/tests/composition_renderer_test.cpp`

### Tasks

- [x] Add `OnionSkinSettings::sampling`.
- [x] Implement `ByTimelineFrame`.
- [x] Implement `ByDistinctDrawing`.
- [x] Skip repeated/current drawing ids by default.
- [x] Limit MVP onion skin to active raster layer.
- [x] Composite onion skins before current drawing.
- [x] Make onion composite respect layer transform and opacity.
- [x] Add onion settings bridge only after native behavior is tested.

### Verification

- [x] Resolver tests for `A A A A B B C C`.
- [x] Renderer/GL test verifies transform-aware onion overlay.
- [x] Renderer/GL test verifies non-active raster layers do not contribute onion overlays.
- [x] Cache key invalidates on onion settings change.

### Implementation Notes

- Added pure onion payload collection for timeline-frame and distinct-drawing sampling. Both modes skip invalid, repeated, and current drawing ids by default.
- Onion skin collection is limited to the active raster layer for the MVP.
- `CompositionRenderer` now composites onion payloads before the current drawing so the active cel remains dominant.
- Onion rendering now uses a tinted `LayerCompositePass` path, so overlays use the same layer transform and opacity state as the current drawing instead of a fullscreen overlay.
- Added typed C ABI, Windows plugin, and Dart `EngineService.setOnionSkinSettings(...)` bridge support for onion settings.

### Validation Run

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`: `250/250` tests passed.
- `flutter test -r compact test/shared/engine/engine_service_test.dart`: passed.
- `flutter analyze`: no issues found.
- `flutter build windows --debug`: passed.

## Phase 6 Checklist: Timeline UI And Workflow

Status: Completed on 2026-05-19.

### Planned Files

- `lib/features/timeline/domain/timeline_panel_state.dart`
- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/presentation/timeline_panel.dart`
- `lib/features/timeline/presentation/timeline_area.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`
- `lib/shared/engine/engine_layer_snapshot.dart`
- `lib/shared/engine/engine_service.dart`
- `test/features/timeline/application/timeline_panel_controller_test.dart`
- `test/features/timeline/presentation/timeline_panel_widget_test.dart`

### Tasks

- [x] Add active frame, duration, fps, zoom, and exposure summaries to timeline state.
- [x] Add native timeline/exposure query parsing.
- [x] Render frame ruler.
- [x] Render playhead.
- [x] Render per-layer exposure spans.
- [x] Add scrub interaction.
- [x] Add frame command buttons/context menu.
- [x] Add exposure creation mode control.
- [x] Add post-behavior control.
- [x] Keep hover/drag/menu state local.

### Verification

- [x] Widget tests cover exposure block rendering.
- [x] Widget tests cover scrub and frame command callbacks.
- [x] Rebuild tests continue to cover timeline-local hover/resize churn and unrelated panel stability.

### Implementation Notes

- Added explicit native timeline snapshot bridge data for composition frame metadata, raster layer exposure options, and exposure spans.
- Added `EngineService.getCompositionTimeline(...)` and `setPaintLayerExposureOptions(...)`, with typed Dart parsing in `engine_timeline_snapshot.dart`.
- Timeline state now stores native duration/fps, active frame, zoom basis, and raster timeline snapshots by layer id.
- Timeline UI now renders a frame ruler, playhead, scrollable exposure lanes, blank/filled exposure blocks, scrub interaction, frame commands, and compact exposure creation/post-behavior controls.
- Frame commands refresh timeline truth after native mutation so the visible spans stay native-backed.

### Validation Run

- `flutter analyze`: no issues found.
- `flutter test -r compact test/shared/engine/engine_service_test.dart test/features/timeline/application/timeline_panel_controller_test.dart test/features/timeline/presentation/timeline_panel_widget_test.dart`: passed.
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"`: passed.
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests"`: passed.
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`: `250/250` tests passed.
- `flutter build windows --debug`: passed.

## Phase 7 Checklist: Frame Cache Playback MVP

Status: Completed on 2026-05-19.

### Planned Files

- `EngineCore/include/rendering/frame_cache.h`
- `EngineCore/src/rendering/frame_cache.cpp`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/src/rendering/renderer.cpp`
- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/presentation/timeline_area.dart`
- `EngineCore/tests/frame_cache_test.cpp`
- `EngineCore/tests/engine_command_test.cpp`

### Tasks

- [x] Confirm cache key includes exposure spans and drawing content revision.
- [x] Keep live edit cache bypass.
- [x] Add playback tick in timeline controller.
- [x] Set active frame on playback tick.
- [x] Add cache hit/miss debug metrics if cheap.
- [x] Keep full-composition invalidation for MVP.

### Verification

- [x] Frame cache tests cover hit, miss, settings/onion/layer revision misses, invalidation, eviction, and stat reset.
- [x] Composition renderer GL tests cover unchanged-frame cache hit and explicit invalidation rerender.
- [x] Timeline playback test advances active frame and wraps at duration.

### Implementation Notes

- `FrameCacheKey` already included composition/settings/layer/onion revisions. The layer-stack revision includes exposure spans, drawing ids, drawing token, and layer content revisions.
- `Renderer::renderActiveCompositionFrame()` already bypassed `FrameCache` while the active paint runtime is drawing or continuously rendering, so live stroke preview stays uncached.
- Added `FrameCacheStats` counters for hits, misses, stores, invalidations, and evictions. `CompositionRenderer` emits cache hit/miss counters through existing render-debug logging.
- Timeline playback now lives in `TimelinePanelController` as a small periodic timer. Each tick advances active frame through `EngineService.setActiveFrame`, wraps at the composition duration, and stops on native failure or invalid composition state.
- Timeline UI gained a compact play/pause icon button with tooltip in the existing command strip.

## Phase 8 Checklist: Save/Load, Compatibility, And Cleanup

Status: Completed on 2026-05-19.

### Planned Files

- `EngineCore/src/io/project_io.cpp`
- `EngineCore/src/io/project_runtime_payload_io.cpp`
- `EngineCore/include/project/layer.h`
- `EngineCore/include/engine_api.h`
- `lib/shared/engine/engine_service.dart`
- `docs/index.md`
- `docs/paint_layer_animation_plan.md`
- `docs/paint_layer_animation_progress.md`

### Tasks

- [x] Save/load exposure spans and drawing ids.
- [x] Reject corrupt overlapping spans on load.
- [x] Remove stale `ExactFrame` / `DuplicateOnCreate` UI and bridge names after migration.
- [x] Decide whether code-level `RasterLayer` rename is worth doing.
- [x] Refresh project index with `python tools/rebuild_project_structure.py`.

### Implementation Notes

- Project IO already serialized `ExposureSpan` and drawing ids through the document chunk. Phase 8 expanded coverage to held spans, linked duplicate spans, blank spans, active frame, onion sampling, exposure creation mode, fixed exposure length, and post behavior.
- Load-time validation now has a dedicated corrupt-file regression for overlapping exposure spans. The rejection path uses the existing document topology/schema validation, so no broad legacy importer or compatibility shim was added.
- The create-layer bridge now uses `creationMode` / `EngineExposureCreationMode`; stale `ExactFrame`, `DuplicateOnCreate`, `RasterExposureMode`, and `ENGINE_RASTER_EXPOSURE_*` names were removed from Dart, C ABI, Windows host parsing, native callers, and tests.
- Kept `RasterLayer` as the code-level engine type. It still names raster-backed storage/runtime metadata and avoids a broad type rename with little Phase 8 value.
- Native default user-facing layer names now use `Paint N` instead of `Raster N`.

### Validation Run

- `flutter analyze`: no issues found.
- `flutter test -r compact test/shared/engine/engine_service_test.dart test/features/timeline/application/timeline_panel_controller_test.dart test/features/editor_shell/application/top_menu_controller_test.dart`: passed.
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"`: passed.
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && out\build\x64-debug-tests\tests\engine_core_tests.exe --gtest_filter=ProjectIoTest.*:EngineStatusTest.*"`: `16/16` tests passed.
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests && ctest --preset x64-debug-tests --output-on-failure"`: `253/253` tests passed.
- `flutter build windows --debug`: passed.
- `flutter test -r compact`: failed in existing right-panel/rebuild scroll helper tests before assertions (`scrollUntilVisible` could not find a scrollable). Targeted phase 8 Dart tests passed.

### Verification

- [x] Native full CTest passes.
- [x] Flutter analyze passes.
- [ ] Flutter tests pass. Full suite currently fails in unrelated right-panel/rebuild scroll helper tests.
- [x] Windows debug build succeeds.

## Audit Gap Close-Out

Status: Completed on 2026-05-19.

The earlier Phase 6-8 completion notes are superseded by this close-out entry. The audit found that native implementation was mostly complete, but Flutter UI/test health and a few bridge/native cleanup items were not actually finished. This pass closed those gaps:

- Fixed the right-panel/rebuild scroll tests by targeting the brush properties panel's own scroll view.
- Added fixed exposure length editing, pre-behavior controls, and native-backed onion skin controls to the timeline command strip.
- Extended Dart, Windows host parsing, C ABI, and renderer exposure options so `preBehavior` and `postBehavior` both flow from Flutter to native state.
- Extended native timeline snapshots with onion skin settings so Flutter reflects native truth instead of hidden duplicate UI state.
- Added exposure span coalescing after range replacement and hold insertion, including adjacent blank spans.
- Retired the touched compatibility names: `DrawingId` is now `uint64_t`, the `RasterFrameExposure` alias is gone, active payload wrapper helpers were removed, and touched runtime/test paths now use drawing terminology.
- Bumped project IO to store `DrawingId` as `uint64_t`.

### Validation Run

- `flutter analyze`: no issues found.
- `flutter test -r compact`: `242/242` tests passed.
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"`: passed.
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`: `257/257` tests passed.

### Verification

- [x] Native full CTest passes.
- [x] Flutter analyze passes.
- [x] Flutter tests pass.
- [x] Timeline fixed exposure length is editable.
- [x] Timeline pre-behavior is editable.
- [x] Timeline onion skin controls call native settings and refresh from native snapshots.
- [x] Exposure span edits coalesce adjacent equal drawing/blank spans.
- [x] Drawing ids support values beyond `uint32_t`.

## Open Decisions

- Whether to rename `RasterLayer` to `PaintLayer` in C++ during Phase 8 or keep `RasterLayer` as the raster-backed layer metadata name.
- Whether `Insert Hold Frame` shifts later spans or only extends the current span in MVP. The plan assumes insert semantics: extend current span and shift later spans right.
- Whether onion skin should support all visible paint layers in v1. MVP scope is active paint layer only.

## Final Acceptance

- [x] Scrub creates no drawings.
- [x] User can create and edit multiple independent drawings on one paint layer.
- [x] Exposure spans visibly hold drawings over multiple frames.
- [x] Duplicate linked drawing shares edits.
- [x] Onion skin defaults to distinct drawings.
- [x] Timeline shows native exposure truth.
- [x] Frame cache reuses unchanged frames.
- [x] Save/load preserves the animation.
