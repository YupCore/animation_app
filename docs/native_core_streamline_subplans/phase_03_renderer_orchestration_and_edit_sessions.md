# Phase 03: Renderer Orchestration And Edit Sessions

Goal: shrink `Renderer` to frame orchestration and make edit/session state explicit after paint layer runtime ownership exists.

Before starting, read the master plan, `docs/native_core_streamline_progress.md`, and `docs/native_core_streamline_audit.md`. Do not start if the audit does not exist.

## Scope

- Move paint runtime binding/lookup into a small project runtime helper with stable keys.
- Move pointer coordinate conversion and stroke begin/move/end state into an edit session helper owned by `Renderer`.
- Move project save/load/import payload glue out of `Renderer`.
- Remove or replace the old dialog callback / pending save-load path if it is no longer used by the bridge. Do not preserve it as hidden renderer policy.
- Keep `Renderer::readPixels` as an explicit presentation/readback boundary until the Windows host path changes, but isolate row-copy and FBO/pack-state details from frame orchestration.
- Keep `Renderer` responsible for frame tick, output FBO/readback, pass initialization, dirty decisions, and high-level document ownership.
- Keep revision/cache invalidation decisions explicit at edit-session boundaries: stroke commit, import commit, effect edit, layer transform edit, active frame change.
- Do not let `Renderer` become the future timeline/undo command bus. It may call mutation helpers, but it should not own UI policy.

## Candidate Files

- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/rendering/raster_layer_runtime.h`
- `EngineCore/include/rendering/readback_buffer.h`
- `EngineCore/src/rendering/readback_buffer.cpp`
- `EngineCore/include/project/*`
- `EngineCore/src/io/project_io.cpp`

## Defer

- Flutter command changes.
- Async asset import.
- Replacing readback presentation.
- Full undo stack and timeline command model.

## Tests

- `renderer_raster_layer_test.cpp`
- `engine_project_create_test.cpp`
- `image_import_test.cpp`
- WGL live brush, import, and cached presentation tests.

## Exit Criteria

- `Renderer` no longer performs repeated vector scans or rollback-heavy IO payload logic inline.
- `Renderer` no longer owns dead dialog/file-pending state, and engine API command routing does not use `Renderer::getCanvas()` as a general brush command gateway.
- Pointer session changes remain local and testable.
- Dirty/revision updates happen through explicit edit commit points.
- Imported media layers remain read-only; renderer routes paint input only to paint/mask payloads or explicit attached paint tracks when those exist.
- Frame render path still presents the same output.
