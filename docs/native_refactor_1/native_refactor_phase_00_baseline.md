# Native Refactor Phase 00: Baseline And Guardrails

This subplan defines a no-architecture-change baseline for `EngineCore` before refactor phases start.

## Phase Intent

- Freeze current native behavior with focused tests and repeatable Windows build commands.
- Record exact ownership/responsibility map for current hot files so later moves are measurable.
- Capture known gaps instead of guessing during later phases.

Non-goal:

- No production refactor of renderer/canvas/ABI ownership.
- No new runtime structs, bridge APIs, or GL pass abstraction in this phase.

## New Types/Functions In This Phase

- New native types: none.
- New production native functions: none.
- New test helper functions: allowed only if they remove repeated nontrivial setup in tests; keep local to test files.

Reason:

- Phase 00 exists to lock baseline behavior, not to change architecture.

## Current File Responsibility Snapshot

Use this as the baseline reference for later phases.

- `EngineCore/src/rendering/canvas.cpp`
  - Owns stroke sampling, stamp generation, brush draw packing, brush shader usage, ping-pong paint targets, and PNG canvas save/load flow.
- `EngineCore/src/rendering/renderer.cpp`
  - Owns GL init, output/readback presentation path, canvas bootstrap, pointer lifecycle dispatch, and flush points around file ops.
- `EngineCore/src/engine_api.cpp`
  - Owns C ABI handle/status/error path, input batch validation, brush payload decode/encode dispatch, and save/load entrypoints.
- `EngineCore/include/brush_engine/brush.h`
  - Runtime brush state + in-place serialization, currently mixed with derived GPU resource fields.
- `windows/runner/engine_plugin.cpp`
  - Host bridge from Flutter method channel to C ABI commands.

## Files To Touch

Required:

- `docs/native_refactor_phase_00_baseline.md` (this file).
- `docs/native_refactor_progress.md` (new checklist/progress log for refactor phases).

Targeted test additions/edits (only if missing coverage is confirmed):

- `EngineCore/tests/engine_input_batch_test.cpp`
- `EngineCore/tests/engine_status_test.cpp`
- `EngineCore/tests/bridge_serialization_test.cpp`
- `EngineCore/tests/gl_integration_test.cpp`

Optional test files to add if existing tests cannot be extended cleanly:

- `EngineCore/tests/canvas_png_io_test.cpp`
- `EngineCore/tests/renderer_resize_behavior_test.cpp`

Rules for optional files:

- Add only when existing test files cannot cover behavior without large duplication.
- Keep tests mechanical and local; no reusable test frameworks or manager classes.

## Execution Checklist

1. Baseline command validation on Windows (MSVC environment)
- Run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && where cl && where lib && where link"`
- Pass condition:
  - `cl`, `lib`, `link` all resolve to MSVC toolchain paths.

2. Fresh configure for tests
- Run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"`
- Pass condition:
  - Configure succeeds with `ENGINECORE_BUILD_TESTS=ON`.

3. Build native tests
- Run:
  - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"`
  - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"`
- Pass condition:
  - `engine_core_tests` and `engine_gl_tests` build.

4. Run native tests
- Run:
  - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
  - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"`
- Pass condition:
  - All existing tests pass.

5. Coverage hardening for refactor-sensitive behavior
- Add/extend tests for:
  - Input batch validation failure cases (`engine_input_batch_test.cpp`).
  - ABI status/error propagation (`engine_status_test.cpp`).
  - Brush settings payload round-trip (`bridge_serialization_test.cpp`).
  - GL resource smoke/context lifecycle (`gl_integration_test.cpp`).
  - Viewport/output resize behavior not mutating document intent (test name scoped under renderer/bridge tests).
  - PNG save/load round-trip if practical without brittle pixel comparisons.
- Pass condition:
  - New tests are deterministic and pass under `x64-debug-tests` (and GL-specific where needed).

6. Behavior smoke after tests
- Verify manually in current app path:
  - Drawing still works.
  - Brush preset get/set/list/load still works.
  - Save/load PNG canvas still works.
  - Viewport resize still affects presentation output, not document semantics.

7. Log outcomes and known gaps
- Update `docs/native_refactor_progress.md` with:
  - Date + commit hash for baseline lock.
  - Command transcript summary (configure/build/test).
  - Added test list.
  - Known coverage gaps + explicit defer reason.

## Tests To Run

Native:

- `ctest --preset x64-debug-tests --output-on-failure` (from `EngineCore` with MSVC env active).
- `ctest --preset x64-debug-gl-tests --output-on-failure` (from `EngineCore` with MSVC env active).

Optional targeted reruns:

- `ctest --preset x64-debug-tests --output-on-failure -R engine_input_batch`
- `ctest --preset x64-debug-tests --output-on-failure -R engine_status`
- `ctest --preset x64-debug-tests --output-on-failure -R bridge_serialization`
- `ctest --preset x64-debug-gl-tests --output-on-failure -R WglOpenGLFixture`

## Compile/Build Impact

- Expected production compile impact: none.
- Expected test compile impact: low (extra test cases, optional new test TU).
- No C ABI or runtime struct layout change in this phase.

## Migration Safety Rules For This Phase

- Do not move production code across modules in phase 00.
- Do not rename exported ABI symbols.
- Do not split `canvas.cpp` yet; record behavior first.
- If a test requires behavior clarification, document current behavior and assert it explicitly.

## Deliverables

- `docs/native_refactor_phase_00_baseline.md` completed.
- `docs/native_refactor_progress.md` created and populated with baseline run.
- Guardrail tests added/updated and green.
- Known test gaps documented with explicit next-phase owner.

## Exit Criteria

- `engine_core_tests` passes on Windows.
- `engine_gl_tests` passes on Windows.
- No production architecture change shipped in this phase.
- Drawing/preset/save-load/resize baseline remains working.
- Gaps are documented, not hidden.

## Simplification Check

- Added abstraction count in production code: `0`.
- New forwarding layers/managers/factories: `0`.
- Serialization mirror structs added: `0`.
- Any helper added in tests must remove repeated setup, not wrap single-line calls.
