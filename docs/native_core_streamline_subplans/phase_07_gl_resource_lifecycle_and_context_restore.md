# Phase 07: GL Resource Lifecycle And Context Restore

Goal: make context loss/recreate behavior consistent without inventing a global hot-path owner.

Before starting, read the master plan, `docs/native_core_streamline_progress.md`, and `docs/native_core_streamline_audit.md`. Do not start if the audit does not exist.

## Scope

- Audit every GL resource wrapper for move-only behavior, descriptor storage, `destroy()` idempotency, and recreate failure handling.
- Standardize shader logging with program/pass name and source asset names.
- Keep backup CPU data only where restoration needs it.
- For brush textures and animated tips, store enough CPU descriptors/source references to recreate GPU resources without making IO loaders own long-lived GL policy.
- Ensure owners call recreate in a visible order: resources, passes, runtime targets, cached targets invalidated or recreated.
- Make frame cache behavior after context restore explicit.
- Ensure render-plan foundation objects do not store raw GL handles as durable project state.
- Make reusable target allocation helpers compatible with effect chains and future mask/tile/cache targets.

## Candidate Files

- `EngineCore/include/rendering/gl/*`
- `EngineCore/src/rendering/gl/*`
- `EngineCore/src/rendering/brush_program_set.cpp`
- `EngineCore/src/brush_engine/brush_runtime_resources.cpp`
- `EngineCore/src/io/animated_brush_tip_loader.cpp`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/src/rendering/canvas.cpp`
- `EngineCore/src/rendering/frame_cache.cpp`

## Defer

- Cross-platform context abstraction.
- Persistent mapped buffers.
- Global GL resource registry.
- Generic render graph resource aliaser.

## Tests

- `gl_resource_lifecycle_test.cpp`
- WGL shader/texture/framebuffer recreate tests.
- Canvas direct context restore test.
- Raster targets/programs recreate smoke test.

## Exit Criteria

- Every GL resource has clear create/destroy/recreate ownership.
- Context restore invalidates or restores cache and runtime targets deliberately.
- Context restore behavior for brush runtime textures is explicit and does not depend on stale shared texture objects.
- Shader failures name the pass/source enough to debug quickly.
- Effect/mask/cache target reuse has explicit ownership and does not rely on stale GL state.
