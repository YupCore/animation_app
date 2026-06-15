# Mask System Implementation Plan

## Goal

Add a real mask system without turning the current blend/composite path into a pile of special cases.

Immediate product target:

- Raster-only mask sources in the first shipped version.
- Mask sources come from existing layer content, not a fake temporary payload format.
- Later vector layers plug into the same mask contract instead of creating a second mask architecture.

## Important Current Findings

Current codebase shape says:

- `EngineCore/include/project/layer.h`
  - `Layer` has no mask ownership or mask-source metadata today.
  - `LayerKind` is `Raster`, `Media`, `Composition`, `Audio`; there is no dedicated mask kind.
- `EngineCore/src/project/renderer_project_session_snapshot.cpp`
  - `EngineLayerSummary` and `EngineCompositionTimeline` expose no mask data to Flutter.
- `EngineCore/src/rendering/composition/composition_renderer.cpp`
  - Per-layer render already resolves source content, runs post-processing, then composites into the parent composition.
- `EngineCore/include/rendering/composition/layer_post_processor.h`
  - There is already a layer-level post-process stage between source rendering and parent composition composite.
- `EngineCore/src/rendering/composition/layer_composite_pass.cpp`
  - The compositor already samples both source and destination and works in a shader-based straight-alpha pipeline.
- `EngineCore/src/project/project_document.cpp`
  - Composition-layer reference creation and cycle validation already show the pattern for explicit source references.
- `lib/features/timeline/application/timeline_panel_refresh_actions.dart`
  - Flutter layer/timeline state already refreshes from `getCompositionLayers()` and `getCompositionTimeline()`.

User note that matters:

- The current `Lighten` + black-underlay trick proves the render stack already has enough shader/composite primitives to fake a mask.
- Treat that as evidence for implementation reuse, not as the product contract.
- Do not ship “masking” as a magic blend-mode recipe.

## Intended Final Contract

This should be the target contract from the start.

### Layer ownership

Each target layer owns an ordered mask stack:

```text
Layer
  -> masks: List<LayerMaskSlot>
```

Each `LayerMaskSlot` should carry at least:

- `source_layer_id`
- `enabled`
- `inverted`
- `opacity`
- `feather_radius`

Do not create a new top-level project mask registry. Mask ownership belongs on the target layer.

### Source-layer rule

Phase 1 through Phase 3:

- Supported mask source kind: `Raster` only.
- Source layer and target layer must live in the same composition.
- Source layer cannot target itself.
- A source layer assigned as a mask is treated as a mask source first, not as an ordinary visible layer in the main layer stack.

Pragmatic Phase 1 restriction:

- One source layer can belong to at most one target mask stack.

That keeps render skipping, selection semantics, and undo simpler. If reuse becomes a real product need later, relax it deliberately.

### Render contract

Masking should happen at the layer boundary, not as a special parent-composite blend mode.

Target layer flow:

```text
resolve layer source
-> run existing layer post-process/effect path
-> resolve ordered mask coverage from mask source layers
-> apply mask coverage to target layer framebuffer
-> composite masked target into parent composition
```

That keeps masks compatible with:

- Raster layers now
- Composition/media/vector-backed layers later
- Existing parent composition blend modes
- Existing frame-cache ownership

### Flutter contract

Flutter should receive explicit mask metadata from the same snapshot channels it already uses for layers/timeline.

Do not add ad hoc widget-to-channel calls.

Use:

- `EngineLayerSnapshot` for layer summary mask metadata
- `EngineCompositionTimelineSnapshot` for mask order/animation-related mask data if needed
- typed `EngineService` methods for all mutations

## Non-Goals

Do not do these in the first pass:

- No “mask = special blend mode” feature.
- No separate mask project format parallel to layer serialization.
- No dedicated `MaskLayer` layer kind unless existing kinds truly fail.
- No generic bridge command router.
- No vector mask implementation mixed into the raster-first ship phase.
- No attempt to mimic every After Effects mask mode on day one.

## Phase 1 — Foundation And Single Raster Mask

### Objective

Ship one real raster mask per target layer, end to end, with minimal but usable UI.

### Scope

Native model:

- Add `LayerMaskSlot` to `Layer` in `EngineCore/include/project/layer.h`.
- Serialize it with the layer. No separate mask document.
- Add document helpers in `EngineCore/include/project/project_document.h` and `EngineCore/src/project/project_document.cpp` for:
  - add mask
  - remove mask
  - set mask enabled
  - set mask inverted
  - set mask opacity
  - validate raster-only source assignment
  - prevent self-reference
  - prevent one raster source from being both visible content and mask-owned in ambiguous ways

Snapshot and bridge:

- Extend `EngineLayerSummary` and Dart `EngineLayerSnapshot` with minimal summary fields:
  - `mask_count`
  - `is_mask_source`
  - `mask_target_layer_id` or equivalent source-ownership field
- Add detailed mask-slot payload to the timeline/layer snapshot path.
- Add typed `EngineService` methods and matching host/native entrypoints for mask mutation commands.

Renderer:

- Add a dedicated mask-apply stage instead of encoding masks in blend modes.
- Reuse current framebuffer/shader infrastructure.
- Preferred owner: a new focused mask pass adjacent to `LayerPostProcessor`, not new logic smeared across `CompositionRenderer`.
- Resolve source raster layer output into single-channel coverage and apply it to the target layer framebuffer before parent composite.

Flutter:

- Minimal UI in timeline layer controls.
- Do not hide this in tool properties. Mask ownership is a layer relationship, not a brush/tool setting.
- Allow:
  - assign selected raster layer as mask to active layer
  - remove mask
  - toggle enabled
  - toggle invert
  - change opacity

### Exit Criteria

Agents must satisfy all of these:

- A target layer can own exactly one raster mask and it survives save/load.
- Mask source assignment is explicit in the project model; no blend-mode hack required.
- A raster layer used as a mask no longer double-renders as normal visible content.
- `getCompositionLayers()` / Dart snapshots expose enough mask metadata for UI refresh without extra polling.
- Native tests prove masked output is correct when:
  - source mask is opaque white
  - source mask is black/transparent
  - source mask is inverted
  - target layer is transformed
- Flutter/controller tests prove:
  - assign/remove/toggle commands refresh state correctly
  - undo/redo works for all mask mutations
- Validation passes:
  - `flutter analyze`
  - targeted timeline and engine tests
  - native render contract tests for masked composite behavior

## Phase 2 — Ordered Raster Mask Stack

### Objective

Generalize the Phase 1 single-mask path into the real ordered mask stack contract.

### Scope

Model:

- Lift Phase 1 UI limits from one mask to ordered `List<LayerMaskSlot>`.
- Add reorder support and stable slot identity.

Renderer:

- Compose multiple raster mask sources into one coverage result in mask-stack order.
- Pick one combine rule for this phase and document it clearly.

Recommended Phase 2 combine rule:

- Ordered multiply/intersect of coverage

Do not add five combine modes at once.

Flutter:

- Show mask rows under the target layer or in a dedicated mask subsection tied to the active layer.
- Support:
  - add raster mask
  - remove mask
  - reorder mask slots
  - enable/disable
  - invert
  - opacity

Undo/cache:

- Make frame-cache invalidation include both target-layer revisions and mask-source revisions.
- Make source-layer edits republish the masked result through existing presentation events.

### Exit Criteria

Agents must satisfy all of these:

- A layer can own multiple raster masks with stable order.
- Reordering masks changes rendered output deterministically.
- Cache keys invalidate when:
  - mask order changes
  - mask source content changes
  - mask params change
  - target layer transform/content/effects change
- Timeline/controller tests cover add/remove/reorder for multi-mask stacks.
- Native tests cover two-mask ordering and revision invalidation.
- Save/load round-trips multi-mask stacks exactly.

## Phase 3 — Production Polish And Render Correctness

### Objective

Make raster masks production-usable instead of merely wired.

### Scope

Rendering and quality:

- Add feather.
- Add mask opacity polish and consistent straight-alpha handling.
- Verify interaction with existing effects, thumbnails, preview, and export.

UI:

- Clear visual indication that a layer is acting as a mask source.
- Prevent invalid drag/drop or invalid assignment at the UI layer before native rejection.
- Improve discoverability without polluting the main tool-properties sidebar.

Pipeline correctness:

- Confirm thumbnails and exports match viewport rendering for masked targets.
- Confirm masked compositions survive precompose usage cleanly.

### Exit Criteria

Agents must satisfy all of these:

- Feathered raster masks render correctly in viewport and export.
- Raster payload thumbnail refreshes happen from the same real presentation-event path when masked content changes.
- Precompose/composition-layer usage does not break mask ownership or render skipping.
- Widget tests cover visible mask-source state and invalid-assignment guards.
- Native GL tests cover feathered edge behavior and export parity cases.

## Phase 4 — Vector Mask Plug-In

### Objective

Add vector layers as another mask source producer without changing the target-layer mask contract.

### Scope

Model:

- Keep `LayerMaskSlot`.
- Widen source validation from `Raster` to `Raster | Vector`.
- Do not add a second target-layer mask schema.

Renderer:

- Add a vector-mask coverage producer that emits the same mask coverage contract Phase 1 and 2 use.
- Plug it into the same mask-apply stage.

Flutter:

- UI should already understand “mask source layer” as a role.
- Extend picker/validation to allow vector layers.

### Exit Criteria

Agents must satisfy all of these:

- Vector masks use the same target-layer mask stack model.
- No duplicate mask path exists in save/load, bridge, or Flutter state.
- Raster and vector masks can coexist in one ordered stack.
- Native tests cover raster-only, vector-only, and mixed-stack cases.

## File Map For Agents

Most likely owners for the work:

Native model and serialization:

- `EngineCore/include/project/layer.h`
- `EngineCore/include/project/project_document.h`
- `EngineCore/src/project/project_document.cpp`
- `EngineCore/src/project/renderer_project_session_snapshot.cpp`

Bridge:

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_layer_snapshot.dart`
- `lib/shared/engine/engine_timeline_snapshot.dart`
- `lib/shared/engine/engine_service.dart`

Renderer:

- `EngineCore/include/rendering/composition/layer_post_processor.h`
- `EngineCore/src/rendering/composition/layer_post_processor.cpp`
- `EngineCore/src/rendering/composition/composition_renderer.cpp`
- `EngineCore/src/rendering/composition/layer_composite_pass.cpp`
- `EngineCore/assets/shaders/layer_composite.frag`

Flutter/editor UI:

- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/application/timeline_panel_layer_actions.dart`
- `lib/features/timeline/application/timeline_panel_refresh_actions.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`

## Validation Matrix

For every phase, run the smallest honest set of checks.

Flutter:

```bash
flutter analyze
flutter test -r compact test/shared/engine
flutter test -r compact test/features/timeline/application
flutter test -r compact test/features/timeline/presentation
```

Native:

```bash
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_render_contract_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_low_level_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"
```

## Recommended First Implementation Decision

If one decision needs to be locked immediately, lock this one:

- Real mask system = target-layer-owned ordered mask slots
- First supported source kind = raster layer
- Render integration point = layer boundary before parent composition composite

That decision matches the current codebase far better than:

- a fake blend-mode feature
- a separate mask document
- a new mask-only layer kind
- or a Flutter-owned compositing policy
