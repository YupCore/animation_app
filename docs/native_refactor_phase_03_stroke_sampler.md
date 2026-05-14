# Native Refactor Phase 03 Subplan: Extract Non-GL Brush Stroke Pipeline

Master reference: `docs/native_core_refactor_master_plan.md` (Phase 3).

## Phase Goal

Move stroke sampling, stamp generation, fade math, and packed stamp assembly out of `Canvas` GL ownership into direct brush-engine CPU code, while leaving actual GL draw/composite passes in `Canvas` for this phase.

## Boundaries

- No DTO/envelope or duplicated runtime schema.
- No manager/factory/service layers.
- No one-line alias wrappers.
- No heap allocation in serialization paths.
- No change to Windows present/readback path.
- No move of raster paint GL passes yet (deferred to Phase 4).
- No hidden per-dab heap churn in hot sampling loops; caller owns output buffers and reserves capacity.

## Files To Touch

Required:

- `EngineCore/include/brush_engine/stroke_pipeline.h` (new)
- `EngineCore/src/brush_engine/stroke_pipeline.cpp` (new)
- `EngineCore/include/brush_engine/stamp_packing.h` (new)
- `EngineCore/src/brush_engine/stamp_packing.cpp` (new)
- `EngineCore/include/rendering/canvas.h`
- `EngineCore/src/rendering/canvas.cpp`
- `EngineCore/include/utils/utilities.h`
- `EngineCore/tests/brush_stroke_sampler_test.cpp` (new)
- `EngineCore/tests/brush_stamp_packing_test.cpp` (new)
- `EngineCore/tests/CMakeLists.txt`

Optional (only if assertions need extension):

- `EngineCore/tests/utilities_test.cpp`

## New Types And Functions (Must Add)

Add only these production types/functions in this phase.

1. `struct BrushStamp`
- Why needed: replaces `Canvas::StampData` so stamp payload is brush CPU runtime state, not canvas-internal GL state.
- Fields: same durable per-stamp CPU fields currently carried in `StampData` (position, size, flow/opacity, rotation/aspect, mask values, color/mix/smudge, previous dab offset, stroke direction, seed, distance).

2. `struct BrushStrokeState`
- Why needed: owns stroke-progress invariants now spread across many `Canvas` members (`m_currentStroke`, smoothing/filter history, spacing remainder, stroke distance, first-stamp deferral, timed-dab progression, dirty bounds, fade-out stamp list).
- Rule: plain struct, direct fields, no virtual methods, no heap-owning wrapper layer.

3. `void reset_stroke_state(BrushStrokeState& state, int canvasWidth, int canvasHeight)`
- Why needed: nontrivial invariant reset logic currently duplicated across `resetStroke`, `beginStroke`, and stroke end paths.
- Not a one-line alias: must reset all coupled state consistently.

4. `float emit_brush_stamp(const BrushSettings& settings, BrushStrokeState& state, std::vector<uint32_t>& packedOut, glm::vec2 position, float pressure, float speed, float tiltMag, float distanceFromStart, float strokeAngle, const StrokePoint* sourcePoint)`
- Why needed: migrates current `Canvas::emitStamp` algorithm (size/opacity dynamics, rotation mode, fade, dirty bounds, optional fade-out storage, packed-word append).
- Returns stamp size to preserve existing caller behavior.

5. `void sample_stroke_segment_catmull_rom(const BrushSettings& settings, BrushStrokeState& state, const StrokePoint& p0, const StrokePoint& p1, const StrokePoint& p2, const StrokePoint& p3, std::vector<uint32_t>& packedOut)`
- Why needed: moves Catmull-Rom stroke resampling and spacing loop out of `Canvas::update` hot block.
- Must preserve spacing remainder and distance accumulation behavior.

6. `void emit_timed_dab_if_due(const BrushSettings& settings, BrushStrokeState& state, double currentTimeSeconds, std::vector<uint32_t>& packedOut)`
- Why needed: timed-dab/airbrush emission rules are nontrivial and tied to stroke state; isolates CPU rule path from GL pass submission.
- Rule: consume monotonic time input from caller; do not read global clocks inside helper.

7. `void append_packed_stamp(...)`
- Why needed: moves shader ABI packing for color/smudge stamp words from generic utilities to brush-specific packing module.
- Must preserve `PACKED_STAMP_SIZE` word layout exactly.

8. `void append_packed_coverage_stamp(...)`
- Why needed: same as above for coverage-only stamp payload.
- Must preserve `PACKED_COVERAGE_STAMP_SIZE` word layout exactly.

9. `void append_packed_soft_segment(...)`
- Why needed: same as above for swept soft-mask segment payload.
- Must preserve `PACKED_SOFT_SEGMENT_SIZE` word layout exactly.

10. `float compute_start_fade_multiplier(...)` and `float compute_end_fade_multiplier(...)`
- Why needed: explicit extraction of current fade curve rules used during stamp emission and force-fade rebuild.
- Not aliases: contain brush-size-scaled fade distance and smoothing interpolation.

11. `float compute_curvature_spacing_factor(...)`
- Why needed: keeps current elongated-brush curvature spacing correction with a stable, testable function boundary.

## Functions/Types To Delete Or Inline

1. Remove `Canvas::StampData`.
- Replace with `BrushStamp` storage in `BrushStrokeState`.

2. Remove packing entrypoints from `Utilities` used only by brush stamp ABI.
- Move `pushPackedStamp`, `pushPackedCoverageStamp`, and `pushPackedSoftSegment` to `brush_engine/stamp_packing.*`.
- Keep generic math packers (`packRotation`, `packUnorm16`, `packRgba8`, etc.) only if still needed elsewhere; otherwise move them too.

3. Remove local static stroke/fade helpers from `canvas.cpp` once callsites use brush pipeline functions.
- Includes start/end fade, Catmull-Rom curvature spacing helper, and sample spacing alpha helpers.

4. Keep GL-specific `Canvas` methods unchanged in responsibility.
- `renderBrushInstances`, `renderSoftMaskSegments`, `composite*`, `clearScratchRect` stay in `Canvas`.

## Implementation Steps

1. Add `BrushStamp` + `BrushStrokeState` in `brush_engine` headers with direct field ownership.
2. Move CPU-only helpers from `canvas.cpp` into `stroke_pipeline.cpp` (fade math, spacing alpha, curvature factor, rotation smoothing logic).
3. Move pack-layout functions from `Utilities` into `stamp_packing.cpp` and keep word layout constants from `core/constants.h`.
4. Update `Canvas` to own one `BrushStrokeState` member instead of scattered stroke members and `m_strokeStamps`.
5. Replace `Canvas::emitStamp` internals with calls to `emit_brush_stamp` (or delete method and call free function directly if simpler).
6. Replace Catmull-Rom segment loop/timed-dab CPU generation in `Canvas::update` and `Canvas::updateAirbrush` with calls into stroke pipeline functions.
7. Keep `Canvas` GL pass submission exactly as today: it consumes packed words, draws, composites, and manages render targets.
8. Validate fade-out rerender path still rebuilds packed instance data from stored `BrushStamp` sequence.

## Invariants To Enforce

- Packed word counts never change:
  - `PACKED_COVERAGE_STAMP_SIZE == 7`
  - `PACKED_SOFT_SEGMENT_SIZE == 8`
  - `PACKED_STAMP_SIZE == 14`
- Stroke distance accumulation monotonic for each stroke.
- Dirty bounds only expand for emitted dabs and remain clamped on composite stage.
- Rotation smoothing time filter remains stable across variable `dt`.
- Timed-dab mode emits at configured cadence without duplicate same-timestamp dabs.
- Deferred first-stamp logic for `RotationMode::StrokeDirection` remains behaviorally equivalent.
- Packed output growth is monotonic append-only during a stroke update call.

## Tests To Add/Run

Add:

1. `brush_stroke_sampler_test.cpp`
- Validates Catmull-Rom sampling emits expected stamp count range for controlled input path.
- Validates spacing remainder carry-over across segments.
- Validates timed dab cadence for fixed timestamps.
- Validates fade multiplier behavior at start/end zones.
- Validates rotation smoothing progression with deterministic timestamps.
- Validates zero extra emission when time does not advance.

2. `brush_stamp_packing_test.cpp`
- Validates packed buffer word counts for coverage/color/soft-segment payloads.
- Validates selected packed fields bitwise compatibility against known vectors (rotation wrap, RGBA8 packing, snorm offsets).

Keep/update:

- `utilities_test.cpp`: remove/adjust assertions that referenced moved brush-only packing APIs.

Run on Windows MSVC environment:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
```

Manual smoke after tests:

- Stroke draw still works with same brush presets.
- Force fade-out still visible and stable.
- Smudge and soft-mask brushes still render.
- Viewport presentation path unchanged.

## Expected Build/Compile Impact

- New `brush_engine` CPU source files added to native build.
- `canvas.cpp` size should drop materially (CPU math moved out).
- Test target gains two unit-test translation units.
- No C ABI changes in this phase.

## Migration Safety Rules

- Do not move any FBO/Shader ownership out of `Canvas` in this phase.
- Do not alter `engine_api` command surface.
- Do not change serialized brush runtime schema.
- Keep behavior-first migration: move code, then tighten only with tests proving equivalence.

## Handoff To Phase 4

Phase 4 should receive a clean CPU/GL seam:

- `Canvas` (or caller) provides packed stamp/segment buffers + scissor/dirty region.
- Raster paint pass code consumes those buffers without re-deriving stroke math.

## Exit Criteria

- `Canvas` no longer owns Catmull-Rom/stamp sampling algorithm details.
- Brush CPU pipeline lives under `brush_engine` and is unit-testable without GL context.
- Packed stamp ABI layout unchanged.
- Current drawing behavior is pixel-equivalent or visually equivalent.
- `engine_core_tests` pass on Windows.

## Simplification Check (Required Before Merge)

- No new manager/service/factory layer added.
- No duplicated stamp schema added.
- New helpers each hold nontrivial invariant logic.
- `Canvas` responsibilities narrower: GL pass orchestration + target ownership, not stroke math internals.
