# Paint Layer Animation, Onion Skin, And Frame Cache Plan

## Purpose

Implement real frame-by-frame animation for paint/raster layers:

- A paint layer resolves the visible drawing from an exposure track.
- Drawings are durable image payloads stored separately from exposure timing.
- Scrubbing the timeline changes the active frame without creating drawings.
- Painting on an empty frame creates a drawing according to the selected exposure creation policy.
- Timeline commands create blank frames, duplicate drawings, linked duplicates, holds, and cleared exposures.
- Onion skin samples useful neighboring drawings, not repeated held frames by default.
- Frame cache reuses rendered composition frames during scrub/playback and invalidates honestly when drawings, exposures, settings, or layer state change.

This plan focuses on the current codebase shape. The native storage/runtime names remain `RasterLayer`, `RasterLayerRuntimeTable`, and `PaintLayerRuntime`; exposure timing now uses `ExposureSpan` and `DrawingId` rather than the retired `RasterFrameExposure` / payload-wrapper naming. The target product concept is `PaintLayer` and `Drawing`. Rename only when the phase explicitly calls for it; otherwise migrate behavior first and avoid broad cosmetic churn.

## Current Baseline

Native state already has useful seams:

- `RasterLayer` stores per-layer raster timing metadata in `EngineCore/include/project/layer.h`.
- `PaintLayerRuntime` stores one drawing payload's GPU/paint state in `EngineCore/include/rendering/paint_layer_runtime.h`.
- `RasterLayerRuntimeTable` binds `(composition_id, layer_id, payload_id)` to paint runtimes in `EngineCore/include/rendering/raster_layer_runtime.h`.
- `CompositionRenderer` resolves a payload per frame, renders layers, and overlays onion skins in `EngineCore/src/rendering/composition_renderer.cpp`.
- `FrameCache` exists as an LRU composition-preview cache in `EngineCore/include/rendering/frame_cache.h` and `EngineCore/src/rendering/frame_cache.cpp`.
- `Renderer::setActiveFrame(FrameTime)` exists, but no C ABI / Dart bridge method exposes it yet.

Historical baseline blockers:

- The retired `RasterFrameExposure` model was a point exposure (`frame_index -> payload_id`) instead of a span (`start, length, drawing_id`).
- The retired `RasterExposureMode::DuplicateOnCreate` mode conflicted with explicit duplicate commands.
- `Renderer::setActiveFrame()` can allocate/edit payload state while merely changing frames. Scrub must be read-only.
- Onion skin currently samples explicit frame keys only, so held drawings are skipped in one mode and repeated drawings are not handled as first-class policy.
- Onion overlays are composited after the current layer and without a proper layer-transform-aware tint pass.
- Flutter timeline UI is mostly static: no active frame, frame ruler interaction, exposure blocks, or frame commands.
- Bridge layer has layer commands but no active-frame, exposure command, onion settings, or exposure-query surface.

## Target Native Model

Use exposure spans and drawing ids:

```cpp
using FrameIndex = std::int64_t;
using DrawingId = std::uint64_t;

constexpr DrawingId kInvalidDrawingId =
    (std::numeric_limits<DrawingId>::max)();

struct ExposureSpan {
    FrameIndex start = 0;
    FrameIndex length = 1;
    DrawingId drawing_id = kInvalidDrawingId;
};

enum class PrePostBehavior : std::uint8_t {
    None = 0u,
    Hold = 1u,
    Loop = 2u,
    PingPong = 3u,
};

enum class ExposureCreationMode : std::uint8_t {
    HoldUntilNext = 0u,
    SingleFrame = 1u,
    FixedExposure = 2u,
};

enum class OnionSkinSampling : std::uint8_t {
    ByTimelineFrame = 0u,
    ByDistinctDrawing = 1u,
};
```

For compatibility with current code, `DrawingId` maps to the current `payload_id` concept. The first implementation can keep `RasterLayer` as the owning struct while replacing its exposure fields:

```cpp
struct RasterLayer {
    std::uint32_t layer_id = 0u;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    ExposureCreationMode creation_mode = ExposureCreationMode::HoldUntilNext;
    std::uint32_t fixed_exposure_length = 2u;
    PrePostBehavior pre_behavior = PrePostBehavior::None;
    PrePostBehavior post_behavior = PrePostBehavior::None;
    std::uint64_t drawing_token = 1u;
    std::vector<ExposureSpan> exposures;
};
```

Do not store a per-frame image array. Sort spans by `start`; keep them non-overlapping; allow explicit blank spans with `drawing_id == kInvalidDrawingId`.

## Resolver Rules

Add pure, non-GL resolver/edit helpers near `project_document`:

- `find_exposure_span(layer, frame)` returns the span containing `frame`.
- `resolve_drawing_for_frame(layer, frame)` returns `{drawing_id, source_span_index, state}`.
- `resolve_drawing_for_onion(layer, frame, settings, direction, offset)` supports both timeline-frame and distinct-drawing sampling.
- `ensure_drawing_for_paint_edit(document, composition_id, layer_id, frame, mode)` creates a drawing only when painting into an empty/unexposed frame.
- `create_blank_exposure(...)`, `duplicate_drawing_at_frame(...)`, `duplicate_linked_drawing_at_frame(...)`, `insert_hold_frame(...)`, and `clear_exposure(...)` mutate spans explicitly.

Important behavior:

- `setActiveFrame` must not create, duplicate, or clear drawings.
- Painting an existing held drawing edits that drawing.
- Painting a blank/unexposed frame creates a new drawing with the layer's `ExposureCreationMode`.
- `HoldUntilNext` creates a span from active frame to next exposure boundary, or composition end.
- `SingleFrame` creates length `1`.
- `FixedExposure` creates `fixed_exposure_length`, clamped before the next exposure and composition end.
- `Duplicate Drawing` creates a new independent drawing, copying pixels from the resolved source drawing.
- `Duplicate Linked Drawing` creates a new exposure span that reuses the source `DrawingId`.
- `Create Blank Frame` creates a new independent empty drawing span at the active frame.
- `Clear Exposure` creates or changes an exposure span to `kInvalidDrawingId`.
- `Insert Hold Frame` extends the resolved span by one frame and shifts later spans right if the command is an insert, not a trim.

## Onion Skin Rules

Default paint-layer onion skin sampling should be `ByDistinctDrawing`.

For a track:

```text
Frame:   0 1 2 3 4 5 6 7
Drawing: A A A A B B C C
```

At frame `4`:

- `ByTimelineFrame`: previous resolves `A`, next resolves `B`; skip same drawing as current unless a future setting says otherwise.
- `ByDistinctDrawing`: previous resolves `A`, next resolves `C`.

Implementation requirements:

- Add `OnionSkinSettings::sampling`.
- Add optional `OnionSkinSettings::include_current_drawing_neighbors` only if tests prove ambiguity; default false.
- Collect drawing ids, not frame indices, for the active paint layer first.
- MVP scope: onion skin only for the active raster/paint layer. Add "all visible paint layers" later if needed.
- Composite onion skins before the current drawing for the same layer, so the current cel remains dominant.
- Use layer transform and opacity. Either extend `OnionSkinPass` to accept `LayerCompositeState`, or add a tint/opacity mode to `LayerCompositePass`; do not keep fullscreen-only overlay as the final behavior.
- Keep previous and next tint/opacity from `Composition::onion_skin`.

## Frame Cache Rules

Use the existing `FrameCache` instead of introducing a second cache.

MVP cache behavior:

- Cache full composition preview frames by `(composition_id, frame_index, output size, quality, composition settings revision, layer stack revision, onion settings revision)`.
- Include exposure spans and drawing ids in the layer-stack revision.
- Include drawing content revisions through each layer's `content_revision` / drawing token.
- Bypass cache while the active drawing is live-editing, same as current behavior.
- On paint commit, invalidate the active composition and parent compositions. For MVP, invalidating the whole composition is acceptable.
- On exposure-only edits, invalidate the active composition and parents.
- On active-frame scrub, do not invalidate cache.

Second pass cache behavior:

- Add frame-range invalidation after spans are stable.
- Let exposure edits invalidate only affected frame ranges.
- Keep cache entry count small and visible through debug metrics before increasing memory budget.

## Bridge Surface

Prefer direct lifecycle methods and versioned C ABI structs. Do not use generic command maps for frame editing.

Add native C ABI functions:

- `engine_set_active_frame(handle, composition_id, frame_index)`
- `engine_get_timeline_exposures(handle, composition_id, list, layers, exposures, capacities)` or a simpler two-call per-layer query if the Windows host stays easier to keep boring.
- `engine_set_onion_skin_settings(handle, composition_id, settings)`
- `engine_set_paint_layer_exposure_options(handle, composition_id, layer_id, options)`
- `engine_create_blank_frame(handle, composition_id, layer_id, frame_index)`
- `engine_duplicate_drawing(handle, composition_id, layer_id, frame_index)`
- `engine_duplicate_linked_drawing(handle, composition_id, layer_id, frame_index)`
- `engine_insert_hold_frame(handle, composition_id, layer_id, frame_index)`
- `engine_clear_exposure(handle, composition_id, layer_id, frame_index)`

Add Dart `EngineService` methods with the same semantic names. Host glue in `windows/runner/engine_plugin.cpp` should parse fields once and return typed status/errors.

Timeline query can be intentionally small:

- composition id
- active frame
- duration frames
- active layer id
- layer summaries already available today
- per raster layer:
  - layer id
  - creation mode
  - fixed exposure length
  - pre/post behavior
  - exposure count
  - spans `{start, length, drawingId, isBlank}`

## Flutter Timeline State

Extend `TimelinePanelState` conservatively:

- `activeFrame`
- `durationFrames`
- `fpsNumerator`
- `fpsDenominator`
- `pixelsPerFrame`
- `exposuresByLayerId`
- selected exposure/frame range if needed
- onion settings if controlled from timeline

Riverpod discipline:

- Timeline root should not watch all editor state.
- Ruler/playhead watches only active frame, duration, zoom.
- A track row watches only its layer and exposures for that layer.
- Hover, drag preview, marquee selection, and context-menu open state stay local.
- Scrubbing should throttle/debounce platform calls only if needed; active frame is editor-significant state and belongs in the timeline controller.

## User Workflow

MVP workflow to make animation:

1. Create or select a raster/paint layer.
2. Timeline shows exposure blocks for that layer.
3. Scrub or click a frame. This calls `setActiveFrame`; no drawing is created.
4. If the frame resolves to a drawing, painting edits that drawing.
5. If the frame is empty, first brush stroke creates a drawing using:
   - Hold until next drawing
   - One frame only
   - Hold for N frames
6. User can run commands:
   - Create Blank Frame
   - Duplicate Drawing
   - Duplicate Linked Drawing
   - Insert Hold Frame
   - Clear Exposure
7. Onion skin defaults to distinct drawings, with previous/next tint and opacity.
8. Playback/scrub uses cached composition frames when valid.

## Phases

### Phase 1: Pure Exposure Span Model

Boundary: `EngineCore/include/project`, `EngineCore/src/project`, native core tests.

Work:

- Add `FrameIndex`, `DrawingId`, `ExposureSpan`, `PrePostBehavior`, `ExposureCreationMode`, and `OnionSkinSampling`.
- Replace point exposure resolver logic with span resolver logic.
- Keep current `RasterLayer` name initially; rename only after behavior stabilizes.
- Convert current first layer creation from `{active_frame, payload}` to one span.
- Remove `RasterExposureMode::DuplicateOnCreate` from new logic; keep bridge constant only temporarily if needed for backward compile compatibility.
- Add schema validation:
  - spans sorted by `start`
  - `length > 0`
  - no overlap
  - span start/end within composition duration
  - drawing ids unique only when independent; linked spans may share drawing ids

Tests:

- Resolve inside span.
- Resolve explicit blank span.
- Before/after range with `None`, `Hold`, `Loop`, and `PingPong`.
- Held drawing resolves across span length.
- Linked spans resolve same drawing id.
- Invalid overlapping spans rejected.

### Phase 2: Drawing Runtime Binding Migration

Boundary: `RasterLayerRuntimeTable`, project runtime payload IO, paint runtime tests.

Work:

- Migrate runtime keys from `payload_id` to `DrawingId`.
- Count unique non-invalid drawing ids across exposure spans.
- Rebuild runtime table by unique drawing id, not exposure count.
- Save/load drawing payload files by drawing id.
- Add drawing content revision/token where the cache can see it.
- Keep CPU/GPU payload IO isolated from timeline editing logic.

Tests:

- Two linked exposure spans create one runtime binding.
- Two duplicate independent drawings create two runtime bindings.
- Blank spans create no runtime binding.
- Save/load preserves exposure spans and drawing payloads.
- Context restore still recreates drawing runtimes.

### Phase 3: Read-Only Frame Scrub

Boundary: `Renderer::setActiveFrame`, C ABI, Windows plugin, Dart `EngineService`.

Work:

- Change `Renderer::setActiveFrame` so it only changes active frame, resets edit preview, and requests render.
- Remove drawing allocation/duplication from active-frame changes.
- Add `engine_set_active_frame`.
- Add Windows lifecycle `setActiveFrame`.
- Add Dart `EngineService.setActiveFrame(...)`.
- Update timeline controller to store active frame and call service.

Tests:

- Calling set active frame does not change exposure count or drawing count.
- Scrubbing to blank frame renders transparent/default for that layer.
- Scrubbing to held span renders held drawing.
- Dart service sends typed payload and surfaces native failure.

### Phase 4: Paint-On-Blank And Explicit Frame Commands

Boundary: document edit helpers, renderer command methods, bridge commands, timeline controller.

Work:

- Move drawing creation into first paint/edit path when resolved drawing is invalid.
- Add command helpers:
  - create blank frame
  - duplicate drawing
  - duplicate linked drawing
  - insert hold frame
  - clear exposure
- Add renderer methods that wrap document mutation, runtime allocation/copy, cache invalidation, and frame request.
- For duplicate drawing, copy pixels through `PaintLayerRuntime::exportSrgbRgba8` / `importSrgbRgba8` initially. Optimize later only after workflow works.
- Add bridge and Dart service methods.

Tests:

- First stroke on blank frame creates span based on layer creation mode.
- Create blank frame creates empty runtime and selects/resolves it.
- Duplicate drawing copies pixels and edits independently.
- Duplicate linked drawing shares drawing id and edits both linked exposures.
- Insert hold extends exposure correctly.
- Clear exposure produces transparent frame.
- Commands invalidate cache and request render.

### Phase 5: Onion Skin Resolver And Pass Fix

Boundary: `OnionSkinSettings`, `CompositionRenderer`, `OnionSkinPass` / `LayerCompositePass`, native tests.

Work:

- Add `OnionSkinSampling`.
- Implement timeline-frame and distinct-drawing neighbor collection.
- Skip duplicate/current drawing ids by default.
- Restrict MVP onion skin to the active paint layer.
- Composite onion skins before current drawing for that layer.
- Make onion pass transform-aware. Preferred simple route: add a tinted raster composite path that uses `LayerCompositeState`.
- Keep existing tint/opacity settings.
- Add bridge commands for onion settings.

Tests:

- Distinct-drawing sampling on `A A A A B B C C` returns useful neighbors.
- Timeline-frame sampling returns immediate resolved neighboring frames without repeated current drawing unless configured.
- Onion disabled produces no overlay.
- Previous and next use different tint/opacity.
- Transformed layer onion overlay aligns with current drawing transform.

### Phase 6: Timeline UI And Workflow

Boundary: `lib/features/timeline`, `lib/shared/engine`, widget tests.

Work:

- Replace static timeline area with:
  - frame ruler
  - playhead
  - scroll/zoom basis
  - per-layer exposure blocks
  - current frame indicator
- Add click/drag scrub to `TimelinePanelController.setActiveFrame`.
- Add small command surface for selected raster layer/frame:
  - Create Blank Frame
  - Duplicate Drawing
  - Duplicate Linked Drawing
  - Insert Hold Frame
  - Clear Exposure
- Add exposure creation mode control:
  - Hold until next drawing
  - One frame only
  - Hold for N frames
- Add post-behavior control:
  - Nothing
  - Hold
  - Loop
  - Ping-Pong
- Keep track-name panel narrow watches intact.

Tests:

- Ruler scrub updates only active-frame dependent widgets.
- Exposure command calls the expected engine service method.
- Exposure blocks render for spans and blank spans.
- Active layer/raster-only command enablement works.
- Rebuild regression test for timeline scrub avoids dirtying toolbar/right panel.

### Phase 7: Frame Cache Playback MVP

Boundary: frame cache, renderer active frame loop, timeline playback control.

Work:

- Use existing `FrameCache` for scrub/playback frames.
- Add play/pause in timeline controller with a timer or ticker on Flutter side for MVP.
- Each playback tick sets active frame; native render uses cache if available.
- Keep full-composition invalidation first.
- Add debug counters or logs for cache hit/miss if easy.
- Add "clear preview cache" only after cache behavior is visible and useful.

Tests:

- Rendering same unchanged frame hits cache.
- Frame index mismatch misses cache.
- Exposure edit invalidates cached frames.
- Paint commit invalidates cache.
- Onion settings change invalidates cache.
- Playback wraps/clamps according to work-area decision.

### Phase 8: Save/Load, Compatibility, And Cleanup

Boundary: project IO, old enum names, docs, tests.

Work:

- Update project IO validation for spans and drawing ids.
- Because the app is pre-production, do not build broad legacy importers. If old point exposures appear in local test data, convert them with one small loader path or regenerate fixtures.
- Remove stale `ExactFrame` / `DuplicateOnCreate` wording from Dart and C++ once bridge callers are migrated.
- Rename user-facing "Raster" to "Paint" where appropriate, but avoid a giant type rename unless it clarifies code touched by this feature.
- Refresh docs and project index.

Tests:

- Save/load project with held spans, blank spans, duplicate drawings, and linked drawings.
- Corrupt overlapping spans fail load.
- Old generated test projects are regenerated or explicitly converted.

## Suggested Validation Commands

Native:

```cmd
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
```

Flutter:

```bash
dart run build_runner build --delete-conflicting-outputs
flutter analyze
flutter test -r compact
flutter build windows --debug
```

Targeted tests to add early:

- `EngineCore/tests/paint_exposure_resolver_test.cpp`
- `EngineCore/tests/paint_frame_command_test.cpp`
- `EngineCore/tests/onion_skin_test.cpp` expansion
- `EngineCore/tests/frame_cache_test.cpp` expansion
- `test/features/timeline/application/timeline_panel_controller_test.dart` expansion
- `test/features/timeline/presentation/timeline_panel_widget_test.dart` expansion

## Completion Criteria

- Scrubbing frames never creates drawings.
- User can create at least three independent paint drawings on one layer and scrub between them.
- Held exposure works: drawing A can cover frames `0..3`, drawing B can cover `4..5`, etc.
- User can create blank, duplicate, linked duplicate, hold, and cleared exposure from the timeline.
- Onion skin can show previous/next distinct drawings around a held current drawing.
- Timeline displays exposure spans and playhead state from native truth.
- Frame cache reuses unchanged rendered frames and invalidates after paint/exposure/onion/layer changes.
- Save/load preserves spans, linked drawings, blank exposures, active frame, and onion settings.
