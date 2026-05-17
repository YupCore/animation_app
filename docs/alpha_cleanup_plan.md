# Alpha Handling Cleanup Plan

## Summary
- Current flow:
  - Import/export: sRGB bytes <-> straight linear RGBA.
  - Normal brush: `clean_source` copied to `work_dest`; brush accumulates coverage or premultiplied color in scratch; composite writes straight RGBA back.
  - Blur/smudge: per stamp builds `canvas_sample` from underlay + live active layer, writes a special scratch result, applies it to `live_next`, then swaps.
  - Composition: paint-layer straight RGBA -> layer/effect composition -> present shader flattens to opaque sRGB output.
- Main problems found:
  - `composite.frag` has too many meanings: stroke composite, scratch copy, filter replacement, blend modes.
  - Negative alpha is used as a validity sentinel for filter results and smudge buckets.
  - `brush.frag` duplicates premul/straight sampling helpers and has unused color sampling functions.
  - `compositeScratchOverLive()` appears unused and keeps an extra premul blend path.
  - Some linear targets enable `GL_FRAMEBUFFER_SRGB`, which is at best noise and at worst future bug bait.
  - Straight-alpha texture resize uses `GL_LINEAR` blit, which can leak hidden RGB from transparent pixels.

## Key Changes
- Keep one canonical contract:
  - Durable paint/layer/composition/effect targets: **straight linear RGBA**.
  - Coverage targets: **single-channel coverage only**.
  - Brush color scratch: **premultiplied linear RGBA**, local to stroke accumulation.
  - Filter/smudge internals: may use premul for math, but output explicit straight result + explicit mask/validity.
  - Presentation: opaque sRGB output only.
- Add shader include support in `Shader`:
  - Support `#include "alpha_common.glsl"` and `#include "sampling_common.glsl"` rooted at the including shader directory.
  - Preserve `#version` first, emit `#line` markers for useful compile logs, store expanded sources for context recreation.
- Split shader responsibilities:
  - `brush_coverage.frag`: coverage-only stamps.
  - `brush_color.frag`: standard/color-mix stamps into premul color scratch.
  - `brush_filter.frag`: blur/smudge output into `filter_result` + `filter_mask`.
  - `stroke_composite.frag`: coverage/color scratch over straight destination.
  - `filter_apply.frag`: `work_dest + filter_result + filter_mask -> live_next`.
  - Keep `layer_composite`, `onion_skin`, `effect`, and `present` narrow, with shared alpha helpers where useful.
- Replace sentinel encodings:
  - Remove negative-alpha filter result encoding.
  - Add a small multi-attachment FBO wrapper for MRT-only cases.
  - Add filter scratch attachments: `RGBA16F filter_result_straight`, `R16F filter_mask`.
  - Add smudge state attachments: `RGBA16F premul_color`, `R16F valid_mask`.
- Streamline paint targets:
  - Replace mutable `scratch_stores_color` target switching with persistent named targets: coverage scratch, color scratch, filter scratch, canvas sample, live next, smudge ping-pong.
  - Remove `ensureScratchFormat()` from stroke flow.
  - Remove unused `compositeScratchOverLive()` and `uOutputScratchOnly` / `uScratchStoresFilterResult` / `uScratchAlphaIsStrokeAlpha` shader branches.
- Fix pass state:
  - Linear FBO writes: `GL_FRAMEBUFFER_SRGB` off.
  - Coverage/color scratch draw: additive or max blend only where explicitly required.
  - Composite/apply/filter passes: overwrite, shader computes straight result.
  - Layer/onion composition: straight-alpha blend state only.
- Fix straight-alpha resampling:
  - Replace straight `GL_LINEAR` resize blit with a shader resample that samples as premul, filters, then writes straight RGBA.

## Test Plan
- Update GL shader compile tests for all split shaders and include expansion.
- Add/keep GL alpha regressions:
  - Half-white over transparent stores `rgb=1, alpha=0.5`, not premul RGB.
  - Filter apply can reduce opaque destination alpha to zero without negative alpha sentinel.
  - Blur over uniform opaque/transparent source writes no pixels.
  - Blur/smudge across color and alpha edges changes only active-layer pixels.
  - Transparent hidden RGB never appears after blur, smudge, resize, or presentation.
  - MyPaint smudge valid mask prevents black/invalid bucket injection.
  - Poison blend/sRGB state before each pass; pass setup still produces correct pixels.
- Run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"`
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests engine_gl_tests"`
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`

## Assumptions
- Preserve visual behavior except where current behavior depends on sentinel alpha, wrong state inheritance, or straight-alpha filtering artifacts.
- No Flutter bridge/API changes.
- No project format compatibility layer; early-development policy allows changing internal render contracts.
- Prefer fewer explicit passes over one overloaded shader with many mode flags.
