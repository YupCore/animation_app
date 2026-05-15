# Phase 06: Brush Resources And Shader ABI Cleanup

Goal: remove brush-specific duplication around resources, instance layout, and shader contracts while making brush one paint layer edit mode.

Before starting, read the master plan, `docs/native_core_streamline_progress.md`, and `docs/native_core_streamline_audit.md`. Do not start if the audit does not exist.

## Scope

- Keep `BrushSettings` durable and free of GPU resource ownership.
- Keep `BrushRuntimeResources` as derived texture state, but make ownership and context restore rules explicit.
- Split brush asset responsibilities where practical: URI/path resolution, CPU decode (`AnimatedBrushTipLoader`, PNG/GBR/GIH/ABTT parsing), and GL texture upload should not be fused into one context-sensitive IO path.
- Audit `AssetResolver` placeholder behavior. Keep only local asset resolution needed now, or clearly mark `uid://` fetch/upload as deferred so agents do not build against a fake cloud cache.
- Put packed stamp layout declarations near packing code and use them to build mesh attributes, so C++ packing and GLSL attributes cannot drift silently.
- Reduce repeated texture/mask uniform branch ladders in `RasterPaintPass` through a small brush draw/material state struct.
- Move brush settings and preset operations out of `Canvas` before `Canvas` removal. `engine_api.cpp` command handling should target the brush/edit owner, not a paint surface object.
- Keep brush sampling CPU tests fast and non-GL.
- Keep brush-specific code out of media source import/decode and layer composition paths.

## Candidate Files

- `EngineCore/include/brush_engine/brush.h`
- `EngineCore/include/brush_engine/brush_runtime_resources.h`
- `EngineCore/src/brush_engine/brush_runtime_resources.cpp`
- `EngineCore/include/io/animated_brush_tip_loader.h`
- `EngineCore/src/io/animated_brush_tip_loader.cpp`
- `EngineCore/include/assets/asset_resolver.h`
- `EngineCore/src/assets/asset_resolver.cpp`
- `EngineCore/include/brush_engine/stamp_packing.h`
- `EngineCore/src/brush_engine/stamp_packing.cpp`
- `EngineCore/include/rendering/brush_program_set.h`
- `EngineCore/src/rendering/brush_program_set.cpp`
- `EngineCore/src/rendering/canvas.cpp`
- `EngineCore/src/rendering/raster_paint_pass.cpp`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/assets/shaders/brush.vert`
- `EngineCore/assets/shaders/brush.frag`

## Defer

- Rewriting brush dynamics.
- New brush asset format.
- Shader permutation system beyond current real variants.
- Brush-specific ownership of paint layer runtime.

## Tests

- Brush stamp packing tests.
- Brush settings bridge serialization tests.
- Brush preset command tests that do not depend on `Canvas`.
- Brush shader WGL tests for texture, mask, smudge, blur, and soft mask behavior.

## Exit Criteria

- Mesh attribute layout is generated from or colocated with packing layout constants.
- Brush resource ownership is obvious.
- Brush asset decode can be tested without a GL context where the format permits it; GL upload remains context-owned.
- Adding a new mask/texture mode does not require editing scattered uniform reset branches.
- Paint layer runtime can support non-brush paint updates without pulling brush internals into those paths.
