# Phased Plan: Keyframe Timeline + Graph Editor

## Goal

Ship a serious AE-style keyframe timeline for layer transforms inside the existing timeline shell, with a graph editor that can edit selected animation curves and apply interpolation presets, without breaking Flutter/native ownership boundaries.

V1 animatable scope should start with the properties that already expose stopwatch affordances:

- Anchor Point
- Position
- Scale
- Rotation
- Opacity

## Current starting point

- Flutter already has the shell we want to build on: left layer table, right timeline area, zoom navigator, footer scrollbar, playhead, playback, and transform inspector UI.
- `lib/shared/ui/layer_transform_editor.dart` already renders stopwatch icons in both the inspector and the expanded timeline transform tree, but they do not talk to any animation model yet.
- `lib/features/timeline/presentation/track_names_panel.dart` already renders an expanded `Transform` tree under a layer, but the right-side track area still treats that expansion as a fixed spacer, not real property rows.
- Native `Layer` state in `EngineCore/include/project/layer.h` only stores static `transform` and `opacity` values. No keyframe curve model exists yet.
- Native timeline snapshot ABI in `EngineCore/include/engine_api.h` and `EngineCore/src/project/renderer_project_session_snapshot.cpp` only reports raster exposure spans, not property animation data.
- `PropertyDomain` and `PropertyAddress` already exist in native layer types and should become the stable identity for animated channels instead of inventing string ids.

## Recommended scope lock

If you want the smallest serious first cut, keep the recommended items and leave the expensive items unchecked.

- [ ] V1 properties are only Anchor Point, Position, Scale, Rotation, and Opacity. (Recommended)
- [ ] V1 also includes effect parameters and mask parameters. (Much larger; not recommended for first milestone)
- [ ] Position and Scale stay grouped in UI, but store per-component channels under the hood (`x`/`y`). (Recommended)
- [ ] Separated dimensions get a full AE-style UI toggle in the first pass. (Defer unless critical)
- [ ] Editing an already-animated property at the current frame creates or updates a key automatically. (Recommended)
- [ ] Add a global Auto-Key toggle in the first pass. (Defer)
- [ ] Graph editor ships first as a timeline mode switch: `Dope Sheet | Graph Editor`. (Recommended)
- [ ] Graph editor ships first as a permanently split lower pane under the dope sheet. (More layout churn; defer)
- [ ] V1 graph editor includes value graph. (Recommended)
- [ ] V1 graph editor also includes speed graph. (Recommended if you want closer AE parity; otherwise do phase 5.2 later)
- [ ] V1 interpolation modes: Hold, Linear, Auto Bezier, Continuous Bezier, Manual Bezier. (Recommended)
- [ ] V1 also includes roving keys, spatial tangents, and motion-path editing. (Defer)
- [ ] V1 includes multi-select, marquee select, move, delete, copy, paste, and duplicate for keys. (Recommended)
- [ ] V1 includes viewport motion-path overlays for keyed position curves. (Defer)

## User decisions needed before coding

- [X] Graph editor location: mode switch, not split pane.
- [X] Value graph plus speed graph for first release.
- [X] AE-style `U` hotkey to reveal animated properties.
- [X] AE-style previous/next keyframe navigation shortcuts in first pass.
- [X] First release should support composition layers as animated transform targets too. 
- [X] First release should preserve current timeline exposure tools exactly as-is while adding transform keyframes. (Recommended)

## Architecture stance

- Native owns authored animation data, keyframe evaluation, serialization, and playback truth.
- Flutter owns the dope sheet UI, graph editor UI, selection state, commands, and hotkey routing.
- The bridge stays explicit. Do not let widgets call channels directly.
- The renderer should continue consuming evaluated layer transforms/opacity for the active frame. Do not move graph-editor policy into native code.
- Do not build a generic animation framework for every future feature up front. Build the transform/opacity path cleanly, with a reusable channel identity model, then extend later.

## Phase 0: Timeline UX contract and row model target

Goal: lock the visible behavior before changing data structures.

Deliverables:

- Define the exact AE-like tree structure:
  - Layer row remains the root row.
  - Expanded `Transform` group row appears under the layer.
  - Individual property rows appear under `Transform`.
  - Property rows render diamond keys in the right track area.
  - Layer root row keeps current layer-range and raster exposure visuals.
- Define the first-pass property header controls:
  - Stopwatch toggle.
  - Add/remove key at current frame.
  - Previous/next key navigation.
  - Interpolation badge or context menu entry.
- Define graph editor placement and command-strip controls.
- Replace the current mental model of `layer row + optional fixed transform spacer` with a future row tree model shared by the left and right panes.

Primary Flutter seams:

- `lib/features/timeline/domain/timeline_virtualization.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`
- `lib/features/timeline/presentation/timeline_area/timeline_tracks_view.dart`
- `lib/shared/ui/layer_transform_editor.dart`

Exit criteria:

- We have one locked UX sketch for expanded rows, key diamonds, selection states, and graph editor placement.
- We know which rows exist in both panes before data-model work starts.

## Phase 1: Native animation data model and evaluation

Goal: give the engine a durable authored keyframe model for transform/opacity.

Recommended design:

- Add a small animation model near project types, not in renderer code.
- Keep `Layer.transform` and `Layer.opacity` as the static fallback values.
- Add a `LayerAnimation` payload that stores keyed channels for:
  - Anchor X
  - Anchor Y
  - Position X
  - Position Y
  - Scale X
  - Scale Y
  - Rotation
  - Opacity
- Identify channels with `PropertyAddress` plus fixed component indices.
- Store key times as frame indices in V1. Do not add subframe time yet.
- Store interpolation and tangent mode per key or per segment, depending on the simplest clean representation.

Recommended native types:

- `AnimationKeyframe`
- `AnimationChannel`
- `LayerAnimation`
- `AnimationInterpolationMode`
- `AnimationTangentMode`

Recommended native behavior:

- Add helpers to evaluate a layer's effective transform/opacity at any `FrameTime`.
- Renderer continues reading evaluated values for the active frame.
- Snapshot builders should expose both:
  - evaluated property values for the active frame
  - authored keyframe data for the timeline/graph editor
- Serialization lives with project document IO. Version it cleanly.

Primary native seams:

- `EngineCore/include/project/layer.h`
- `EngineCore/include/project/project_document.h`
- `EngineCore/src/project/project_document.cpp`
- `EngineCore/src/project/renderer_project_session_snapshot.cpp`
- `EngineCore/tests/engine_project_document_test.cpp`

Exit criteria:

- Native project save/load round-trips animated transform data.
- Evaluating a keyed property at frame N returns stable values.
- Non-animated layers still behave exactly like current static layers.

## Phase 2: Bridge and snapshot contract

Goal: surface authored animation data to Flutter without fragmenting timeline truth.

Recommended bridge shape:

- Keep one authoritative composition timeline snapshot.
- Version the C ABI timeline structs forward instead of creating ad hoc JSON-only side channels.
- Extend timeline snapshot payloads to include:
  - animated property group count
  - animated property/channel records
  - keyframe records
  - interpolation/tangent metadata
- Keep existing active-frame evaluated layer summary fields so the inspector and viewport do not need a second source of truth.

Recommended command surface:

- `togglePropertyAnimation`
- `setPropertyKeyframe`
- `deletePropertyKeyframes`
- `movePropertyKeyframes`
- `setKeyframeInterpolation`
- `setKeyframeTangents`
- `batchEditKeyframes`

These can stay explicit binary engine commands. Do not hide them behind a generic string command router.

Bridge safety rule for existing editor UI:

- Until the explicit keyframe commands above are wired through Flutter, existing inspector and viewport transform edits that still call `setLayerProperties` must be current-frame aware for already-animated transform/opacity channels. They must update or create the key at the active frame instead of silently writing only the static fallback lane.

Primary seams:

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/src/engine/engine_command_handler.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_timeline_snapshot.dart`
- `lib/shared/engine/engine_layer_snapshot.dart`
- `lib/shared/engine/engine_service.dart`

Exit criteria:

- Flutter can fetch one timeline snapshot containing both raster exposure data and authored transform keyframe data.
- Flutter can explicitly toggle animation, add/update/delete keys, move keys, and change interpolation through `EngineService`.

## Phase 3: Flutter timeline row-tree refactor

Goal: turn the timeline from layer rows plus spacer hacks into a real dope-sheet tree.

Recommended change:

- Replace `TimelineVisibleRow` with a row descriptor model that can represent:
  - layer rows
  - property-group rows
  - property rows
  - optional graph rows later
- Both the left tree and right tracks should consume the same row descriptor list.
- The current fixed `timelineExpandedLayerPropertiesHeight` path should go away.
- Root layer rows keep exposure clips and layer-range handles.
- Property rows render keyframe diamonds, selection highlight, and empty-lane hit testing.

State guidance:

- Keep hover, drag preview, marquee box, and inline tangent handles local to the widgets that own them.
- Keep selection and committed keyframe mutations in Riverpod state.
- Continue using `ref.watch(...select(...))` at the leaf level to avoid dirtying the whole timeline panel on pointer movement.

Primary Flutter seams:

- `lib/features/timeline/domain/timeline_virtualization.dart`
- `lib/features/timeline/domain/timeline_panel_state.dart`
- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`
- `lib/features/timeline/presentation/timeline_area/timeline_tracks_view.dart`

Exit criteria:

- Expanding a layer produces real property rows in both panes.
- Property rows stay vertically aligned across left and right panes.
- Scroll, zoom navigator, footer scrollbar, and playhead still work.

## Phase 4: Keyframe dope-sheet editing workflow

Goal: make the timeline usable before graph-editor polish.

Editing rules to implement:

- Clicking a stopwatch enables animation for that property and creates the initial key at the current frame.
- Clicking the stopwatch off removes animation for that property after confirmation or a first-pass simple destructive action, depending on your scope choice.
- Editing an animated property from inspector or viewport writes a key at the current frame.
- Editing a non-animated property updates static layer values only.
- Current-time diamond adds or removes a key on the selected property.
- Dragging one or many keys moves them in time.
- Box-select and multi-select work in the dope sheet.
- Copy, paste, duplicate, and delete work on selected keys.
- Undo/redo groups keyframe operations into clean commands.

Hotkey work:

- Route all new shortcuts through `lib/features/editor_shell/application/editor_hotkey_controller.dart`.
- Add command ids in `lib/features/editor_shell/domain/hotkey_models.dart`.
- Do not add local `RawKeyboard` handlers in timeline widgets.

Viewport coupling:

- Scrubbing updates evaluated transforms live.
- Viewport transform manipulations commit back into keyframes when the property is animated.
- `commitExternalLayerTransform(...)` should become keyframe-aware instead of treating everything as static transform replacement.

Exit criteria:

- A user can animate transform/opacity entirely from the timeline and inspector.
- Undo/redo covers all keyframe mutations.
- Playback shows keyed values correctly at every frame.

## Phase 5: Graph editor

Goal: make the keyed motion editable, readable, and non-robotic.

Recommended first layout:

- Add a mode switch in the timeline command strip:
  - `Dope Sheet`
  - `Graph Editor`
- Reuse the existing horizontal time scale and scroll position.
- Keep graph-editor vertical scale independent.

Recommended first-pass graph features:

- Show curves for selected animated properties.
- Toggle between selected-only and all-animated-in-layer visibility.
- Value graph.
- Optional speed graph if you check that scope item.
- Key selection in graph view stays in sync with dope sheet selection.
- Drag keys vertically and horizontally.
- Show tangent handles for bezier modes.
- Fit all, fit selection, and reset vertical zoom.
- Snap time edits to frames.
- Apply interpolation presets from toolbar or context menu.

Recommended interpolation presets:

- Hold
- Linear
- Auto Bezier
- Continuous Bezier
- Ease In
- Ease Out
- Ease In-Out

Good-editor controls worth shipping in this phase or phase 5.2:

- Selected-only filter
- Channel visibility toggles
- Value graph / speed graph switch
- Fit all
- Fit selection
- Vertical zoom and pan
- Time snap toggle
- Numeric readout for selected key values
- Interpolation preset menu
- Tangent broken/unbroken toggle
- Influence and speed/value numeric fields for selected keys

Reuse opportunity:

- `lib/shared/ui/curve_field.dart` already has interpolation vocabulary and tests for small curve editing behavior. Reuse its naming and parts of its interaction math where it helps, but do not force the graph editor into its normalized 0..1 brush-curve shape.

Exit criteria:

- Selected transform properties can be edited in curve form, not just as diamonds.
- Changing interpolation or tangents visibly changes playback.

## Phase 6: Performance, polish, and test hardening

Goal: make the system stable enough that future animation features do not collapse the editor.

Required polish:

- Keep timeline rebuild churn local during marquee select, key drag, and tangent drag.
- Add explicit tests for graph selection, dope-sheet selection, and playhead sync.
- Preserve current exposure editing behavior for raster layers.
- Ensure frame-cache invalidation is correct on key edits, interpolation changes, and animated-property toggles.
- Make sure locked layers reject key edits cleanly.
- Keep composition switching and save/load resilient with animated data present.

Required test layers:

- Native unit tests:
  - serialization round-trip
  - key evaluation
  - interpolation correctness
  - command handler validation
- Bridge tests:
  - malformed payload rejection
  - snapshot map decoding
- Flutter widget/controller tests:
  - row-tree expansion
  - selection sync
  - hotkeys
  - inspector-to-keyframe commit
  - viewport-to-keyframe commit
- Rebuild regression checks around timeline rows and graph editor controls

Exit criteria:

- The feature survives save/load, undo/redo, composition switches, and playback.
- Timeline and graph editor stay responsive with many keyed properties.

## Phase 7: Subframe timing and true free-time graph edits

Goal: support real non-snapped time edits in the graph editor instead of a frame-only approximation.

Why this is separate:

- V1 stores key times as frame indices.
- The Phase 5 `Time snap toggle` is still useful as a graph-editor control target, but true `Free` behavior needs native subframe time, not just Flutter drag math.
- Do not hide subframe time inside widget-local offsets or fake preview state. Playback truth, serialization, undo/redo, and graph editing all need the same authored time model.

Required native model changes:

- Replace frame-index-only key timing with a durable time representation that can express subframe positions cleanly.
- Keep evaluation numerically stable at exact frame samples and during scrubbing between frames.
- Version project serialization cleanly so authored animation data can expand without ambiguous old/new key layouts.
- Keep interpolation and tangent semantics attached to the authored keys, not to editor-only wrappers.

Required bridge changes:

- Extend timeline snapshot structs so Flutter receives authored key times with enough precision for graph editing.
- Extend explicit keyframe edit commands to move, create, paste, and retime keys at subframe positions.
- Keep malformed-payload validation strict; do not quietly quantize malformed or out-of-range time data.

Required Flutter changes:

- Make graph-editor `Snap` round time edits to whole frames and `Free` preserve subframe key times.
- Update selection, marquee, copy/paste, numeric readout, and tangent editing to operate on subframe-authored keys without desyncing dope-sheet state.
- Decide how the dope sheet presents subframe-authored keys in a frame-based lane view:
  - either show them at fractional positions within the frame width
  - or intentionally keep the dope sheet frame-snapped while the graph editor exposes the finer timing
- Keep inspector and viewport key commits honest when the current time is not on an exact frame.

Required tests:

- Native unit tests:
  - subframe serialization round-trip
  - subframe evaluation at integer and fractional sample times
  - move/paste/delete validation for close neighboring keys
- Bridge tests:
  - subframe snapshot decode
  - malformed time payload rejection
- Flutter widget/controller tests:
  - snap vs free graph drag behavior
  - selection sync when keys share the same frame but different subframe times
  - copy/paste and undo/redo with subframe offsets

Exit criteria:

- `Free` time editing in the graph editor produces stable subframe-authored keys.
- Playback, save/load, undo/redo, and composition switches preserve subframe timing correctly.
- The dope sheet and graph editor remain selection-synchronized even when keys are not frame-aligned.

## Recommended milestone cuts

If schedule gets tight, cut these first:

- Motion-path overlays
- Speed graph
- Split dope sheet + graph layout
- Separated-dimensions UI
- Roving keyframes
- Spatial bezier/path tangents
- Effect-parameter animation

Do not cut these from the first serious milestone:

- Native authored keyframe model
- Evaluated playback truth in native
- Stopwatch enable/disable flow
- Inspector and viewport edits writing keys for animated properties
- Diamond dope-sheet editing
- Undo/redo
- Save/load

## Suggested implementation order

1. Lock the user decisions in this file.
2. Build native animation model and evaluation.
3. Extend bridge snapshot and explicit commands.
4. Refactor Flutter timeline rows into a shared tree model.
5. Ship dope-sheet keyframe editing.
6. Add graph editor mode.
7. Polish, test, and harden the frame-indexed release.
8. Add subframe timing and true free-time graph edits.
9. Only then consider effect-parameter animation or motion paths.

## First implementation pass I would recommend

If you want my default scope when coding starts, this is it:

- Transform and opacity only
- Per-component channels under the hood
- Stopwatch-driven animation enablement
- No global Auto-Key toggle yet
- Dope Sheet first, then Graph Editor mode
- Value graph in first release
- Speed graph right after if the first release is stable
- No subframe key timing in the first release
- No motion-path overlays yet
- No effect-parameter animation yet
