# Native Viewport Ownership Plan

## Agent Notice

Before doing viewport ownership work, read this file and update the tracker:

- Progress tracker: [native_viewport_ownership_tracker.md](native_viewport_ownership_tracker.md)
- Required repo guidance: [flutter_guidance.md](flutter_guidance.md), [cpp_flutter_bridge.md](cpp_flutter_bridge.md), [native_core.md](native_core.md)

This plan is intentionally incremental. Do not jump straight to deleting Flutter
viewport math. Each phase has behavior guardrails and validation gates.

## Goal

Move pan, zoom, clamp, viewport-to-document mapping, and in-viewport overlay
placement toward native ownership, while Flutter remains the editor shell owner
and texture host.

Target boundary:

```text
Flutter
  - viewport widget size and device pixel ratio
  - focus, keyboard routing, hotkeys, tool intent
  - pointer capture and active-layer/tool gating
  - texture hosting as a full viewport surface

Native / Windows host / EngineCore
  - viewport camera state
  - fit/manual zoom, cursor-anchored zoom, pan, reset, actual size
  - output-size to composition/document transform
  - clamped visible document rect and presentation sampling
  - output-space pointer to composition/layer mapping
  - native in-viewport overlays: brush cursor, gizmos, debug overlays
```

Non-goals:

- Do not move editor panels, toolbar, timeline, menus, dialogs, or inspector UI to native.
- Do not make random Flutter widgets call platform channels directly.
- Do not make viewport resize change composition, layer, raster, or project dimensions.
- Do not introduce a generic bridge command bus for ordinary viewport actions.
- Do not remove the current working texture/readback path until the native path is tested.

## Current Ground Truth

Flutter currently owns most viewport camera math:

- `lib/features/viewport/domain/viewport_transform.dart`
  - `computeViewportDisplayMetrics` computes fit/manual scale and `canvasRect`.
  - `computeNativePresentationSize` clamps native output to composition size.
  - `computeNativeOverlayPresentationMetrics` computes visible overlay texture size, origin, and scale.
  - `mapViewportToCanvas` maps Flutter-local viewport points into composition pixels.
- `lib/features/viewport/application/viewport_panel_controller.dart`
  - owns `ViewportTransformState` with `zoomMode`, `manualScale`, and `pan`.
  - implements cursor-anchored zoom, fit snapping, actual-size snapping, and pan.
- `lib/features/viewport/application/viewport_input_session.dart`
  - maps Flutter pointer positions to canvas document pixels before posting input.
  - sends `EnginePointerCoordinateSpace.canvasDocumentPixels`.
  - keeps pan session and zoomed-out smoothing in Dart.
- `lib/features/viewport/presentation/viewport_panel.dart`
  - computes display metrics every layout.
  - resizes native canvas and overlay outputs based on zoomed canvas rect.
  - positions one canvas texture at `metrics.canvasRect`.
  - positions a second overlay texture at `overlayMetrics.visibleRect`.

The bridge and native code already contain partial support for native ownership:

- `lib/shared/engine/engine_input.dart` and `EngineCore/include/engine_api.h`
  already define `engineOutputPixels` / `ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS`.
- `lib/shared/engine/engine_service.dart`
  exposes `init` and `resizeOutput` overlay fields.
- `windows/runner/engine_plugin.cpp`
  parses `overlayWidth`, `overlayHeight`, `overlayCanvasOrigin*`, and `overlayScale*`.
  Render thread currently reads canvas and overlay through `engine_render_frame_split`.
- `EngineCore/include/engine_api.h`
  exposes `engine_resize_split` and `engine_render_frame_split`.
- `EngineCore/src/rendering/renderer.cpp`
  has `Renderer::setViewportLayers`, `m_renderFBO`, `m_overlayFBO`,
  `m_overlayCanvasOrigin`, and `m_overlayScale`.
  Overlay pointer routing converts canvas-space events to overlay output coords.
  Active raster-layer routing consumes canvas document pixels today.

Current behavior pressure:

- Zoomed-in display can create enormous Flutter canvas rects, so Dart clamps native texture size separately.
- Canvas and overlay are two readback textures, with extra origin/scale coordination.
- Transform truth exists in both Dart and native overlay code.
- Pointer mapping happens in Flutter, while native still needs related transform data for overlay and brush preview.

## Target Design

Native should keep a small viewport camera model separate from durable document state:

```text
ViewportCamera
  output_width_px
  output_height_px
  device_pixel_ratio or logical_to_output scale, if needed
  composition_width
  composition_height
  zoom_mode: fit | manual
  display_scale
  pan or document center
  visible_composition_rect
  output_to_composition transform
  composition_to_output transform
```

Preferred API shape:

- Keep operations typed and semantic.
- Add small bridge methods only when each method has a real product command.
- Good candidates:
  - `resizeViewportOutput(width, height, devicePixelRatio)`
  - `setViewportCamera(...)` if the UI needs to restore a saved camera
  - `panViewportBy(deltaOutputX, deltaOutputY)`
  - `zoomViewportAt(anchorOutputX, anchorOutputY, zoomFactor)`
  - `resetViewport()`
  - `setViewportActualSize()`
  - Native/host-only viewport camera snapshot hooks for tests, not a public Dart `EngineService` method

Do not add `executeViewportCommand(String, Map)` or a native command router.

## Phases

### Phase 0: Baseline And Parity Targets

Scope:

- Add this plan and tracker.
- Record current behavior with tests before changing ownership.
- Identify exact visual and input invariants to preserve.

Implementation notes:

- Keep current production behavior unchanged.
- Add missing tests only where they protect migration, not broad rewrites.
- Prefer pure math tests before widget or GL tests.

Guardrails:

- Do not change bridge payloads.
- Do not change texture sizing.
- Do not change pointer coordinate space.

Required validation:

- `flutter test -r compact test/features/viewport`
- `flutter test -r compact test/shared/engine`
- Native build not required unless native files change.

Handoff:

- Tracker must list baseline tests run and any known failing tests.

### Phase 1: Native Viewport Camera Math, No Behavior Flip

Scope:

- Add a native pure math owner for viewport camera calculations.
- Keep Flutter as the production source of camera state.
- Port current Dart fit/manual/pan/zoom/clamp behavior into C++ tests.

Candidate files:

- New focused native files under `EngineCore/include/rendering/` and
  `EngineCore/src/rendering/`, or another existing math-appropriate location.
- Native tests under `EngineCore/tests`.
- No Windows host changes unless needed for compile wiring.

Behavior to match:

- Fit centers the composition for wide and tall viewport shapes.
- Manual pan preserves point mapping.
- Cursor-anchored zoom preserves document point under cursor.
- Fit and actual-size snap thresholds match current Dart behavior.
- Output-size clamp prevents oversize allocation.
- Invalid dimensions return a safe 1x1 or explicit invalid result, matching current semantics.

Guardrails:

- Keep `ViewportPanelController` and `viewport_transform.dart` behavior unchanged.
- Native type must not own project/document data.
- Native camera math must distinguish composition size, output size, and layer size.
- Do not allocate GL resources in the camera math type.

Required validation:

- Existing Flutter viewport tests.
- New native camera math tests in `EngineCore/tests`.
- Native core tests after CMake configuration:
  `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"`

Handoff:

- Tracker must name the native camera type and list parity cases covered.

### Phase 2: Bridge Native Camera Commands Behind Existing Rendering

Scope:

- Add typed bridge methods for native camera state updates.
- Keep Flutter texture positioning and canvas-space pointer path active.
- Use native camera state only for debug/parity, not production rendering yet.

Candidate files:

- `lib/shared/engine/engine_service.dart`
- `windows/runner/engine_plugin.cpp`
- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/src/rendering/renderer.cpp`
- `test/shared/engine`
- `EngineCore/tests`

Implementation notes:

- Add explicit ABI structs for camera state if more than a few fields cross the C ABI.
- Version structs with `struct_size` and `version`.
- Return useful status/errors through existing error conventions.
- If a Flutter-side snapshot is added, make it a debug/test mirror, not a second owner.

Guardrails:

- Flutter remains behavior source for pan/zoom in this phase.
- No generic viewport command bus.
- No duplicated persistent editor state in Riverpod beyond current `ViewportPanelState`.
- Native command failure must not be silently ignored when Dart state depends on it.

Required validation:

- `flutter analyze`
- `flutter test -r compact test/shared/engine`
- `flutter test -r compact test/features/viewport`
- Native ABI/core tests.

Handoff:

- Tracker must document each new method/channel/ABI entry and whether it is production-active or parity-only.

### Phase 3: Full-Viewport Native Canvas Presentation

Scope:

- Flip canvas presentation so native renders into a viewport-sized output surface.
- Flutter positions a single canvas texture as `Positioned.fill` or equivalent full viewport surface.
- Native camera decides visible composition rect, clamp, and sampling.
- Keep overlay split texture if needed for risk control.

Candidate files:

- `ViewportPanel` texture layout and resize scheduling.
- `EngineService.resizeOutput` arguments.
- `windows/runner/engine_plugin.cpp` texture buffer sizing.
- `Renderer::setViewportLayers` or a new direct viewport-output path.
- `PresentPass` if sampling/cropping belongs there.

Behavior to preserve:

- Fit view looks identical to current fit view.
- Manual pan/zoom keeps cursor anchor.
- Empty project viewport actions still render in Flutter.
- No huge texture allocation at extreme zoom.
- Viewport resize does not resize composition or committed pixels.

Guardrails:

- Keep previous path available until tests and manual verification pass.
- Do not delete overlay path in this phase.
- Do not change pointer coordinate space yet unless Phase 4 is included deliberately.
- Do not let native camera state affect saved project data.

Required validation:

- `flutter test -r compact test/features/viewport`
- Widget test replacing "zoomed-in viewport does not request oversized native texture" with
  "zoomed-in viewport requests viewport-sized native output".
- Native GL tests if `PresentPass`, FBO sizing, or render pass behavior changes.
- `flutter build windows --debug`
- Manual smoke: fit, zoom in/out, pan, resize window, draw stroke, undo stroke.

Handoff:

- Tracker must record whether old canvas-rect texture positioning still exists and why.

### Phase 4: Output-Space Pointer Input

Scope:

- Send viewport-local/output-space pointer events to native.
- Native maps output pixels to composition pixels and then active layer pixels.
- Keep Flutter gating for tool selection, active layer acceptance, focus, and stroke lifecycle.

Candidate files:

- `ViewportInputSession`
- `engine_input.dart`
- `Renderer::routePointerToActiveRasterLayer`
- `Renderer::routePointerToViewportOverlay`
- Engine input tests.

Implementation notes:

- Use `EnginePointerCoordinateSpace.engineOutputPixels`.
- Preserve pointer id, kind, timestamp, pressure, tilt, orientation, buttons, and modifiers.
- Convert logical viewport pixels to native output pixels deliberately.
- Native should reject or ignore down events outside the visible composition, matching current `requireInside` behavior.
- Native should clamp move/up/cancel during active strokes as current Flutter logic does.
- Decide where zoomed-out smoothing lives. Prefer native once it owns output-to-document mapping.

Guardrails:

- Do not start strokes outside drawable composition.
- Do not drop terminal up/cancel events for active strokes.
- Do not record undo when terminal pointer was not accepted by native.
- Do not regress stylus tilt/orientation payloads.

Required validation:

- `flutter test -r compact test/features/viewport/application/viewport_input_session_test.dart`
- `flutter test -r compact test/shared/engine/engine_input_test.dart`
- Native tests for output-to-composition and composition-to-layer mapping.
- Manual smoke: brush, eraser, smudge/blur if active, hover cursor, pan with middle mouse, space-pan.

Handoff:

- Tracker must state active pointer coordinate space and any remaining canvas-space callers.

### Phase 5: Unified Native Overlay Presentation

Scope:

- Remove separate overlay texture/readback from production presentation.
- Render brush cursor, native gizmos, and debug overlays into the same viewport output path.
- Retain ImGui only for allowed debug tooling, not production panels.

Candidate files:

- `ViewportPanel` overlay `Texture` removal.
- `EngineState.overlayTextureId` cleanup only when no longer used.
- `windows/runner/engine_plugin.cpp` split texture path.
- `engine_render_frame_split` replacement or deprecation.
- `Renderer::renderViewportOverlayFrame`.

Guardrails:

- Do not remove split APIs until all callers are gone or compatibility is intentionally kept.
- Brush cursor position and scale must match Phase 4 pointer mapping.
- Overlay dirty rendering must still refresh when only cursor/overlay changes.
- Avoid an extra full-frame readback solely for overlay if canvas did not change unless the unified path requires it and performance is accepted.

Required validation:

- Viewport widget tests for single texture host.
- Native GL tests for overlay render into full viewport output.
- Manual smoke: hover brush cursor over transparent canvas, pan/zoom cursor scaling, draw stroke, resize.
- Check bridge transport metrics/readback logs for double-readback removal.

Handoff:

- Tracker must list removed overlay fields/APIs or explain why any remain.

### Phase 6: Flutter Cleanup And Contract Freeze

Scope:

- Delete obsolete Flutter viewport camera math after native production path is stable.
- Keep only Flutter-side helpers needed for layout, input capture, and tests.
- Update docs to make native viewport ownership the current contract.

Candidate files:

- `viewport_transform.dart`
- `viewport_panel_controller.dart`
- `viewport_panel.dart`
- `engine_service.dart`
- `cpp_flutter_bridge.md`
- `flutter_guidance.md`
- `native_core.md`
- `docs/index.md` through `python tools/rebuild_project_structure.py`

Guardrails:

- Do not delete Dart tests until equivalent native or bridge tests exist.
- Do not leave stale docs saying Flutter maps pointer positions to canvas pixels.
- Do not leave overlay texture IDs in app state if no production caller uses them.
- Keep hotkey routing through editor shell.

Required validation:

- `flutter analyze`
- `flutter test -r compact`
- Native core and GL tests.
- `flutter build windows --debug`
- Manual smoke checklist from Phase 3 and Phase 4.

Handoff:

- Tracker must mark migration complete only after stale docs and tests are updated.

## Cross-Phase Test Matrix

Keep this behavior covered throughout migration:

- Fit mode centers wide and tall compositions.
- Reset view returns to fit and zero pan.
- Actual size maps one composition pixel to one output pixel when possible.
- Cursor-anchored zoom preserves the composition point under the cursor.
- Pan changes view without changing composition/layer dimensions.
- Extreme zoom does not allocate output larger than the viewport target policy allows.
- Window resize changes presentation buffers only.
- Pointer down outside composition does not start a brush stroke.
- Pointer move/up after an active stroke clamps to drawable layer bounds.
- Terminal pointer events are awaited before recording brush undo.
- Hover brush preview remains aligned with composition content.
- Overlay-only changes can refresh without stale canvas assumptions.

## Handoff Rules

At the end of every phase:

1. Update [native_viewport_ownership_tracker.md](native_viewport_ownership_tracker.md).
2. Record files changed and tests run.
3. Record any intentionally deferred behavior.
4. State the current production path in one sentence.
5. Leave old and new paths both documented when both still exist.
6. If a phase changes file structure, run `python tools/rebuild_project_structure.py`.

Stop and document before continuing if:

- Native and Flutter camera math disagree in parity tests.
- Input mapping differs by more than sub-pixel tolerance at fit, pan, or cursor-zoom anchors.
- Brush strokes start outside composition bounds.
- Resize can return an empty texture frame.
- Presentation readback races resize/dispose.
- A proposed helper only forwards one call without protecting an ABI, GL lifetime, or test boundary.
