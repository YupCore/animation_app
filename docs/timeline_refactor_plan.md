# Timeline Usability Refactor Plan

## Summary

- Deliverable: create `docs/timeline_refactor_plan.md` with this plan during implementation.
- Goal: make timeline usable as a cel-animation editor surface: visible onion skin, readable frame grid, zoom, mouse-resizable layer durations, and less cramped controls.
- Keep Flutter UI ownership. Native remains truth for frames, exposures, onion skin, and layer ranges.

## Key UI Changes

- Replace cramped command strip with a pinned header:
  - Transport: play/pause, active frame/time readout.
  - Timeline scale: zoom out, zoom slider, zoom in, fit duration.
  - Onion skin: always-visible toggle plus popover for previous/next counts and sampling mode.
  - Cel actions: New Blank, Duplicate, Linked Duplicate, Extend Exposure, Clear.
- Move advanced exposure behavior into an "Exposure" popover:
  - Hold Until Next, One Frame, Fixed N.
  - Fixed N numeric field.
  - Before Start / After End: None, Hold, Loop, Ping-Pong.
- Remove always-visible `In / Out / Len` clutter from header.
  - Keep precise editing in a small layer-range popover using clearer labels: Start, End, Duration.
  - Treat Duration as useful only when editing numerically; main workflow uses mouse handles.

## Timeline Grid And Scale

- Add timeline metrics helper for frame-to-x, x-to-frame, snapped drag, and adaptive tick spacing.
- Add full-height vertical grid bars across ruler and track rows.
  - Show every frame at high zoom.
  - Show adaptive major labels at lower zoom.
  - Use 1-based labels everywhere.
- Add `pixelsPerFrame` controls to `TimelinePanelController`.
  - Clamp range: `4..48 px/frame`.
  - Default: `12`.
  - Ctrl+wheel and zoom buttons adjust scale.
  - Fit duration computes scale from visible timeline width and composition duration.

## Mouse Resizing

- Add draggable range handles to each layer duration bar:
  - Left handle changes `startFrame`, keeps end fixed.
  - Right handle changes `endFrameExclusive`, keeps start fixed.
  - Both snap to integer frames.
  - Minimum length: 1 frame.
  - Drag preview stays local; native commit happens on drag end.
- Update active frame if resize excludes current playhead, using existing clamp behavior.
- Add visual affordances:
  - Wider hover handles at both ends.
  - Resize cursor.
  - Tooltip/readout while dragging: `Start 12`, `End 48`, `Duration 37`.
- Add a separate panel split resize handle between layer names and frame grid, replacing fixed `timelineTrackNamesWidth`.

## Native/Behavior Audit

- Verify existing native commands before adding bridge work:
  - Hold Until Next creates span to next exposure/composition end.
  - One Frame creates length 1.
  - Fixed N creates clamped fixed-length span.
  - Pre/Post Hold, Loop, Ping-Pong resolve correctly.
  - Onion skin settings affect rendering and persist.
- Add bridge/native tests only where coverage is missing; avoid new command layers.

## Test Plan

- Widget tests:
  - Onion toggle visible without horizontal scrolling.
  - Zoom changes content width and grid tick density.
  - Frame ruler labels continue beyond 9.
  - Grid bars align with scrubbed frames.
  - Drag left/right layer handles commits expected `setLayerFrameRange`.
  - Split resize changes track-name width without rebuilding unrelated panels.
  - Exposure popover sends correct creation/pre/post settings.
- Controller tests:
  - Zoom clamps.
  - Fit duration computes sane `pixelsPerFrame`.
  - Range resize clamps to duration and minimum 1 frame.
- Native tests:
  - Run existing `paint_exposure_resolver_test`, `onion_skin_test`, `engine_command_test`.
  - Add span-length creation-mode regression only if existing coverage is incomplete.

## Assumptions

- "Resize" means resizing layer duration bars from both ends with mouse.
- Cel exposure block resizing is out of scope for this pass.
- Existing numeric layer range edit remains as precision fallback, not primary UX.
- No new native API unless audit proves current bridge cannot support intended behavior.
