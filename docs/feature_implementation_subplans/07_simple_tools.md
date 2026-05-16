# Subplan 07: Simple Tools: Eraser, Color Picker, Paint Bucket

## Scope

Make Eraser, Color Picker, and Paint Bucket functional against active paint payloads. These are editor tools, not separate layer systems.

## Current Anchors

- Toolbar already includes `ToolId.eraser`, `ToolId.colorPicker`, and `ToolId.paintBucket`.
- Viewport forwards only brush/smudge/blur tools.
- Paint runtime supports brush settings and blend behavior; eraser may be expressible as brush mode or alpha erase blend.
- Native readback/export exists for paint payloads.

## Proposed Additions And Why

- `EngineToolMode` command only if native behavior must distinguish brush/eraser/fill/pick outside brush settings. Justified by input routing and tool-specific native actions.
- `engine_pick_color`: explicit C ABI call with document coords. Needed because color picker reads native composited or layer pixels.
- `engine_fill_paint_payload`: explicit C ABI call with point/color/tolerance/contiguous/sample mode. Needed because paint bucket is not a stroke.
- `FillSettings` plain struct: tolerance, contiguous, sample all layers, opacity/blend. Needed for actual fill behavior.

Avoid adding a tool manager. Tool selection stays in Flutter; native receives explicit commands/events.

## Tool Behavior Matrix

| Tool | Target | Input Path | Mutates | Must Reject Or No-Op |
|---|---|---|---|---|
| Eraser | Active paint payload/exposure | Pointer stroke events | Paint payload pixels and content revision | Read-only raster/media layers, locked layers, no active paint exposure |
| Color Picker | Active layer or composited view by selected sample mode | Single click in document coords | Toolbar/brush primary color in Flutter after native result | Invalid coords, hidden/missing source, no document |
| Paint Bucket | Active paint payload/exposure | Single click in document coords plus fill settings | Paint payload pixels and content revision | Read-only raster/media layers, locked layers, no active paint exposure |

All three tools depend on Track 02 for selected layer/exposure and Track 05 for honest cache invalidation after paint payload mutation. Color picker must state whether returned values are sRGB or linear before updating Flutter color state.

## Phase 1: Eraser

- Implement eraser as brush settings/tool mode that writes alpha erase to active paint payload.
- UI shows eraser properties using existing brush control patterns where relevant: size, hardness, opacity/flow.
- Viewport forwards eraser pointer events to native.
- Increment paint payload/layer revisions and invalidate cache on stroke commit.

Exit:

- Eraser removes paint pixels without affecting read-only media source layers.

## Phase 2: Color Picker

- Add native color pick command at document coords.
- Decide sample mode: active layer first; sample-composited optional toggle later.
- Flutter viewport on click calls pick command and updates toolbar primary color plus brush settings through existing color coordinator.
- Return linear/sRGB semantics explicitly.

Exit:

- User can pick visible/active layer color and immediately paint with it.

## Phase 3: Paint Bucket

- Implement CPU flood fill first on active paint payload if direct GPU fill is not already simple. For large canvases, later optimize with tiled/GPU path.
- Options: fill color, tolerance, contiguous, sample current layer. Sample-all-layers can defer until composition readback/sample path is cheap.
- Add native test for simple fill boundaries and tolerance.
- Add WGL test for upload/render after fill.

Exit:

- Paint bucket fills bounded areas and updates viewport/cache.

## Phase 4: UI Polish And Input Boundaries

- Add properties panels for eraser/fill/picker.
- Keep click/drag local behavior clear: picker/fill are click tools; eraser is stroke tool.
- Cancel in-flight stroke on switching out of brush/eraser/smudge/blur.

Exit:

- Toolbar tools behave predictably with active layer selection.

## Validation

- Native fill/color tests.
- Viewport input session tests for tool routing.
- WGL tests for eraser/fill pixel result.
- Flutter tool panels tests.
