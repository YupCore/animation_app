# Layer Transform Gizmo Review Pass Plan

Status: planning only. No implementation changes in this step.

## Goal

Run a full production-readiness review of the layer transform gizmo path (Flutter UI/input, bridge, native overlay/transform math, and history semantics), then fix issues and add tests until the feature is clean, streamlined, and free of critical bugs.

## Scope

- Flutter viewport transform state and controls
  - `lib/features/viewport/domain/viewport_transform_tool.dart`
  - `lib/features/viewport/application/viewport_panel_controller.dart`
  - `lib/features/viewport/presentation/viewport_panel.dart`
  - `lib/features/viewport/presentation/viewport_transform_controls.dart`
- Hotkeys + tool scope behavior
  - `lib/features/editor_shell/application/editor_hotkey_controller.dart`
- Bridge contract and validation
  - `lib/shared/engine/engine_service.dart`
  - `windows/runner/engine_plugin.cpp`
  - `EngineCore/src/engine/engine_api_validation.cpp`
  - `EngineCore/src/engine_api.cpp`
- Native transform overlay/gizmo runtime
  - `EngineCore/src/rendering/renderer.cpp`
  - `EngineCore/src/rendering/renderer_camera.cpp`
  - `EngineCore/src/rendering/renderer_brush_input.cpp`
  - `EngineCore/src/rendering/gizmo_overlay.cpp`
- Current tests and new tests
  - Flutter: viewport/hotkey/rebuild/engine_service tests
  - Native: `EngineCore/tests/engine_command_test.cpp`

## Review Strategy

## 1) Baseline + Repro Safety

- Freeze baseline on current `phase 7` commit behavior.
- Run targeted existing suites first to detect regressions introduced during review fixes.
- Keep known unrelated native failure (`BrushStrokeSamplerTest.MaskDynamicsPackPerStamp`) tracked separately so it does not hide gizmo regressions.

## 2) Static Code Audit (Risk-Ordered)

### P0 audit targets (critical correctness)

- Pointer/drag lifecycle correctness:
  - drag begin/update/end/cancel behavior across tool switch, composition switch, app focus loss.
- Transform application safety:
  - hidden/locked/inactive layer guards remain enforced in all transform modes.
- Undo/history correctness:
  - exactly one logical history entry per completed gizmo drag;
  - no accidental commits when transform does not change.
- Bridge validation:
  - invalid mode/bounds/space/snap payloads fail loudly and safely.

### P1 audit targets (high-value robustness)

- Overlay sync state:
  - no stale active layer/composition IDs across project changes;
  - no missing sync on init/restore.
- Transform state persistence keying:
  - verify unsaved project keying does not leak transform settings across different unsaved sessions.
- Bounds fallback behavior:
  - consistent source/content bounds fallback and cache invalidation.

### P2 audit targets (quality/cleanliness)

- Remove redundant branches / simplify control flow where behavior is unchanged.
- Ensure rebuild ownership remains narrow (no panel-wide churn for local transform interactions).
- Tighten error context strings for transform-specific failures.

## 3) Dynamic Validation Matrix

- Tool mode matrix: Rect / Translate / Rotate / Scale.
- Layer state matrix: visible+editable, hidden, locked, no active layer.
- Composition matrix: active composition vs inactive composition target.
- Input matrix:
  - hover / down / move / up / cancel
  - tool switch mid-drag
  - focus loss mid-drag
  - active layer switch mid-drag
- Camera matrix:
  - pan/zoom behavior while transform tool active
  - cursor-anchored zoom interactions do not conflict with overlay capture.

## 4) Additional Tests To Add (if missing after audit)

### Flutter tests

- `test/features/viewport/application/viewport_panel_controller_test.dart`
  - add coverage for project-key persistence isolation across unsaved session transitions.
  - add coverage for overlay sync dedupe and force-sync paths across engine init transitions.
- `test/features/viewport/presentation/viewport_panel_widget_test.dart`
  - add pointer cancel / focus-loss transform path coverage for history commit guard behavior.
- `test/features/editor_shell/application/editor_hotkey_controller_test.dart`
  - add transform hotkey scope checks when non-viewport window active + text-input guard active.
- `test/features/editor_shell/presentation/editor_rebuild_churn_test.dart`
  - extend churn assertions for transform bounds/space/snap toggles, not only mode changes.

### Native tests

- `EngineCore/tests/engine_command_test.cpp`
  - gizmo (translate/rotate/scale) drag applies transform and commits expected transform deltas.
  - gizmo cancel restores starting transform (parity with rect cancel test).
  - mode switch while gizmo drag active cancels and restores start transform.
  - composition/layer retarget during active gizmo drag cancels safely without mutation.
  - invalid/degenerate transform decomposition paths do not corrupt layer state.

## 5) Cleanup and Streamlining Pass

- Apply only changes that reduce complexity or fix concrete defects.
- Inline/remove abstractions that only pass through values.
- Keep Flutter/native ownership boundaries strict:
  - no direct platform calls from arbitrary widgets;
  - no UI policy in native.

## 6) Verification Gate (must pass before sign-off)

- `flutter analyze`
- Focused Flutter tests for viewport/hotkey/rebuild/engine_service
- Full Flutter tests
- Native build + targeted transform overlay/gizmo tests
- Full native `ctest` (with separate note for unrelated baseline failures if unchanged)
- `flutter build windows --debug` sanity

## Deliverables

- Findings report ordered by severity:
  - critical bugs
  - implementation flaws
  - simplification opportunities
  - residual risks
- Code/test fixes for all accepted P0/P1 issues.
- Final “production readiness” checklist with explicit pass/fail per gate.
