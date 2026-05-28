# Native Viewport Cleanup Plan

Status: Historical plan. Phases 0-9 completed on 2026-05-28.
Use `docs/native_viewport_cleanup_tracker.md` for final validation log and
durable decisions.

This plan follows the completed native viewport ownership work and targets the
remaining legacy assumptions from the old Flutter-owned texture pass.

Progress tracker: [native_viewport_cleanup_tracker.md](native_viewport_cleanup_tracker.md)

## Goal

Make the viewport code reflect the current production contract:

```text
Flutter owns editor layout, focus, input capture, and texture hosting.
Native owns viewport camera math, output-space mapping, presentation, overlays, and dirty/render decisions.
Windows host owns method-channel parsing, render-thread scheduling, WGL, and PixelBufferTexture buffers.
```

Clean code is the priority. Compatibility shims from the old split-texture
and Flutter-owned camera path should be deleted unless they protect an active
production boundary.

## Current Cleanup Targets

### Legacy Split Presentation Surface

The old path used separate canvas and overlay presentation surfaces. Production
now uses one native viewport output texture, but these names or APIs can still
mislead future work:

- `engine_resize_split(...)`
- `engine_render_frame_split(...)`
- split-style `EngineFrameInfo.canvas_rendered`
- split-style `EngineFrameInfo.overlay_rendered`
- stale `canvas_width`, `canvas_height`, and overlay parameter names in ABI
- comments/tests that imply overlay has separate transport

### Flutter Camera Ownership Remnants

Flutter still computes enough camera math to act like the old owner:

- `ViewportPanelController.panBy(...)`
- `ViewportPanelController.zoomAt(...)`
- `computeViewportDisplayMetrics(...)`
- `mapViewportToCanvas(...)`
- fit/manual scale snapping in Dart
- cursor-anchored zoom pan math in Dart
- `EngineViewportCameraSnapshot` Dart parsing for parity/debug use
- `getViewportCameraSnapshot` method-channel surface

This should collapse so Flutter sends viewport camera commands and native owns
the resulting transform.

### Input Boundary Naming

`ViewportInputSession` now sends output-space pointer events, but it still has
generic mapping language that can be mistaken for composition mapping. It should
only convert:

```text
flutterViewportLocal logical pixels -> engineOutputPixels physical pixels
```

Native should remain the only owner of:

```text
engineOutputPixels -> composition pixels -> active layer pixels
```

### Overloaded Viewport Widget

`ViewportPanel` currently handles too many responsibilities:

- engine init
- output resize coalescing
- camera state sync
- pointer routing
- hotkey/focus handling
- brush stroke undo finalization
- texture hosting
- empty-project actions
- composition drop target

This should split by ownership, not by arbitrary private class count.

### Renderer Dirty/Presentation Semantics

The renderer now has separate content and presentation dirty paths, but the
terms are still evolving. The engine should make these concepts explicit:

- document/content dirty
- presentation/camera dirty
- overlay-only dirty
- rendered output published
- readback required

The goal is to avoid future bugs where camera/input changes do not produce a
new presented frame, or where tests depend on stale split-output flags.

## Non-Goals

- Do not move editor panels, timeline, toolbar, media panel, inspector, menus,
  dialogs, or project UX into native.
- Do not make native own the Flutter window.
- Do not make viewport resize mutate composition, layer, raster, or project
  dimensions.
- Do not add a generic bridge command bus.
- Do not introduce repositories/services/controllers that only forward calls.
- Do not preserve legacy APIs only because tests still call them.

## Target End State

### Flutter

- `ViewportPanel` is a shell that composes smaller ownership widgets.
- `ViewportEngineHost` or equivalent owns init, resize, camera sync, and texture.
- `ViewportInputSurface` or equivalent owns pointer capture and active input
  session wiring.
- `ViewportPanelController` no longer reimplements native camera math. It either:
  - stores only lightweight UI command state, or
  - disappears if commands can be routed directly.
- Flutter has no viewport-to-composition mapping helper.
- Flutter uses clear names for logical-to-output coordinate conversion.

### EngineService And Bridge

- The public Dart bridge has no test-only viewport camera snapshot API.
- Viewport camera commands are explicit typed methods.
- Resize means output resize only.
- Render frame metadata uses unified-output terms.
- The C ABI exposes no split presentation functions.

### Native

- Native camera state is the production owner, not a parity mirror.
- Native exposes typed camera mutation operations:
  - resize output
  - set camera from complete state only when restoring or initializing
  - pan by output-space delta
  - zoom at output-space anchor
  - reset to fit
  - set actual size
- Native keeps camera math pure and covered by non-GL tests.
- Renderer dirty flags distinguish content, camera/presentation, and overlay.
- Render/readback code publishes one viewport output.
- Overlay-only refresh remains correct without split transport.

## Phases

## Phase 0. Baseline, Inventory, And Guardrails

Purpose:

- Freeze current green behavior before deleting compatibility paths.
- Inventory every remaining old viewport texture/camera assumption.

Scope:

- Search for split presentation names and old camera ownership names.
- Record current public Dart, method-channel, C ABI, and renderer surfaces.
- Add or confirm tests for:
  - wheel zoom re-presents immediately
  - pan re-presents immediately
  - fit mode preserves composition aspect ratio
  - outside-composition pointer down does not start stroke
  - hover preview remains aligned
  - resize keeps native output viewport-sized

Expected edits:

- Tracker update only, unless a missing regression test is found.

Validation:

- `flutter analyze`
- `flutter test -r compact test/features/viewport`
- `flutter test -r compact test/shared/engine`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests -R "ViewportCamera|EngineOutputPointer|IdleBrushHover|PresentPass" --output-on-failure"`

Exit criteria:

- Tracker lists all old split/camera surfaces and known callers.
- No current test failures.

## Phase 1. Delete Split Presentation ABI And Host Compatibility

Purpose:

- Remove the dead two-output presentation API so future agents cannot route
  viewport work through it.

Scope:

- Delete `engine_resize_split(...)`.
- Delete `engine_render_frame_split(...)`.
- Make `engine_resize(...)` directly validate output dimensions and call
  `Renderer::setViewport(...)`.
- Remove ignored overlay parameters in `engine_api.cpp`.
- Remove split ABI declarations from `engine_api.h`.
- Remove any Windows host references to split terminology if present.
- Update tests that call split APIs to use unified output.

Expected edits:

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/tests/*`
- `windows/runner/engine_plugin.*` only if stale split references remain
- `docs/cpp_flutter_bridge.md`
- `docs/native_core.md`

Validation:

- Native focused C ABI tests.
- Full native CTest.
- `flutter build windows --debug`.

Exit criteria:

- `rg "resize_split|render_frame_split|overlay_width|overlay_height"` has no
  production hits except historical docs in this plan/tracker.
- Unified render output remains green.

## Phase 2. Rename Unified Render Metadata And Dirty Terms

Purpose:

- Replace split-output render result language with unified presentation terms.

Scope:

- Decide final `EngineFrameInfo` fields.
- Prefer a minimal shape:
  - `rendered`
  - `content_rendered`
  - `overlay_rendered`
  - `presentation_published`
  - timings
- Or, if `content_rendered`/`overlay_rendered` are only tests/debug, keep them
  native-only and avoid exposing them as product semantics.
- Rename renderer internals from canvas/overlay split wording where misleading.
- Keep the distinction between content render and overlay-only render because it
  protects performance and test coverage.
- Ensure camera/presentation dirty triggers publication without pretending
  document content changed.

Expected edits:

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/tests/*`
- Windows host metadata handling if field names cross host code

Validation:

- Focused dirty-state tests.
- Full native CTest.
- `flutter test -r compact test/features/viewport`

Exit criteria:

- No public field name implies a separate overlay texture.
- Dirty flags are named by what changed, not by the old transport path.

## Phase 3. Remove Parity Snapshot API From Flutter And Host

Purpose:

- Delete phase-2 debug/parity camera snapshot APIs from production bridge
  surfaces.

Scope:

- Remove Dart `EngineViewportCameraSnapshot`.
- Remove `getViewportCameraSnapshot` from `EngineService` if still present.
- Remove Windows method-channel handler for `getViewportCameraSnapshot`.
- Remove C ABI `engine_get_viewport_camera_snapshot(...)` only if no native test
  requires ABI-level snapshot coverage.
- Keep pure native camera math tests through direct C++ helper tests.
- If an integration smoke hook is still useful, keep it native-test-only, not
  public Dart API.

Expected edits:

- `lib/shared/engine/engine_service.dart`
- `test/shared/engine/engine_service_test.dart`
- `windows/runner/engine_plugin.cpp`
- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/tests/*`

Validation:

- `flutter analyze`
- `flutter test -r compact test/shared/engine`
- Native C ABI tests.

Exit criteria:

- `rg "getViewportCameraSnapshot|EngineViewportCameraSnapshot"` has no Dart or
  host production hits.
- Native camera math remains tested without exposing parity API to Flutter.

## Phase 4. Move Camera Mutations To Native Commands

Purpose:

- Stop Flutter from reimplementing fit/manual/pan/cursor-anchored zoom math.

Scope:

- Add typed native viewport camera commands:
  - `engine_pan_viewport_by(output_dx, output_dy)`
  - `engine_zoom_viewport_at(anchor_output_x, anchor_output_y, zoom_factor)`
  - `engine_reset_viewport_camera()`
  - `engine_set_viewport_actual_size()`
  - optionally `engine_set_viewport_camera_state(...)` for restore/init only
- Add `EngineService` methods with explicit names matching those semantics.
- Route mouse wheel zoom through native `zoomViewportAt`.
- Route middle/space pan through native `panViewportBy`.
- Route reset and actual-size hotkeys through native commands.
- Keep Flutter layout and DPR as inputs to native camera state.
- Decide whether Flutter keeps a small `ViewportCameraIntent` state or routes
  commands directly. Avoid a provider that only mirrors native state.
- Ensure each camera mutation marks presentation dirty and wakes render.

Native design notes:

- Camera commands should use output-space pixels, not Flutter logical pixels.
- Native should preserve cursor anchor through pure camera math.
- Native should snap near fit and actual size using the existing parity
  thresholds unless product behavior intentionally changes.
- Native camera state is transient editor session state, not project data.

Expected edits:

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/rendering/viewport_camera_math.h`
- `EngineCore/src/rendering/viewport_camera_math.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_service.dart`
- `lib/features/viewport/application/viewport_panel_controller.dart`
- `lib/features/viewport/presentation/viewport_panel.dart`
- viewport and hotkey tests

Validation:

- Native camera math tests for pan, reset, actual-size, cursor-anchored zoom,
  fit snap, and actual-size snap.
- Native render tests proving each command republishes output.
- Flutter viewport widget tests proving wheel/pan commands call the bridge and
  do not resize output.
- Full Flutter viewport tests.
- Full native CTest.

Exit criteria:

- Flutter no longer computes cursor-anchored pan for zoom.
- Flutter no longer computes fit scale except possibly for UI display labels.
- Wheel zoom and pan continue to work without content dirty side effects.

## Phase 5. Delete Obsolete Flutter Viewport Math

Purpose:

- Remove Dart math that only existed because Flutter owned presentation.

Scope:

- Delete `computeViewportDisplayMetrics(...)` if Phase 4 removed its callers.
- Delete `mapViewportToCanvas(...)` if Phase 4 removed its callers.
- Delete `ViewportDisplayMetrics`.
- Move or rename `computeNativePresentationSize(...)` because output sizing is
  host surface sizing, not viewport transform math.
- Collapse `ViewportZoomMode` and `ViewportTransformState` if Flutter no longer
  owns persistent camera state.
- Update tests to focus on:
  - logical-to-output scaling
  - bridge command routing
  - native camera math

Expected edits:

- `lib/features/viewport/domain/viewport_transform.dart`
- `lib/features/viewport/domain/viewport_panel_state.dart`
- `lib/features/viewport/application/viewport_panel_controller.dart`
- `test/features/viewport/domain/viewport_transform_test.dart`
- `test/features/viewport/application/viewport_panel_controller_test.dart`
- editor hotkey tests that assert viewport transform state

Validation:

- `flutter analyze`
- `flutter test -r compact test/features/viewport`
- `flutter test -r compact test/features/editor_shell/application/editor_hotkey_controller_test.dart`

Exit criteria:

- `viewport_transform.dart` is deleted or reduced to output-size helpers with an
  accurate name.
- No Dart helper maps viewport points to composition/canvas pixels.

## Phase 6. Clarify Input Boundary And Pointer Scaling

Purpose:

- Make Flutter input code describe only what it still owns.

Scope:

- Rename `_mapOutputPoint(...)` to a precise helper such as
  `logicalViewportToOutputPixel(...)`.
- Consider moving logical-to-output scaling into a small pure helper tested
  separately from input-session stroke lifecycle.
- Ensure `ViewportInputContext` field names distinguish:
  - `viewportLogicalSize`
  - `outputPixelSize`
- Keep active stroke pointer, pan pointer, space-pan state, and cancellation
  inside `ViewportInputSession`.
- Ensure native remains responsible for outside-composition rejection.
- Ensure Flutter only rejects events outside the Flutter viewport bounds.

Expected edits:

- `lib/features/viewport/application/viewport_input_session.dart`
- `test/features/viewport/application/viewport_input_session_test.dart`
- `docs/cpp_flutter_bridge.md`
- `docs/flutter_guidance.md`

Validation:

- `flutter test -r compact test/features/viewport/application/viewport_input_session_test.dart`
- Native output-to-composition pointer tests.
- Full viewport tests.

Exit criteria:

- No Flutter input code or test name implies canvas/composition mapping.
- Pointer payloads remain `engineOutputPixels`.

## Phase 7. Split ViewportPanel By Ownership

Purpose:

- Reduce `ViewportPanel` into clear, testable ownership pieces.

Scope:

- Extract a host component or controller for:
  - engine init
  - output resize coalescing
  - layout/DPR camera state sync or native resize input
  - texture ID hosting
- Extract an input surface for:
  - listener callbacks
  - focus/hotkey forwarding
  - `ViewportInputSession`
  - brush stroke undo finalization
- Keep empty-project actions and composition drop target as presentation-only
  components.
- Use Riverpod narrowly:
  - `watch(select(...))` at the smallest useful widget
  - `read` for commands
  - local state for hover/focus/drop indicators
- Do not create a repository/service that only forwards to `EngineService`.

Expected edits:

- `lib/features/viewport/presentation/viewport_panel.dart`
- possibly new files under `lib/features/viewport/presentation/`
- `test/features/viewport/presentation/viewport_panel_widget_test.dart`

Validation:

- Existing viewport widget tests.
- Add a rebuild/churn regression only if the split changes watch placement.
- `flutter analyze`

Exit criteria:

- `ViewportPanel` reads as shell composition, not bridge/input/render logic.
- Interaction state remains local or in `ViewportInputSession`.

## Phase 8. Native Renderer Presentation Boundary Cleanup

Purpose:

- Keep native presentation ownership clean as viewport features grow.

Scope:

- Review whether `Renderer` should keep camera state directly or delegate to a
  concrete `ViewportCameraController` or plain helper that owns no GL.
- Keep extraction only if it deletes complexity in `Renderer`.
- Make dirty flags explicit:
  - content/document dirty
  - presentation/camera dirty
  - input/stroke dirty
  - overlay dirty
- Ensure render decisions are easy to reason about:
  - when to recomposite content
  - when to re-present cached composition
  - when to draw overlay-only
  - when to read back/publish
- Preserve context-loss and GL state setup discipline.
- Add comments only at concurrency/GL lifetime boundaries.

Expected edits:

- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- possibly `EngineCore/include/rendering/viewport_camera_controller.h`
- possibly `EngineCore/src/rendering/viewport_camera_controller.cpp`
- native render tests

Validation:

- Native focused renderer dirty-state tests.
- Native GL viewport overlay/presentation tests.
- Full native CTest.

Exit criteria:

- Render dirty logic is named by current behavior, not by historical texture
  layout.
- Renderer remains direct; no vague manager/coordinator is added.

## Phase 9. Tracker, Docs, And Structure Freeze

Purpose:

- Make the cleaned contract durable for future agents.

Scope:

- Update:
  - `docs/flutter_guidance.md`
  - `docs/cpp_flutter_bridge.md`
  - `docs/native_core.md`
  - `docs/native_viewport_cleanup_tracker.md`
- Remove stale mentions from old phase docs or clearly label them historical.
- Rebuild `docs/index.md`.
- Run full validation.

Validation:

- `python tools/rebuild_project_structure.py`
- `flutter analyze`
- `flutter test -r compact`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests --output-on-failure"`
- `flutter build windows --debug`

Exit criteria:

- Tracker says no known open cleanup gaps remain.
- Docs describe native viewport ownership as current production, not future work.

## Phase Completion Rules

Each phase must:

- Update [native_viewport_cleanup_tracker.md](native_viewport_cleanup_tracker.md).
- Delete dead code instead of preserving wrappers.
- Run the phase validation gate or record why it could not run.
- Preserve full-viewport texture behavior.
- Preserve transparent composition margins over the Flutter viewport background.
- Preserve wheel zoom, pan, reset, actual size, hover preview, brush strokes,
  undo, and resize behavior.
- Preserve Flutter/native ownership boundaries.

## Stop Conditions

Pause and reassess if:

- Native camera commands cause visible input latency.
- Pointer mapping differs from native tests at fit/manual/pan/zoom anchors.
- Brush strokes start outside the visible composition.
- Presentation stops updating on camera-only changes.
- Renderer extraction adds more forwarding code than it deletes.
- Flutter starts duplicating native camera state again.
- A phase requires changing project/document persistence to represent viewport
  session state.
