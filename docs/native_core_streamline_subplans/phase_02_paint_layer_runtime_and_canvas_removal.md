# Phase 02: Paint Layer Runtime And Canvas Removal

Goal: kill `Canvas` as the target abstraction. Replace it with paint layer/runtime surface ownership for project-owned editable pixels: drawing, fill/erase, selections, raster mask authoring, and saved paint content.

Before starting, read the master plan, `docs/native_core_streamline_progress.md`, and `docs/native_core_streamline_audit.md`. Do not start if the audit does not exist.

Imported still images, image sequences, and video are not paint layers. They are read-only source/media layers. Users paint above them, use paint/mask layers as mattes, or later attach paint tracks that remain separate edit payloads.

## Scope

- Identify what remains in `Canvas`: paint targets, brush programs, brush runtime resources, stroke session, mesh/UBO setup, PNG import/export, brush preset IO, context backup.
- Create the replacement owner around current behavior, likely `PaintLayerRuntime` and a lower-level `PaintSurfaceRuntime` if that split removes real complexity.
- Make brush editing one mode on the paint runtime, not the owner of the paint layer.
- Split IO out first: PNG import/export and brush preset save/load should not live in the paint drawing owner.
- Move active stroke session state behind a small direct owner or functions if it reduces update complexity.
- Keep hot paint update direct. Do not introduce observer/event layers.
- Remove `Canvas` from new public/native call sites. Temporary aliases are acceptable only as migration shims with deletion criteria.
- Replace `Renderer::getCanvas()` consumers before deleting `Canvas`. Current engine API brush settings/preset commands still fetch the active canvas directly; they need a brush settings / preset owner on the paint runtime or renderer-facing edit context.
- Add explicit source/edit boundary docs in code comments where media sources and paint payloads meet.

## Candidate Files

- `EngineCore/include/rendering/canvas.h`
- `EngineCore/src/rendering/canvas.cpp`
- `EngineCore/include/rendering/raster_layer_runtime.h`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/src/rendering/raster_paint_targets.cpp`
- `EngineCore/src/brush_engine/*`
- `EngineCore/src/io/png_io.cpp`

## Defer

- Media source layer implementation beyond boundary definitions.
- Vector/text runtime.
- Direct bridge/API rename from `Canvas`.
- Selection and mask editing behavior beyond ownership seams.

## Tests

- Brush stroke sampler unit tests.
- Live canvas brush WGL test.
- Import-then-paint WGL test.
- Context restore canvas test.
- Project IO raster round-trip tests.

## Exit Criteria

- Raster drawing owner no longer owns file dialog/project policy.
- PNG and preset IO are outside the hot drawing class.
- `Canvas` is gone or reduced to a temporary wrapper with no independent policy.
- No engine API command handler needs the active `Canvas` object just to get/set brush settings or load brush presets.
- The replacement runtime hosts brush-painted/project-owned pixels.
- Imported media remains read-only source data and is not silently converted into editable paint layer storage.
