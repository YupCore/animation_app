# Native Core Streamline Progress

Use this as the refactor handoff hub. Every agent starting a phase should read:

1. `docs/native_core_streamline_refactor_master_plan.md`
2. This progress file
3. `docs/native_core_streamline_audit.md` once Phase 00 creates it
4. The current phase subplan under `docs/native_core_streamline_subplans/`
5. Any previous phase notes recorded here

Do not treat unchecked items as permission to skip the phase. Update this file at the end of each phase with status, changed files, tests run, deferred issues, and the next recommended phase.

## Shared Artifacts

- Audit document: `docs/native_core_streamline_audit.md`
- Master plan: `docs/native_core_streamline_refactor_master_plan.md`
- Subplans: `docs/native_core_streamline_subplans/`
- Generated project index: `docs/index.md`

## Status

- [x] Phase 00: Baseline Audit And Contracts
- [ ] Phase 01: GL Pass Contracts And State Helpers
- [ ] Phase 02: Paint Layer Runtime And Canvas Removal
- [ ] Phase 03: Renderer Orchestration And Edit Sessions
- [ ] Phase 04: Composition, Effects, And Cache Pipeline
- [ ] Phase 05: Project Runtime Payloads And IO Boundaries
- [ ] Phase 06: Brush Resources And Shader ABI Cleanup
- [ ] Phase 07: GL Resource Lifecycle And Context Restore
- [ ] Phase 08: Validation, Tests, And Regression Gates

## Phase Notes

### Phase 00

- Status: complete on 2026-05-15.
- Changed files:
  - `docs/native_core_streamline_audit.md`
  - `docs/native_core_streamline_progress.md`
- Tests run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
  - Result: 132/132 tests passed.
- Baseline notes:
  - `Renderer` still owns frame orchestration, output/readback, pass instances, active project, runtime binding rebuilds, project save/load/import callbacks, pointer edit routing, dialog pending state, and context restore coordination.
  - `Canvas` remains the temporary paint destination and owns paint targets, brush settings, brush runtime resources, brush programs/UBO, mesh layouts, stroke state, PNG import/export, brush preset IO, and context backup/restore.
  - `CompositionRenderer` currently combines traversal, payload resolve, effect ping-pong, onion-skin overlay scheduling, cache key work, and compositing.
  - GL calls are acceptable in wrappers, render passes, Renderer readback/presentation boundary, debug/test code, and temporary Canvas compatibility code. `AnimatedBrushTipLoader` is the notable asset/GL boundary leak because CPU decode directly creates GL textures.
  - Project runtime bindings can represent multiple raster payloads per layer, but project IO still stores one chunk per `(composition_id, layer_id)` and callbacks do not carry payload identity. Multiple exposed payloads cannot round-trip yet.
  - `engine_api.cpp` still blocks all command dispatch on `Renderer::getCanvas()` and uses Canvas for brush settings get/set and brush preset load.
- Deferred issues:
  - No production code moved in Phase 00.
  - Multi-payload project IO fix deferred to Phase 05.
  - Canvas removal deferred to Phase 02 after Phase 01 GL pass contracts.
  - Brush asset CPU/GPU split deferred to Phase 06.
- Next phase recommendation:
  - Begin Phase 01 with explicit pass state helpers/contracts only. Avoid `IRenderPass`; target repeated blend/sampler/fullscreen setup and document `PresentPass`, `RasterPaintPass`, and readback state behavior.

### Phase 01

- Status: not started.
- Depends on: Phase 00 audit pass state contracts.

### Phase 02

- Status: not started.
- Depends on: Phase 00 `Canvas` responsibility table and Phase 01 GL state contracts.

### Phase 03

- Status: not started.
- Depends on: Phase 02 paint runtime ownership shape.

### Phase 04

- Status: not started.
- Depends on: Phase 03 runtime/edit-session ownership and Phase 05 payload identity if cache key work broadens.

### Phase 05

- Status: not started.
- Depends on: Phase 00 payload identity audit.

### Phase 06

- Status: not started.
- Depends on: Phase 00 brush asset/API dependency audit.

### Phase 07

- Status: not started.
- Depends on: Phase 01 pass contracts and Phase 06 brush resource ownership notes.

### Phase 08

- Status: not started.
- Depends on: all implementation phases and their deferred issue notes.
