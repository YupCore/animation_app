# Old Smudge Modes Logic Reference

This folder captures the known-good smudge/blur brush implementation from branch
`test` at commit `b70870d`. It is intended as a source snapshot for comparing the
current tiled/rendering path against the older working smudge behavior.

The copied files are under `source_snapshot/` with their original repository
paths preserved. `copied_files.txt` lists the source paths that were copied.

## What To Compare First

Start with these files:

- `source_snapshot/EngineCore/assets/shaders/brush_common.glsl`
- `source_snapshot/EngineCore/assets/shaders/brush.vert`
- `source_snapshot/EngineCore/src/rendering/paint_layer_runtime.cpp`
- `source_snapshot/EngineCore/src/rendering/raster_paint_pass.cpp`
- `source_snapshot/EngineCore/src/brush_engine/stroke_pipeline.cpp`
- `source_snapshot/EngineCore/src/brush_engine/stamp_packing.cpp`
- `source_snapshot/EngineCore/src/rendering/brush_program_set.cpp`

Those files define almost all old smudge behavior: emitted dab data, previous-dab
state, packed attributes, shader variant selection, canvas-source composition,
per-stamp source-driven rendering, and filter writeback.

## Control Flow Map

1. Brush settings and modes live in `EngineCore/include/brush_engine/brush.h`.
   `SmudgeMode` uses stable numeric values:
   `Smear = 0`, `Blender = 2`, `KritaSmear = 3`, `KritaDull = 4`.

2. Preset defaults for smudge brushes live in
   `EngineCore/src/brush_engine/brush_preset_store.cpp`.

3. `EngineCore/src/brush_engine/stroke_pipeline.cpp` turns pointer samples into
   packed brush stamps. For smudge/blur it maintains:
   `hasPreviousSmudgeDab`, `previousSmudgeDabPos`, `previousDabOffset`,
   `smudgePickup`, `smudgeLength`, `smudgeRadius`, and `smudgeColorBlend`.

4. `EngineCore/src/brush_engine/stamp_packing.cpp` writes smudge-specific
   values into the packed instance stream:
   pickup/length, radius/colorBlend, stroke direction, and previous dab offset.

5. `EngineCore/assets/shaders/brush.vert` unpacks the packed instance stream and
   exposes smudge data to the fragment shader as:
   `vSmudgePickupLength`, `vSmudgeRadiusBlend`, `vStrokeDirection`,
   `vPreviousDabOffset`, `vInstanceSize`, and `vInstanceCenter`.

6. `EngineCore/src/rendering/brush_program_set.cpp` selects the shader variant
   and injects the relevant compile-time defines:
   `BRUSH_TOOL`, `BRUSH_SMUDGE_MODE`, `BRUSH_OUTPUT_FILTER`,
   `BRUSH_SAMPLES_CANVAS`, and `BRUSH_CANVAS_LINEAR`.

7. `EngineCore/src/rendering/paint_layer_runtime.cpp` owns the stroke update
   loop. For source-driven brushes (`Smudge` and `Blur`) it renders stamps one by
   one, not as one batch:
   compose canvas source -> clear filter scratch -> render one brush instance ->
   apply filter scratch to live canvas -> swap live/work.

8. `EngineCore/src/rendering/raster_paint_pass.cpp` implements the GL pass
   pieces:
   `composeCanvasSampleRect`, `renderBrushInstances`,
   `applyFilterScratchToLive`, and regular `compositeToCanvas`.

9. `EngineCore/assets/shaders/filter_apply.frag` applies shader-produced filter
   result pixels onto the live canvas where `FilterMask` is set.

## Shader Behavior

The actual smudge math is in `EngineCore/assets/shaders/brush_common.glsl`.

`Smear`

- Uses `sampleSmearPremul`.
- Samples behind the current fragment along `vStrokeDirection`.
- Uses a longer directional trail and several perpendicular/radius taps.
- Mixes current canvas toward the sampled trail by `pickup`.

`Blender`

- Uses `sampleBlenderPremul`.
- Samples current fragment plus a short trailing/radial footprint.
- Uses a reduced strength multiplier: `smudgeStrength *= 0.9`.
- Intended as a soft low-contrast blender, not a hard smear.

`KritaSmear`

- Uses `vPreviousDabOffset`.
- Samples from the previous dab location:
  `gl_FragCoord.xy * uCanvasTexelSize + canvasVectorFromStroke(vPreviousDabOffset) * uCanvasTexelSize`.
- Mixes current canvas toward the previous-dab source by `pickup`.
- Injects brush color by `colorRate * colorRate * brushAlpha`.

`KritaDull`

- Uses `sampleKritaDullPremul`.
- Samples a small weighted footprint around `vInstanceCenter`.
- Mixes current canvas toward that weighted dulling color by `pickup * 0.8`.
- Injects brush color by `colorRate * colorRate * brushAlpha`.

No-op suppression for smudge happens in `main()` after `applySmudgeMode`.
Without color injection, if the smudge result matches the current canvas and the
local source has no meaningful variation, coverage is set to zero instead of
writing a filter result.

## Source Composition Notes

The old source-driven path depends on `canvas_sample` containing the downward
WYSIWYG source for the current stamp region.

`composeCanvasSampleRect` builds `canvas_sample` by:

- copying the underlay into an intermediate filter scratch target, or clearing it
  transparent when there is no underlay;
- drawing `work_dest` over that underlay with `source_over.frag`;
- scissoring to the active stamp rect.

`renderBrushInstances` samples from `canvas_sample` for smudge/blur instead of
sampling directly from `work_dest`.

`applyFilterScratchToLive` then writes the explicit filter result into
`live_next`, preserving existing pixels outside the active write area. The
runtime swaps live/work after each source-driven stamp, so later stamps sample
earlier results during the same stroke.

## Copied Source Files

Core brush data and stamp emission:

- `source_snapshot/EngineCore/include/brush_engine/brush.h`
- `source_snapshot/EngineCore/include/brush_engine/stroke_pipeline.h`
- `source_snapshot/EngineCore/src/brush_engine/stroke_pipeline.cpp`
- `source_snapshot/EngineCore/include/brush_engine/stamp_packing.h`
- `source_snapshot/EngineCore/src/brush_engine/stamp_packing.cpp`
- `source_snapshot/EngineCore/include/brush_engine/brush_preset.h`
- `source_snapshot/EngineCore/include/brush_engine/brush_preset_store.h`
- `source_snapshot/EngineCore/src/brush_engine/brush_preset_store.cpp`

Runtime and GL pass integration:

- `source_snapshot/EngineCore/include/rendering/paint_layer_runtime.h`
- `source_snapshot/EngineCore/src/rendering/paint_layer_runtime.cpp`
- `source_snapshot/EngineCore/include/rendering/raster_paint_targets.h`
- `source_snapshot/EngineCore/src/rendering/raster_paint_targets.cpp`
- `source_snapshot/EngineCore/include/rendering/raster_paint_pass.h`
- `source_snapshot/EngineCore/src/rendering/raster_paint_pass.cpp`
- `source_snapshot/EngineCore/include/rendering/brush_program_set.h`
- `source_snapshot/EngineCore/src/rendering/brush_program_set.cpp`

Shaders:

- `source_snapshot/EngineCore/assets/shaders/brush.vert`
- `source_snapshot/EngineCore/assets/shaders/brush.frag`
- `source_snapshot/EngineCore/assets/shaders/brush_common.glsl`
- `source_snapshot/EngineCore/assets/shaders/filter_apply.frag`
- `source_snapshot/EngineCore/assets/shaders/source_over.frag`
- `source_snapshot/EngineCore/assets/shaders/stroke_composite.frag`
- `source_snapshot/EngineCore/assets/shaders/alpha_common.glsl`
