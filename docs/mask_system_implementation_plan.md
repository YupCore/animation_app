# Mask System Implementation Plan

## Goal

Add a real mask system without turning the current blend/composite path into a pile of special cases.

Immediate product target:

- Raster-only mask sources in the first shipped version.
- Mask sources come from existing layer content, not a fake temporary payload format.
- Later vector layers plug into the same mask contract instead of creating a second mask architecture.

Planning rule for this document:

- Phases stay narrow.
- One agent should usually own one phase, or at most two adjacent phases.
- No phase should require deep simultaneous changes across native model, bridge, renderer, Flutter UI, and tests unless earlier phases already reduced uncertainty.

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

Phase 1 through Phase 9:

- Supported mask source kind: `Raster` only.
- Source layer and target layer must live in the same composition.
- Source layer cannot target itself.
- A source layer assigned as a mask is treated as a mask source first, not as an ordinary visible layer in the main layer stack.

Pragmatic early restriction:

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
- `EngineCompositionTimelineSnapshot` for mask order or animation-related mask data if needed
- typed `EngineService` methods for all mutations

## Non-Goals

Do not do these in the first pass:

- No “mask = special blend mode” feature.
- No separate mask project format parallel to layer serialization.
- No dedicated `MaskLayer` layer kind unless existing kinds truly fail.
- No generic bridge command router.
- No vector mask implementation mixed into the raster-first ship phase.
- No attempt to mimic every After Effects mask mode on day one.

## Phase 1 — Contract Lock And Seams

### Objective

Lock architecture. Remove guesswork for later agents.

### Scope

- Confirm one contract in docs and local code comments where needed:
  - target layer owns ordered mask slots
  - raster-only source support first
  - no dedicated `MaskLayer`
  - mask apply occurs at layer boundary before parent composite
- Identify exact owners for:
  - project model
  - snapshot export
  - mask-apply render pass
  - Flutter timeline presentation
- Add tiny seam comments or TODOs only if needed to mark correct insertion points.
- No behavior change.
- No bridge change.
- No UI.

### Exit Criteria

Agents must satisfy all of these:

- This document remains source of truth for mask architecture.
- Codebase has no local comment or helper implying “mask = blend mode trick” as intended product design.
- Later agents can name one native model owner, one render insertion point, and one Flutter owner without re-auditing whole repo.

## Phase 2 — Native Model: Single Mask Ownership

### Objective

Add single-mask ownership to project model and persistence only.

### Scope

- Add `LayerMaskSlot` to `Layer` in `EngineCore/include/project/layer.h`.
- Start with single-slot behavior, even if storage shape is already future-proofed for stack form.
- Serialize it with the layer. No separate mask document.
- Add document helpers in `EngineCore/include/project/project_document.h` and `EngineCore/src/project/project_document.cpp` for:
  - add mask
  - remove mask
  - set mask enabled
  - set mask inverted
  - set mask opacity
  - validate raster-only source assignment
  - prevent self-reference
  - prevent ambiguous “visible layer plus mask source” ownership
- No snapshot export yet.
- No renderer change yet.

### Exit Criteria

Agents must satisfy all of these:

- A target layer can own exactly one raster mask in native model state.
- Mask assignment survives save/load exactly.
- Invalid assignments fail at `ProjectDocument` boundary.
- Native tests cover add/remove/save/load/validation for single-mask ownership.

## Phase 3 — Snapshot Read Path

### Objective

Expose single-mask metadata to Flutter read models. No mutation yet.

### Scope

- Extend `EngineLayerSummary` and Dart `EngineLayerSnapshot` with minimal summary fields:
  - `mask_count`
  - `is_mask_source`
  - `mask_target_layer_id` or equivalent source-ownership field
- Add detailed single-mask payload to timeline or layer snapshot path.
- Update Dart decode for new snapshot fields.
- Keep refresh path on `getCompositionLayers()` and `getCompositionTimeline()`.
- No mutation commands yet.
- No renderer change yet.

### Exit Criteria

Agents must satisfy all of these:

- Flutter can observe mask ownership from normal refresh snapshots.
- No ad hoc widget-to-channel request is needed to inspect masks.
- Snapshot tests cover empty-mask and single-mask cases.
- Save/load plus snapshot export agree on same mask state.

## Phase 4 — Mutation Bridge

### Objective

Wire typed mutation commands from Flutter to native model.

### Scope

- Add typed `EngineService` methods for:
  - assign mask
  - remove mask
  - enable or disable
  - invert
  - set opacity
- Add matching host/native entrypoints in:
  - `windows/runner/engine_plugin.cpp`
  - `EngineCore/include/engine_api.h`
  - `EngineCore/src/engine_api.cpp`
- Keep commands narrow and explicit.
- No visible UI required yet.
- No renderer change yet.

### Exit Criteria

Agents must satisfy all of these:

- Flutter can mutate single-mask state through typed `EngineService` methods only.
- No generic bridge router or one-off channel method was introduced.
- Bridge tests or controller-level tests prove mutation plus refresh path works.

## Phase 5 — Undo/Redo And Controller Plumbing

### Objective

Make single-mask mutations safe in editor state flow before visual ship.

### Scope

- Integrate mask mutations into existing timeline/controller action patterns.
- Ensure undo and redo work for:
  - assign
  - remove
  - enable or disable
  - invert
  - opacity
- Ensure refresh actions use existing snapshot flows.
- Still no broad user-facing UI required.

### Exit Criteria

Agents must satisfy all of these:

- Undo/redo works for every single-mask mutation.
- Controller tests prove assign/remove/toggle flows refresh correctly.
- No duplicate state store was added just for masks.

## Phase 6 — Renderer: Single Raster Mask

### Objective

Make one real raster mask affect rendered output.

### Scope

- Add dedicated mask-apply stage instead of encoding masks in blend modes.
- Reuse current framebuffer and shader infrastructure.
- Preferred owner: focused mask pass adjacent to `LayerPostProcessor`, not logic smeared across `CompositionRenderer`.
- Resolve source raster layer output into single-channel coverage and apply it to target layer framebuffer before parent composite.
- Ensure mask source layer no longer double-renders as ordinary visible content.
- Keep feature limited to one mask per target.

### Exit Criteria

Agents must satisfy all of these:

- A target layer with one raster mask renders correctly in viewport and native tests.
- Mask source assignment is real project and render behavior, not blend-mode trick.
- A raster layer used as mask no longer double-renders as normal visible content.
- Native tests prove masked output is correct when:
  - source mask is opaque white
  - source mask is black or transparent
  - source mask is inverted
  - target layer is transformed

## Phase 7 — Minimal User Surface

### Objective

Expose single-mask workflow in editor UI with smallest honest surface.

### Scope

- Minimal UI in timeline layer controls.
- Do not hide this in tool properties. Mask ownership is layer relationship, not brush or tool setting.
- Allow:
  - assign selected raster layer as mask to active layer
  - remove mask
  - toggle enabled
  - toggle invert
  - change opacity
- Show basic visual state that layer is mask-owned or acting as mask source.
- No multi-mask UI yet.

### Exit Criteria

Agents must satisfy all of these:

- Single-mask workflow is discoverable and usable from timeline UI.
- Invalid assignments are blocked in UI where obvious, then validated again native-side.
- Widget tests cover visible single-mask state.
- `flutter analyze` and targeted timeline tests pass.

## Phase 8 — Data Contract Lift To Ordered Stack

### Objective

Lift single-mask data model into real ordered stack contract first.

### Scope

- Lift native storage from one mask to ordered `List<LayerMaskSlot>`.
- Add stable slot identity.
- Lift snapshot payloads from one mask to ordered stack.
- Add reorder support in native model and bridge.
- Extend undo and redo for stack edits.
- Renderer may remain single-slot temporarily if needed during this phase.

### Exit Criteria

Agents must satisfy all of these:

- Save/load round-trips multi-mask stacks exactly.
- Snapshot payloads expose stable order and identity for mask slots.
- Add/remove/reorder mutations work through bridge and undo/redo.
- Data-layer tests cover multi-mask stack editing even if render is still single-slot.

## Phase 9 — Ordered Stack In Renderer

### Objective

Make ordered raster mask stacks actually render.

### Scope

- Compose multiple raster mask sources into one coverage result in mask-stack order.
- Pick one combine rule for this phase and document it clearly.

Recommended Phase 9 combine rule:

- Ordered multiply or intersect of coverage

Do not add five combine modes at once.

- Make frame-cache invalidation include both target-layer revisions and mask-source revisions.
- Make source-layer edits republish masked result through existing presentation events.

### Exit Criteria

Agents must satisfy all of these:

- A layer can own multiple raster masks with stable order.
- Reordering masks changes rendered output deterministically.
- Cache keys invalidate when:
  - mask order changes
  - mask source content changes
  - mask params change
  - target layer transform/content/effects change
- Native tests cover two-mask ordering and revision invalidation.

## Phase 10 — Ordered Stack UI

### Objective

Expose multi-mask stack editing in editor UI.

### Scope

- Show mask rows under target layer or in dedicated mask subsection tied to active layer.
- Support:
  - add raster mask
  - remove mask
  - reorder mask slots
  - enable or disable
  - invert
  - opacity
- Keep UI dense and local. No sidebar architecture drift.

### Exit Criteria

Agents must satisfy all of these:

- Timeline and controller tests cover add/remove/reorder for multi-mask stacks.
- Multi-mask editing is usable without new ad hoc global state.
- UI ordering matches native render ordering exactly.

## Phase 11 — Production Polish And Render Correctness

### Objective

Make raster masks production-usable instead of merely wired.

### Scope

- Add feather.
- Add mask opacity polish and consistent straight-alpha handling.
- Verify interaction with existing effects, thumbnails, preview, and export.
- Clear visual indication that a layer is acting as mask source.
- Prevent invalid drag/drop or invalid assignment at UI layer before native rejection.
- Improve discoverability without polluting main tool-properties sidebar.
- Confirm thumbnails and exports match viewport rendering for masked targets.
- Confirm masked compositions survive precompose usage cleanly.

### Exit Criteria

Agents must satisfy all of these:

- Feathered raster masks render correctly in viewport and export.
- Raster payload thumbnail refreshes happen from same real presentation-event path when masked content changes.
- Precompose or composition-layer usage does not break mask ownership or render skipping.
- Widget tests cover visible mask-source state and invalid-assignment guards.
- Native GL tests cover feathered edge behavior and export parity cases.

## Phase 12 — Vector Mask Plug-In

### Objective

Add vector layers as another mask source producer without changing target-layer contract.

### Scope

- Keep `LayerMaskSlot`.
- Widen source validation from `Raster` to `Raster | Vector`.
- Do not add second target-layer mask schema.
- Add vector-mask coverage producer that emits same mask coverage contract earlier phases use.
- Plug it into same mask-apply stage.
- Extend picker and validation to allow vector layers.

### Exit Criteria

Agents must satisfy all of these:

- Vector masks use same target-layer mask stack model.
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

Flutter and editor UI:

- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/application/timeline_panel_layer_actions.dart`
- `lib/features/timeline/application/timeline_panel_refresh_actions.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`

## Validation Matrix

For every phase, run smallest honest set of checks.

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

That decision matches current codebase far better than:

- fake blend-mode feature
- separate mask document
- new mask-only layer kind
- Flutter-owned compositing policy
