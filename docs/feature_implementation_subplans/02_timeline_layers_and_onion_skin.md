# Subplan 02: Timeline Layers And Onion Skin

## Scope

Replace placeholder timeline tracks with real native-backed layer summaries, add Paint Layer and Raster Layer creation, scrub active frame, select layers, and expose onion-skin controls. Integrate existing paint payload runtime with timeline frame exposures.

## Current Anchors

- Native has `Layer`, `RasterLayer`, `FrameRange`, `RasterFrameExposure`, `Composition::set_active_frame`, and onion-skin rendering.
- Renderer has `setActiveFrame(FrameTime)`.
- Timeline UI has placeholder tracks and local blend-mode state only.
- Viewport forwards brush input to the active paint runtime, but layer selection is not timeline-driven.

## Proposed Additions And Why

- `LayerSummary` Dart value: small UI summary from native state for timeline rows. Needed because Flutter must render layer list without owning full native project internals.
- `engine_get_timeline_summary` or equivalent explicit command: returns active composition frame range, active frame, layers, selected layer, and basic layer flags. Needed for UI sync after create/load/mutations.
- `engine_set_active_frame`: direct C ABI command. Needed for scrub/playhead.
- `engine_select_layer`: direct command. Needed because native active layer controls painting/effects.
- `engine_add_paint_layer` and `engine_add_raster_layer`: direct commands. Needed because layer creation changes durable native document and runtime table.
- `engine_set_onion_skin_settings`: direct command. Needed because native renderer owns onion skin.

Use versioned C ABI structs only for command/query payloads that cross C ABI. Do not create native mirror structs for serialization; serialize existing `Composition`, `Layer`, and `RasterLayer`.

## Timeline Summary Contract

The timeline summary is the central handoff from this track to media, effects, tools, cache, and keyframes. It should contain only UI-visible state:

- Composition id/settings snapshot: duration frames, fps, active frame.
- Selection: selected layer id, selected exposure id if exposed, selected effect id later from Track 04.
- Layers in order: id, name, kind, visible, locked, opacity, frame range, render/content/effect revision summary, payload/media asset reference state.
- Paint exposures: frame, duration/hold, payload id, missing/empty marker.
- Onion settings: enabled, previous/next counts, tints, opacities, revision.

Do not include full paint payloads, media paths, raw pixels, or native-only renderer data in this summary.

## Unlocks

- Track 03 uses selected layer and layer creation commands for raster source placement.
- Track 04 uses selected layer and layer revision rules for effect stack edits.
- Track 05 uses layer ids, frame ranges, payload/media refs, and revision names for cache keys.
- Track 07 uses selected paint layer and exposure identity for eraser/fill/color picker bounds.
- Track 08 uses active frame, selected layer/effect identity, and property lanes for keyframes.

## Phase 1: Native Layer Commands

- Add direct native functions for active frame, active layer selection, paint layer creation, raster layer creation, and onion skin settings.
- Mutations increment exact revisions: composition structure/render revisions, layer content/transform/mask revisions as applicable.
- Rebuild runtime table only when layer/payload structure changes.
- Add tests for layer creation, active layer selection, active frame bounds, and onion skin settings serialization.

Exit:

- Native can create/select/scrub layers without Flutter.

## Phase 2: Timeline Summary Bridge

- Add query for active timeline summary.
- Return only fields needed now: composition id, width/height, duration frames, fps, active frame, layer id/name/kind/visible/locked if added/opacity/frame range/payload state.
- Keep binary payload or typed method-channel map centralized in `EngineService`; no random widget channel calls.
- Add Dart models and codec tests.

Exit:

- Flutter provider can refresh real timeline state after create/load/add/scrub.

## Phase 3: Timeline UI

- Replace `timelineTracks` constants with controller state from timeline summary.
- Add playhead, ruler, layer rows, selected-row highlight, visibility toggle, add-layer buttons/menu.
- Keep hover/drag/playhead draft state local to timeline widgets.
- Use `select(...)` in rows so one layer selection does not rebuild whole editor chrome.

Exit:

- Timeline rows mirror native layer state.
- Scrub updates native active frame and viewport render.

## Phase 4: Paint Layer Frame Exposures

- Add commands to create a new paint exposure at active frame and hold previous exposure until next drawing frame.
- Ensure onion skin collects previous/next exposures from real timeline state.
- UI shows exposure marks/holds for paint layers.
- Painting at a frame with no direct exposure should either create one explicitly or paint current held payload only after a clear UI command. Do not silently mutate a previous drawing frame if UX is ambiguous.

Exit:

- Cel-style drawing workflow: create exposure, draw, move frame, onion skin previous/next frames.

## Phase 5: Onion Skin UI

- Add timeline/viewport controls for enabled, previous count, next count, opacities, and tints.
- Commit settings on explicit field commit or toggle; keep slider drags local/debounced.
- Native cache key already includes onion skin revision; ensure updates invalidate preview.

Exit:

- Onion skin controls visibly change native overlay.

## Validation

- Native: layer creation/selection/frame/onion tests.
- Flutter: timeline controller and widget tests for row rebuild scope.
- WGL: paint two frame exposures, enable onion skin, verify overlay contributes pixels.
