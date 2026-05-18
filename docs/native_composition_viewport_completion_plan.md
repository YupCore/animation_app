# Single Active Composition, Media, And Bridge Plan

## Purpose

Replace the old multi-viewport composition plan with a simpler After Effects style workflow:

- A project owns many compositions.
- A project has one default composition id. That composition opens by default and is the final render target unless the user changes the default.
- Only one composition is actively shown and edited in the viewport at a time.
- Created compositions exist as project media/resources. Future Flutter UI will list them in the Media tab.
- A composition can be embedded into another composition as a composition layer, but timeline/layer UI wiring is deferred.
- New projects and new compositions start empty. No automatic raster layer.
- Each composition owns its own editable settings.

This plan intentionally deletes the old "many native-backed composition viewports at once" direction. Do not keep multi-viewport code just for compatibility. AnimationAPP is pre-production; prefer removing stale scaffolding over maintaining a legacy path.

## Non-Goals For This Pass

- No Dart/Flutter Media tab UI implementation.
- No drag/drop from Media into timeline.
- No composition settings dialog UI.
- No timeline layer creation UI.
- No export/render queue UI.

Native core and bridge should be shaped so those features can be wired later with direct commands.

## Progress Tracker

Execution status for this plan lives in:

- `docs/native_composition_viewport_progress.md`

Use this plan for intended end-state and phase scope. Use the progress tracker as source of truth for what is already implemented and verified.

## Current State Summary

This section captures baseline intent and known issues at plan authoring time. It may lag behind implementation. Check the progress tracker before starting work.

Already useful:

- `ProjectDocument` has `default_composition_id`, `active_composition_id`, and `active_layer_id`.
- Native can create detached compositions.
- Native can create composition layers and rejects cycles.
- Native renderer can render nested composition layers.
- Save/load preserves detached compositions and composition layers.
- Bridge already exposes create composition, set default composition, create composition layer, set active composition, and set active layer.

Baseline issues resolved by Phases 1-7 and 9:

- Default project creates a raster layer automatically.
- New composition activation requires a raster layer, so empty comps cannot become edit targets.
- Active layer id is global, but layer selection is composition-local.
- Project settings update mutates active composition, not default/root.
- Composition settings are not fully composition-owned.
- Flutter currently has fake composition tab state that guesses native ids.
- Windows host and Dart service contain multi-viewport texture APIs from the old direction.
- The old default texture compatibility path and per-viewport records are now unnecessary unless a single active viewport still uses one record internally.

## Data Model Decisions

### Project

`ProjectDocument` owns:

- `std::vector<Composition> compositions`
- `std::uint32_t default_composition_id`
- `std::uint32_t active_composition_id`

`ProjectDocument` should not own a global `active_layer_id` after the refactor. Active layer belongs on the active composition.

`ProjectSettings` should stop being render truth for size, duration, fps, or background. It may remain as project-level defaults/preferences for new compositions if useful, but the renderer should read composition settings from the composition being rendered.

### Composition

Each `Composition` owns:

- id
- name
- width
- height
- fps numerator/denominator
- duration frames
- background rgba
- active frame
- active layer id, where `0` means no active layer
- layers
- raster layer payload metadata

Do not add a separate runtime settings mirror. If a small `CompositionSettings` struct is introduced, it must be the actual runtime subobject serialized in `Composition`, not a DTO. A direct in-place field set on `Composition` is preferred unless repeated validation makes a small runtime subobject clearer.

### Empty Composition Rule

Root and newly created compositions start with no layers and no raster payloads.

Consequences:

- Rendering an empty comp should produce the comp background.
- Selecting an empty comp as active must succeed.
- Pointer paint into an empty comp should no-op cleanly until a raster layer exists.
- Brush settings commands should return a clear failure or neutral empty result when no active raster layer exists. Do not silently create a layer.

### Active Composition Rule

Only explicit user intent changes active composition:

- double-click media composition
- choose "open composition"
- choose composition tab if tabs remain as single selected viewport UI
- open project default composition on load

Widget build/post-frame work must not change native active composition.

## Planned Native And Bridge Shapes

These are future implementation targets, not new code in this doc patch.

- Add/keep `Composition::active_layer_id`: necessary because active layer is composition-local editor state.
- Remove `ProjectDocument::active_layer_id`: removes stale cross-composition selection state.
- Add `Composition` fields for name, fps, and background: necessary because every composition has independent settings and render background.
- Add `engine_get_project_snapshot`: bridge boundary for Flutter to sync default comp and media list after create/load.
- Add `EngineCompositionSummary`: C ABI result element for id/name/settings summary. This is justified only at the bridge boundary; it is not a runtime mirror.
- Add `engine_get_project_snapshot_free` only if heap-backed C ABI memory is used. Prefer fixed-count query/copy APIs if simpler.
- Add `engine_update_composition_settings`: explicit command for composition settings changes.
- Add `EngineCompositionSettingsParamsV2`: versioned C ABI params for composition settings, including width/height/fps/duration/background/name if name crosses the ABI here.
- Add `engine_open_composition` or reuse `engine_set_active_composition`: prefer reusing `engine_set_active_composition` if it becomes valid for empty comps and clearly means active edit/view composition.
- Remove `engine_create_viewport`, `engine_resize_viewport`, `engine_set_viewport_composition`, `engine_render_viewport_frame_v2`, and host multi-texture methods unless a single active viewport still needs one internal texture record.

No manager, factory, generic command bus, DTO mirror, or wrapper service is planned.

## Phase 1: Make Compositions Empty And Self-Owned

Boundary: `EngineCore/include/project`, `EngineCore/src/project`, serialization tests.

Work:

- Change `make_project_document()` so it creates one empty root composition and no raster layer.
- Keep root id `1`.
- Set `default_composition_id = 1` and `active_composition_id = 1`.
- Move active layer state into `Composition::active_layer_id`.
- Allow `Composition::active_layer_id = 0` to mean no selected layer.
- Add composition-owned fields for fps and background.
- Make `create_composition()` create an empty composition with supplied settings.
- Keep `create_raster_layer()` as the only way to create a raster layer.
- Keep `create_composition_layer()` as the only way to embed a comp.
- Preserve cycle rejection.
- Update `validate_raster_layer_schema()` so empty compositions are valid.
- Update serialization in-place on runtime structs only.

Tests:

- Default project has one composition, zero layers, zero raster layers, default id `1`, active id `1`, active layer `0`.
- Detached composition create does not change default or active unless explicitly opened.
- Empty composition serializes and loads.
- Raster schema validation accepts empty comps and still rejects orphan raster metadata.
- Composition layer cycle tests still pass.

## Phase 2: Make Renderer Tolerate No Active Raster Layer

Boundary: `Renderer`, `RasterLayerRuntimeTable`, `CompositionRenderer`.

Work:

- `Renderer::setActiveComposition()` succeeds for empty compositions.
- `Renderer::setActiveLayer()` only accepts raster layers, but active layer can be cleared to `0`.
- `RasterLayerRuntimeTable::ensureActive()` should not be mandatory for rendering an empty comp.
- `Renderer::renderFrame()` renders the active/default empty composition background without requiring an active paint runtime.
- Pointer routing returns true/no-op when no active raster layer exists.
- Brush preview clears when no active raster layer exists.
- Brush settings commands fail honestly or return neutral "no active raster layer" status. Pick one behavior and test it.
- `CompositionRenderer` already skips empty layer stacks; ensure output is still background-filled.

Tests:

- Render empty default comp returns rendered frame/background.
- Set active empty detached comp succeeds.
- Pointer down/move/up on empty comp does not fail engine state.
- Brush command behavior with no active raster layer is explicit and tested.
- Existing raster layer rendering tests still pass after creating a raster layer explicitly.

## Phase 3: Split Project Settings From Composition Settings

Boundary: native settings semantics plus bridge params.

Work:

- Define project settings as project defaults/preferences only.
- Define composition settings as render/edit truth.
- Change project creation so project settings seed root composition settings once, but later project settings updates do not resize active arbitrary compositions.
- Add explicit native function to update a composition's settings by id.
- Updating root/default composition settings should invalidate that composition and final render.
- Updating non-default composition settings should invalidate that composition and any parent compositions that embed it.
- Decide resize behavior for raster layers separately. First pass may reject size changes for comps with existing raster layers to avoid hidden resampling.

Bridge:

- Add explicit Dart `EngineService.updateCompositionSettings(...)`.
- Add Windows lifecycle method `updateCompositionSettings`.
- Add C ABI params with `size/version/reserved` fields.
- Do not use generic `engineCommand` for composition settings.

Tests:

- Project settings update no longer mutates arbitrary active comp.
- Updating comp `2` changes only comp `2`.
- Updating default comp changes final/default render dimensions/background.
- Invalid settings fail before mutating document.
- Parent comp cache invalidates when embedded child settings change.

## Phase 4: Project Snapshot For Media And Open-On-Load

Boundary: bridge read model for Flutter state sync. This is a real ABI/UI boundary, so a small summary shape is allowed.

Work:

- Add a native project snapshot query that returns:
  - default composition id
  - active composition id
  - composition count
  - each composition id
  - name
  - width
  - height
  - fps numerator/denominator
  - duration frames
  - background rgba
- Use a two-call copy pattern if practical:
  - query count
  - caller supplies buffer
  This avoids unclear ownership and avoids a free function.
- If strings make fixed-copy awkward, use bounded UTF-8 names in the ABI summary. Keep full `std::string` in runtime `Composition`.
- Return this snapshot after create/load and on explicit query.
- Flutter later uses this to populate Media tab entries and open the default comp.

Tests:

- Create project snapshot returns one empty root comp.
- Create detached comp snapshot returns two media entries.
- Set default comp snapshot reports new default id.
- Load project snapshot preserves default id and composition list.
- Dart service parses snapshot without fake id guessing.

## Phase 5: Collapse To One Native Viewport

Boundary: C ABI, Windows host glue, Dart engine service.

Work:

- Remove native `RenderViewport` vector and multi-viewport API surface.
- Keep one active renderer output/texture.
- Render exactly `active_composition_id` for the active viewport.
- Keep default/final render semantics separate: final render uses `default_composition_id`; editor viewport uses `active_composition_id`.
- Remove Windows `HostTextureRecord` vector if no longer needed. A single record/buffer pair is enough.
- Remove Dart `createViewportTexture`, `setViewportComposition`, `destroyViewportTexture` APIs unless a temporary migration phase needs them. If temporary, mark and delete in the same phase.
- Keep `resizeOutput` for output/viewport resize only.
- Opening a composition calls `setActiveComposition` and reuses the one texture.
- Do not keep old multi-viewport tests except as deleted-history reference.

Tests:

- Flutter service no longer exposes multi-viewport texture creation.
- Windows host has one texture path.
- Opening comp `2` renders comp `2` into same texture id.
- Resizing viewport does not mutate composition settings.
- Old default texture path still works only as the one current texture path, not as compatibility for multi-viewport.

## Phase 6: Media-Ready Commands Without Media UI

Boundary: native and bridge command surface for future UI.

Work:

- Add create composition command that returns created id and updated project snapshot.
- Add rename composition command if names are added now.
- Add set default composition command that returns updated snapshot or at least changed default id.
- Keep create composition layer command direct:
  - parent composition id
  - source composition id
  - out layer id
- Keep create raster layer command direct for future timeline/layer UI.
- Do not auto-create layers when opening a comp.
- Do not implement drag/drop UI yet.
- Do not implement Media context menu yet.

Future Flutter flow enabled by this phase:

- Media panel lists snapshot compositions.
- Double-click media comp calls `setActiveComposition(id)`.
- RMB settings uses `updateCompositionSettings(id, settings)`.
- Drag media comp into active timeline calls `createCompositionLayer(activeCompId, sourceCompId)`.

Tests:

- Dart service method payloads are typed and explicit.
- Native rejects composition-layer cycles.
- Native rejects embedding missing comp ids.
- Native allows embedding an empty comp; render shows child background.

## Phase 7: Save/Load And Cache Invalidation Audit

Boundary: project IO, frame cache, parent composition invalidation.

Work:

- Save/load composition names/settings/default id/active id/active layer ids.
- Validate all composition layer references on load.
- Validate no cycles on load, not just on create. Reject corrupted documents.
- When child composition changes, invalidate parents that reference it. First pass can walk all compositions directly; no dependency index needed unless this becomes slow.
- Frame cache keys must include composition id, frame, composition revision, child revision identity, and background/settings revision.
- No render-time mutation of document/raster exposure state.

Tests:

- Save/load empty root project.
- Save/load detached empty comp.
- Save/load default comp changed to detached comp.
- Save/load root with empty child composition layer.
- Corrupt cycle in project file is rejected.
- Child comp settings/content mutation invalidates parent render.

## Phase 8: Deferred Flutter UI Wiring Plan

Boundary: later UI work only. Do not implement in this native/bridge pass.

Work later:

- Media panel watches project snapshot provider with narrow `select` calls.
- Media item double-click calls open composition.
- Media item context menu opens composition settings.
- Drag composition item onto active timeline creates composition layer.
- Timeline/layer panel displays layers for active composition.
- Composition settings dialog edits one composition by id.
- Project settings dialog edits project defaults and default composition choice separately.

State ownership:

- Project composition/media list is shared editor state from engine snapshot.
- Hover, context menu open state, drag previews, and text drafts stay local to widgets.
- No Flutter widget calls method channels directly; use `EngineService`.

## Phase 9: Simplification And Deletion Pass

Boundary: full repo cleanup.

Delete:

- Multi-viewport native APIs and tests.
- Windows per-viewport texture record plumbing if reduced to one texture.
- Dart viewport texture model if it only existed for multi-viewport.
- Fake Flutter composition id generation.
- Any compatibility wrapper that only forwards to the new single active composition path.
- Any stale docs that tell agents to build multi-viewport composition rendering.

Keep:

- Composition renderer recursion safety.
- Composition layer cycle validation.
- Explicit render frame/time request code if still needed by timeline preview/export.
- Direct C ABI commands with versioned structs at real bridge boundaries.

Final checks:

- No DTO/envelope/mirrored runtime structs.
- No manager/factory/adapter layers.
- No heap allocation in serialization beyond existing archive buffers.
- No copying large structs for serialization.
- Nested structs serialize through their own `serialize()` functions.
- No legacy code kept only because it used to exist.

## Suggested Validation Commands

Native:

```cmd
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && out\build\x64-debug-tests\tests\engine_core_tests.exe"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && out\build\x64-debug-tests\tests\engine_gl_tests.exe"
```

Flutter:

```bash
flutter analyze
flutter test -r compact
flutter build windows --debug
```

## Completion Criteria

- New project has one empty root composition.
- New composition creates empty detached composition and appears in project snapshot.
- Active composition can be empty.
- Active layer is composition-local.
- Default composition is independent from active composition.
- Final render/default render uses default composition.
- Editor viewport renders one active composition at a time.
- Composition settings belong to each composition.
- Project load returns enough data for Flutter Media tab to show all comps later.
- No multi-viewport native/host/Dart compatibility layer remains.
