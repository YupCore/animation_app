# Phase 00: Baseline Audit And Contracts

Goal: record current native behavior and make hidden contracts visible before moving code. Baseline must support a more invasive runtime refactor without guessing.

Before starting, read `docs/native_core_streamline_refactor_master_plan.md` and `docs/native_core_streamline_progress.md`.

## Scope

- Build a file responsibility map for `Renderer`, `Canvas`, `CompositionRenderer`, `RasterPaintPass`, `FrameCache`, project IO, brush asset loading, engine API command handling, presentation/readback, and GL wrappers.
- Mark current GL call locations and classify them as wrapper, pass, debug, or leak.
- Write explicit contracts for pass state, paint runtime lookup, cache invalidation, media source immutability, and context restore.
- Record every current `Canvas` responsibility and decide which future owner should take it: paint layer runtime, brush edit session, IO/assets, project runtime, render pass, or debug.
- Record every `engine_api.cpp` path that currently reaches `Canvas` directly, especially brush settings and brush preset commands.
- Record every current project raster payload identity path: `Layer::payload_index`, `RasterLayer::payload_token`, `RasterFrameExposure::raster_payload_index`, runtime bindings, frame cache keys, and project IO chunk keys.
- Record asset resolver and brush-tip loader boundaries, including placeholder `uid://` behavior and any CPU decode code that creates GL textures.
- Record IDs/revision fields that already exist and gaps needed for future keyframes, undo, masks, adjustment layers, and cache invalidation.
- Do not move production code in this phase unless needed to add tests or comments around a real bug.

## Output

- Create `docs/native_core_streamline_audit.md`.
- Update `docs/native_core_streamline_progress.md` with Phase 00 status, failing baseline tests if any, and Phase 01 handoff notes.
- A table of pass state contracts.
- A `Canvas` responsibility disposal table.
- A read-only media boundary note: imported stills, image sequences, and videos are source layers; editable pixels live in paint/mask payloads.
- A stable identity and revision audit for project/composition/layer/raster/effect/mask/property.
- A project IO payload audit proving whether all exposed raster payloads can round-trip.
- A list of active `Canvas` API dependencies that must be replaced before `Canvas` deletion.
- A list of tests that protect the behavior each later phase relies on.

## Tests

- `engine_core_tests`
- `engine_gl_tests`
- Existing WGL tests for live brush stroke, project IO, frame cache, effect visibility, onion skin, import, and context restore.

## Exit Criteria

- Current responsibilities and GL state dependencies are documented.
- Any failing baseline test is recorded before refactor work starts.
- No architecture changes have been introduced just to make the audit look complete.
