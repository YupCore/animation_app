# Paint Layer Animation Manual Verification Fix Plan

Last updated: 2026-05-19

## Purpose

Fix the paint-layer animation slice after manual verification showed the workflow is not usable despite the completed tracker in `docs/paint_layer_animation_progress.md`.

This is a bugfix and UX recovery plan. Do not start with a broad rewrite. Prove each layer in order: native document truth, bridge payload shape, Dart state refresh, then timeline UI.

## Guidance Read

- `docs/index.md`
- `docs/flutter_guidance.md`
- `docs/native_core.md`
- `docs/cpp_flutter_bridge.md`
- Flutter Riverpod practices skill
- Frontend/app UI guidance skill
- Native OpenGL / shader-dev skill

## Manual Verification Failures

- Timeline command strip overlaps the ruler/track area and reads like debug controls.
- Track geometry can appear before the visible start / zero point.
- Frame/exposure numbering is confusing.
- Clear / Fixed / Hold and many nearby controls throw `FormatException: exposure drawingId must be >= 0`, while native mutation may still happen.
- Timeline has no real vertical scrolling; the right scrollbar is placeholder chrome.
- Deleting a painted layer and creating another layer can keep stale-looking exposure layout/state.
- Layer duration is not user-editable; layers visually feel infinite.

## Current Likely Root Causes

- Blank exposure spans use native `kInvalidDrawingId == uint64 max`. Windows host casts it to signed `int64_t`, which reaches Dart as `-1`. Dart rejects it before checking `isBlank` in `EngineExposureSpanSnapshot.fromMethodChannelMap`.
- Timeline UI renders command controls as an always-visible overlay inside `TimelineArea`, so controls compete with the ruler and tracks.
- Timeline has horizontal scrolling only. Track names and tracks use separate scroll surfaces, and the right scrollbar is a fake widget.
- Timeline renders raw drawing ids inside blocks. These are engine identifiers, not useful animation/cel labels.
- Layer `frame_range` exists in native `Layer`, but the timeline UI does not expose or edit layer in/out/duration.
- `deleteLayer` rebuilds native runtimes, but the Flutter timeline refresh path and tests may not prove stale raster timelines are removed for deleted ids before the next layer is created.

## Phase 0: Reproduce And Pin The Failures

Goal: make the current broken behavior testable before fixes hide it.

Work:

- Add or update a focused issue fixture in timeline controller/widget tests for:
  - blank spans with `drawingId == -1` and `isBlank == true`
  - command then refresh path after `clearExposure`
  - delete painted layer, refresh, create new layer, refresh
  - multiple layers requiring vertical scroll
- Add a minimal native/host test or Dart parser test that documents the blank drawing-id wire contract.
- Capture one manual run checklist in this doc or the progress tracker after tests exist.

Files:

- `lib/shared/engine/engine_timeline_snapshot.dart`
- `test/shared/engine/engine_service_test.dart`
- `test/features/timeline/application/timeline_panel_controller_test.dart`
- `test/features/timeline/presentation/timeline_panel_widget_test.dart`
- `windows/runner/engine_plugin.cpp`
- `EngineCore/tests/engine_command_test.cpp`

Exit criteria:

- Current `FormatException` can be reproduced by a test or equivalent parser fixture.
- Timeline stale-after-delete scenario has a failing or explicit regression test.

## Phase 1: Fix Timeline Snapshot Wire Contract

Goal: timeline refresh never throws for valid native blank spans.

Work:

- Decide one blank drawing-id wire shape and apply it consistently:
  - preferred: Windows host sends `drawingId: 0` for blank spans plus `isBlank: true`
  - acceptable: Dart parser allows negative `drawingId` only when `isBlank == true` and normalizes it to `0`
- Keep native `kInvalidDrawingId` internal to C++ only; do not leak the sentinel as a user-facing Dart id.
- Make parser validate `isBlank` before rejecting `drawingId`.
- Add test coverage for blank, nonblank, and invalid nonblank negative drawing ids.
- Make command refresh errors distinguish native command failure from snapshot parse failure, so error banners are not misleading.

Files:

- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_timeline_snapshot.dart`
- `test/shared/engine/engine_service_test.dart`
- `test/features/timeline/application/timeline_panel_controller_test.dart`

Exit criteria:

- `Clear Exposure` and blank spans no longer throw `FormatException`.
- Invalid nonblank negative ids still fail loudly.

## Phase 2: Audit Native Exposure And Layer Lifecycle

Goal: native truth is correct after frame commands, delete/create, and duration edits.

Work:

- Verify frame command semantics against product language:
  - `Clear Exposure`: current frame becomes blank.
  - `New Empty Drawing` or renamed `Blank Drawing`: current frame gets a new editable empty drawing.
  - `Duplicate Drawing`: new independent drawing with copied pixels.
  - `Link Drawing`: exposure points at same drawing id.
  - `Extend Hold`: extends current span or shifts later spans according to tested rule.
- Add native tests for deleting a raster layer with multiple drawings, rebuilding runtime table, then creating a new raster layer. New layer must not inherit old exposure spans, drawing ids, active runtime, or edit session.
- Verify `getCompositionTimeline` never returns raster timelines for deleted layers.
- Add layer duration semantics using existing `Layer.frame_range`:
  - render only inside layer range
  - painting outside layer range is rejected or extends range only through an explicit command
  - exposure spans remain clamped to composition duration
- Add or expose native commands for layer timing if missing:
  - set layer start frame
  - set layer end frame or duration
  - optional trim-to-playhead commands later, not MVP

Files:

- `EngineCore/include/project/layer.h`
- `EngineCore/src/project/project_document.cpp`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `windows/runner/engine_plugin.cpp`
- `EngineCore/tests/engine_project_document_test.cpp`
- `EngineCore/tests/engine_command_test.cpp`
- `EngineCore/tests/gl_integration_test.cpp`

Exit criteria:

- Delete/create regression passes in native and Dart.
- Layer frame range affects render/edit truth, not just UI display.

## Phase 3: Tighten Dart Controller State And Errors

Goal: Riverpod state follows native truth without stale maps or noisy false failures.

Work:

- After any layer mutation, refresh both layer list and timeline snapshot unless the command only changes current frame.
- Ensure `rasterLayerTimelinesByLayerId` is replaced from native, not merged with stale ids.
- Clear timeline error after successful command plus successful refresh only.
- Keep optimistic UI updates out of frame/layer/exposure mutation paths until native succeeds.
- Add state tests for:
  - delete layer removes raster timeline entry
  - create layer after delete starts with native default timeline
  - refresh parse failure does not claim command failure
  - active frame stays clamped after duration changes

Files:

- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/domain/timeline_panel_state.dart`
- `test/features/timeline/application/timeline_panel_controller_test.dart`

Exit criteria:

- No stale timeline maps after delete/create.
- Error banner messages name the failing layer: command, refresh, parse, or native status.

## Phase 4: Replace Timeline Layout With Real Scrollable Surface

Goal: timeline becomes physically usable before adding more controls.

Work:

- Remove the placeholder `_TimelineScrollbar`.
- Build one coordinated scroll model:
  - vertical scroll shared by track names and tracks
  - horizontal scroll for ruler/tracks only
  - command/header area outside the scrollable track body
- Keep frame zero aligned across ruler, playhead, tracks, and exposure blocks.
- Clip playhead handle and exposure blocks to the timeline content bounds so nothing renders before frame start.
- Reserve stable heights:
  - header/ruler
  - command bar
  - track rows
  - bottom spacer
- Add real `Scrollbar` widgets or shadcn equivalent if available.
- Add widget tests for scrollability and geometry at narrow and normal widths.

Files:

- `lib/features/timeline/presentation/timeline_panel.dart`
- `lib/features/timeline/presentation/timeline_area.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`
- `lib/shared/theme/app_dimensions.dart`
- `test/features/timeline/presentation/timeline_panel_widget_test.dart`

Exit criteria:

- Track names and tracks stay row-aligned during vertical scroll.
- Command controls never overlap exposure tracks.
- Frame zero has one visible origin.

## Phase 5: Redesign Timeline Controls And Labels

Goal: controls read like an animation tool, not debug buttons.

Work:

- Replace always-visible button soup with grouped controls:
  - Transport: play/pause, current frame/timecode.
  - Cel actions for selected raster layer/frame: New Empty, Duplicate, Link, Extend, Clear.
  - Exposure defaults in a compact popover/segmented section: On Paint = Hold Until Next / One Frame / Fixed N.
  - Boundary behavior in an advanced or layer options section: Before Start / After End = None / Hold / Loop / Ping-Pong.
  - Onion skin controls grouped separately.
- Rename confusing labels:
  - `Blank` -> `New Empty`
  - `Dup` -> `Duplicate`
  - `Link` -> `Link`
  - `Hold+` -> `Extend`
  - `Clear` -> `Clear Cel`
  - `Fixed` -> `Fixed N`
  - pre/post `None/Hold/Loop/Ping` must be labeled as before/after behavior, not adjacent unscoped buttons.
- Replace raw drawing id labels with cel labels:
  - blank span: empty / muted
  - first unique drawing: `A`, next `B`, or `Cel 1`, `Cel 2`
  - linked spans share same label
- Frame ruler:
  - internal frames stay zero-based
  - UI can show `1, 13, 25...` if product chooses 1-based display
  - document this choice in code/test names
- Use icons where clear: play, duplicate, link, extend, trash/clear, onion.
- Keep hover/popover/text-field drafts local.

Files:

- `lib/features/timeline/presentation/timeline_area.dart`
- `lib/features/timeline/presentation/timeline_panel.dart`
- `lib/features/timeline/domain/timeline_panel_state.dart`
- `lib/shared/ui/` only if a control becomes reused
- `test/features/timeline/presentation/timeline_panel_widget_test.dart`

Exit criteria:

- Manual tester can identify which controls mutate the current cel versus default exposure behavior.
- No exposed raw engine drawing ids in normal timeline UI.

## Phase 6: Add Layer Duration UX

Goal: layers stop feeling infinite.

Work:

- Surface layer in/out/duration in timeline UI:
  - visible layer bar spans `Layer.frame_range`
  - trim handles or numeric start/end fields for MVP
  - outside range renders muted/disabled and rejects paint
- Add controller/service methods for layer range updates if not already exposed.
- Use native truth after update; no duplicated local layer timing model.
- Clamp exposure drawing blocks to layer range visually, but preserve native exposure data unless a trim command explicitly changes it.
- Add tests:
  - setting layer duration updates native and timeline snapshot
  - active frame outside layer duration disables paint commands
  - reducing duration clamps active frame and layer frame range

Files:

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/src/rendering/renderer.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_service.dart`
- `lib/shared/engine/engine_layer_snapshot.dart`
- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/presentation/timeline_area.dart`
- `lib/features/viewport/presentation/viewport_panel.dart`

Exit criteria:

- User can set layer duration without changing composition duration.
- Timeline clearly shows finite layer extents.

## Phase 7: End-To-End UX Verification

Goal: prove a real animation pass works.

Manual checklist:

1. Create project.
2. Create paint layer.
3. Paint frame 1.
4. Move to another frame with scrub; no drawing is created until painting or command.
5. Use New Empty, paint second cel.
6. Duplicate cel, edit it, verify original unchanged.
7. Link cel, edit it, verify linked spans share edits.
8. Clear cel, verify blank frame and no error banner.
9. Set fixed exposure length, paint a new cel, verify span length.
10. Set layer duration shorter than composition, verify track and painting outside range.
11. Delete layer, create new layer, verify timeline starts clean.
12. Add enough layers to require vertical scroll; verify row alignment.
13. Save/load, verify exposure spans and layer duration survive.

Validation commands:

```bash
flutter analyze
flutter test -r compact test/shared/engine test/features/timeline test/features/viewport
flutter test -r compact
flutter build windows --debug
```

```cmd
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
```

Final acceptance:

- No `FormatException` from valid timeline commands.
- Timeline scrolls vertically and horizontally with aligned rows.
- Controls are grouped and named by user intent.
- Exposure blocks start at the correct frame origin and never render before start.
- Layer delete/create cannot leak old exposure state.
- Layer duration is editable and enforced by native render/edit behavior.
- Save/load preserves exposure spans, linked drawings, blank spans, and layer duration.
