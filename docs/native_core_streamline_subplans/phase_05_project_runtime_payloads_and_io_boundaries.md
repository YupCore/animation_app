# Phase 05: Project Runtime Payloads And IO Boundaries

Goal: keep durable project state separate from runtime payloads, IO mechanics, and future animatable property identity.

Before starting, read the master plan, `docs/native_core_streamline_progress.md`, and `docs/native_core_streamline_audit.md`. Do not start if the audit does not exist.

## Scope

- Keep `ProjectDocument` as durable truth.
- Replace repeated runtime lookup functions with one direct runtime payload table API.
- Move save/load paint payload source/sink callbacks out of `Renderer`.
- Fix project IO payload identity before adding timeline payload behavior: source/sink callbacks and file chunks must identify the concrete paint payload (`payload_index`, `payload_token`, or a replacement stable payload ID), not just composition/layer.
- Round-trip every `RasterFrameExposure::raster_payload_index` payload, including non-canonical frame exposures used by onion skin and future frame-by-frame drawing.
- Keep image scaling/import helpers outside frame orchestration.
- Ensure viewport/output size never mutates document/composition/raster dimensions.
- Add stable IDs for future composition/layer/effect/mask/property references.
- Add property path/address conventions for keyframes and undo without implementing the full keyframe or undo systems.
- Keep `LayerKind` ready for Paint, Image, Video, Text, Shape, Adjustment, and Audio while only wiring behavior that exists.
- Keep imported media source references distinct from editable paint payload references.
- Add revision fields or revision rules for layer transform, raster content, effect stack, mask stack, and composition structure.

## Candidate Files

- `EngineCore/include/project/*`
- `EngineCore/src/project/project_document.cpp`
- `EngineCore/include/rendering/raster_layer_runtime.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/io/project_io.h`
- `EngineCore/src/io/project_io.cpp`
- `EngineCore/include/io/png_io.h`
- `EngineCore/src/io/png_io.cpp`

## Defer

- Large legacy format migration.
- Video/media asset providers.
- Text/vector layer schemas.
- Full keyframe interpolation.
- Full undo/redo history storage.

## Tests

- Project document serialization tests.
- Project IO round-trip tests.
- Project IO multi-exposure payload round-trip test.
- Renderer paint layer tests.
- Image import tests.

## Exit Criteria

- One runtime lookup path exists.
- Project IO does not depend on renderer internals and does not lose non-canonical exposed paint payload pixels.
- Save/load/import failures surface explicitly and leave project/runtime state unchanged.
- Imported media source metadata and editable paint payloads are not conflated.
- Future keyframes and undo have stable native property targets to point at.
- Cache invalidation has exact revision owners instead of composition-wide guesses where practical.
