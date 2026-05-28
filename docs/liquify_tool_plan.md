# Liquify Tool Plan

## Summary
Add a new user-facing `Liquify` tool with full v1 modes `Push`, `Twirl CW`, `Twirl CCW`, `Pucker`, and `Bloat`. Implement it as a source-driven GPU brush adjacent to BlurSmudge, but deform only active-layer pixels to avoid baking underlaycomposited pixels into the active layer.

## Key Changes
- Add toolmodel contract
  - Add `BrushTypeLiquify = 5` in native and `BrushType.liquify(5)` in Dart.
  - Add `LiquifyMode` enum `push=0`, `twirlClockwise=1`, `twirlCounterClockwise=2`, `pucker=3`, `bloat=4`.
  - Add `LiquifySettings { mode, strength, radius }` using existing `ParameterSettings` for `strength` and `radius`.
  - Bump engine defaults payload to v2 and include `liquifyToolSettings`.
  - Update brush binary readwrite on both Dartnative sides; no new MethodChannel or C ABI method.

- Native rendering pipeline
  - Add a `BrushLiquify` shader variant using the same sequential filter scratchwriteback path as BlurSmudge.
  - Liquify samples `work_dest` directly, not `canvas_sample`, so it warps active-layer pixels only.
  - Keep per-stamp bounded writeback through `filter_scratch - live_next - work_dest`.
  - Add Liquify to source-driven spacing floor with the same realtime floor as Blur `max(currentSpacing, clamp(actualSizePx  0.08f, 1.5f, 6.0f))`.
  - Use source padding for bounded workspaces affected write rect is brush footprint; source rect is inflated by max displacement.

- Liquify shader behavior
  - `Push` inverse-sample opposite stroke direction by `coverage  strength  size  radius`.
  - `Twirl CWCCW` inverse-rotate around dab center by `coverage  strength  pi`.
  - `Pucker` sample farther from center with scale `1 + coverage  strength  radius`.
  - `Bloat` sample closer to center with scale `max(0.15, 1 - coverage  strength  radius)`.
  - Output premultiplied active-layer sample only; transparent sampled pixels remain transparent.

- Flutter UI
  - Add `ToolId.liquify`, `CustomIcon.liquify`, and `assetsiconsic_liquify.svg` using a swirlwarp style icon.
  - Add Liquify to the toolbar near BlurSmudge.
  - Add `activateLiquifyTool()` in the brush controller and keep separate cached settings like SmudgeBlur.
  - Add `LiquifyToolPropertiesPanel` with advanced controls mode, strength, radius, size, opacity, flow, hardness, spacing, smoothing, tip shape, stroke behavior, scatter, mirror, precision, and masking.
  - Add viewport forwarding and history label `Liquify stroke`.
  - No default hotkey in v1 to avoid keymap conflicts.

## Phases
- Phase 1 Add nativeDart data model, binary serialization, defaults v2, fallback defaults, and preset stale-default refresh.
- Phase 2 Add native pipeline support for Liquify with `Push` only, active-layer source sampling, bounded workspace padding, and core GL tests.
- Phase 3 Add full shader modes twirl CWCCW, pucker, bloat; add mode-specific shader tests.
- Phase 4 Add Flutter toolbar icon, tool selection, right-panel advanced properties, viewport forwarding, and history label.
- Phase 5 Run full regressions, tune default values, and validate fast-stroke interactivity at 1080p.

## Test Plan
- Native
  - Brush settings binary roundtrip includes `LiquifySettings`.
  - Engine defaults v2 includes `liquifyToolSettings`.
  - Stamp packing count and fields stay stable for Liquify.
  - Stroke sampler applies source-driven realtime spacing floor to Liquify.
  - Shader compile test includes `BrushLiquify`.
  - GL tests prove pushtwirlpuckerbloat visibly differ and preserve alpha.
  - GL test proves Liquify does not bake visible underlay into active layer.
  - GL test proves sequential stamps sample updated `work_dest`.
  - GL test proves bounded tiled Liquify samples across tile boundaries.
  - Existing BlurSmudgepresentbrush-preview regressions still pass.

- Flutter
  - Toolbar widget test shows Liquify tool with icon and selection state.
  - Tool coordinator test activates Liquify settings.
  - Viewport input session treats Liquify as an engine brush tool.
  - Right panel resolves Liquify to `LiquifyToolPropertiesPanel`.
  - Brush settings Dart binary roundtrip covers `LiquifySettings`.

- Full validation
  - Run native preset `cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests`.
  - Run relevant Flutter tests for toolbar, tool coordinator, viewport input, right panel, and brush settings.
  - Manual acceptance default 42px Liquify strokes at 1080p stay interactive and do not reproduce the prior BlurSmudge 1-2 FPS collapse.

## Assumptions
- Liquify deforms active-layer pixels only.
- Full v1 mode set is `Push`, `Twirl CW`, `Twirl CCW`, `Pucker`, `Bloat`.
- Existing brush preset compatibility can follow the repo’s early-development policy stale bundled defaults are refreshed; old custom presets may fail gracefully instead of requiring a migration layer.
- No project format, MethodChannel name, or C ABI entrypoint changes are required.
