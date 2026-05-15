# Phase 01: GL Pass Contracts And State Helpers

Goal: make OpenGL state ownership boring and local before larger class movement. Add shared pass utilities, not a generic render pass interface.

Before starting, read the master plan, `docs/native_core_streamline_progress.md`, and `docs/native_core_streamline_audit.md`. Do not start if the audit does not exist.

## Scope

- Add small helpers only where repeated pass setup exists now: target validation, fullscreen pass setup, sampler binding, alpha-over blend setup, additive coverage blend setup, and sRGB/depth/scissor defaults.
- Keep low-level GL calls in `rendering/gl/*`, render passes, debug, and tests.
- Replace release-path `glGet*` state preservation with explicit state setup where practical. Debug-only probes can remain behind `render_debug_enabled()`.
- Cache required uniform locations in pass/program structs. Do not use string lookups in frame draw loops.
- Add typed pass contracts for raster paint, fullscreen effects, layer composite, mask apply shape, present/readback. Each contract should list inputs, outputs, GL state, recreate behavior, and failure logs.
- Treat `Renderer::readPixels` and `ReadbackBuffer` as part of the presentation/readback boundary. Keep the Windows readback behavior stable, but document the exact FBO binding, pack alignment, row orientation, stride copy, and failure behavior.
- Keep pass entrypoints typed. Do not add `IRenderPass`, `RenderContext` bags, or generic `execute()` calls in this phase.

## Candidate Files

- `EngineCore/src/rendering/raster_paint_pass.cpp`
- `EngineCore/src/rendering/layer_composite_pass.cpp`
- `EngineCore/src/rendering/onion_skin_pass.cpp`
- `EngineCore/src/rendering/present_pass.cpp`
- `EngineCore/src/rendering/effect_pass.cpp`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/rendering/readback_buffer.h`
- `EngineCore/src/rendering/readback_buffer.cpp`
- `EngineCore/include/rendering/render_target_desc.h`
- `EngineCore/include/rendering/gl/*`

## Defer

- Generic render graph.
- Global GL state cache.
- Full material/pipeline abstraction.
- Base render pass interface.

## Tests

- WGL brush shader tests.
- Layer composite, present, effect, onion skin, and frame cache WGL tests.
- Add one focused regression if a known state leak is removed.

## Exit Criteria

- Every pass sets the state it depends on.
- State helpers remove repeated code without hiding resource ownership.
- Render-pass callers do not perform pass-internal GL state setup. `Renderer` raw GL use is limited to initialization, viewport/output, and the current readback boundary until a later phase owns it.
- No new manager or global mutable state.
