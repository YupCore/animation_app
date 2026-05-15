# Phase 08: Validation, Tests, And Regression Gates

Goal: lock in the refactor with tests and lightweight diagnostics.

Before starting, read the master plan, `docs/native_core_streamline_progress.md`, and `docs/native_core_streamline_audit.md`. Do not start if the audit does not exist.

## Scope

- Add missing non-GL tests for any helper extracted from `Renderer`, `Canvas`, or `CompositionRenderer`.
- Add WGL tests only for behavior that genuinely needs GL.
- Keep render debug logging opt-in and cheap when disabled.
- Add focused regression tests for GL state contracts fixed during this streamline refactor.
- Refresh `docs/index.md` after file moves.
- Add tests for runtime payload lookup, property address stability, revision increments, and cache key invalidation when those foundations are added.
- Add tests proving project IO round-trips every exposed paint payload, not only one raster chunk per layer.
- Add tests proving engine API brush settings/preset commands no longer require `Renderer::getCanvas()` once `Canvas` is removed.
- Add non-GL brush asset decode tests for GIH/GBR/ABTT paths if Phase 06 separates decode from GL upload.
- Add manual QA notes for drawing, import, effect, onion skin, and cache behavior when an implementation phase changes render flow.

## Candidate Files

- `EngineCore/tests/*`
- `EngineCore/src/rendering/render_debug.cpp`
- `EngineCore/include/rendering/render_debug.h`
- `docs/index.md`

## Test Gate

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"
```

## Exit Criteria

- Refactor phases are protected by tests that cover behavior, not just compile success.
- Debug logs stay opt-in.
- New docs reflect current project shape.
- Future feature foundations have at least one regression test each before new feature work builds on them.
