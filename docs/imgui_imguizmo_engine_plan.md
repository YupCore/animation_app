# ImGui / ImGuizmo Engine Utilization Plan

Goal: make native viewport overlays useful now without turning ImGui into the editor UI. Flutter keeps toolbar, timeline, inspector, and file UI. EngineCore uses ImGui/ImGuizmo only inside the rendered viewport for brush cursor previews, layer transforms, and future overlays such as rulers, mirror guides, lattice editing, and debug inspection.

## Current Facts

- `EngineCore/vendor/imgui` is present and partly compiled through `EngineCore/CMakeLists.txt`.
- `EngineCore/vendor/imguizmo` is present, but `ImGuizmo.cpp` is not compiled. The current include path points at `vendor/imguizmo`, while the public header is in `vendor/imguizmo/src`.
- `Renderer` creates an ImGui context and initializes `imgui_impl_opengl3`, but no frame is started or rendered today.
- `LayerTransform` already exists on runtime project layers with position, scale, rotation, and anchor.
- Composition rendering already respects layer transforms through `buildLayerCompositeStateForPayload`.
- `PaintEditSession` already accepts pointer `MOVE` without drawing and calls `PaintLayerRuntime::updateHoverPosition`; Flutter currently does not forward brush hover moves.
- The native output FBO is already scaled to the Flutter texture. Drawing overlays into `m_renderFBO` makes them scale with the viewport texture, which is acceptable for the first pass.

## Planned New C++ Types And Functions

These are the intended new types/functions before implementation. Each has a concrete boundary; no DTO mirrors of project data.

- `class ViewportOverlay` in `include/rendering/viewport_overlay.h` / `src/rendering/viewport_overlay.cpp`.
  Owns ImGui frame lifecycle, ImGuizmo interaction state, pointer state, and overlay draw dispatch. This keeps `Renderer` from becoming the place where future rulers/lattice/mirror logic accumulates.

- `enum class ViewportOverlayTool`.
  Small runtime mode enum: none/brush/transform. Needed because native overlay input behavior differs by selected tool. Not serialized.

- `enum class TransformScaleMode`.
  Runtime mode enum for axis scale handles vs rectangle/bounds handles. Needed for the two requested transform scale modes and future toolbar toggle.

- `struct BrushTipPreview`.
  Transient draw parameters: document position, output position, size, aspect, rotation, selected tip texture/layer, and visibility. This is not a schema mirror; it is per-frame overlay draw state derived from `BrushSettings`, `BrushRuntimeResources`, and latest pointer input.

- `struct BrushStampShape`.
  Shared brush-shape calculation result used by both actual stamping and preview. It prevents the preview from drifting from pressure/speed/tilt/texture-scale behavior already used by `emit_brush_stamp`.

- `BrushStampShape compute_brush_stamp_shape(...)`.
  Extracted from the nontrivial shape/dynamics portion of `emit_brush_stamp`. This is justified because preview and real stamping must share the same size/aspect/rotation/tip-layer rules.

- `bool PaintLayerRuntime::buildBrushTipPreview(const EnginePointerEvent&, const PaintEditSessionContext&, BrushTipPreview*) const`.
  Derives preview data from active brush runtime without copying brush textures or large state. Needed because `PaintLayerRuntime` owns brush settings/resources and hover velocity.

- `class BrushTipPreviewPass` in `include/rendering/brush_tip_preview_pass.h` / `src/rendering/brush_tip_preview_pass.cpp`.
  Owns the shader and scratch copy needed to render an inverted black/white cursor over the already-presented output without sampling from the same FBO being drawn to.

- `struct LayerRect`.
  Four corners plus center in composition pixels. Needed by transform gizmo, bounds handles, anchor drawing, hit testing, and later rulers/lattice. It is runtime geometry, not duplicated layer schema.

- `bool build_layer_rect(const Layer&, const Composition&, std::uint32_t payload_index, LayerRect*)`.
  Centralizes transformed active-layer rectangle math so composition rendering, transform UI, and future selection overlays use the same geometry.

- `glm::mat3 build_layer_to_composition_matrix(...)`.
  Extracts the current transform matrix math from `composition_renderer.h`. This removes duplication once ImGuizmo needs the same matrix.

- `bool apply_layer_transform_matrix(Layer&, const Composition&, std::uint32_t payload_index, const glm::mat3& layer_to_composition)`.
  Converts ImGuizmo output back into the existing `LayerTransform` fields and increments revisions through the caller. This is nontrivial because anchor, center offset, rotation, and scale must stay consistent.

- `EngineViewportToolParams` plus `engine_set_viewport_tool(...)`.
  C ABI boundary struct/function. Justified by ABI/versioning: Flutter needs to tell native whether the viewport is brush or transform mode and which scale mode is active. No STL crosses the ABI.

No manager/factory/wrapper class is planned. `Renderer` will own one `ViewportOverlay` member directly.

## Phase 1: Vendor And Build Wiring

1. Update `EngineCore/CMakeLists.txt`.
   - Add `set(IMGUIZMO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor/imguizmo/src")`.
   - Append `${IMGUIZMO_DIR}/ImGuizmo.cpp` to the ImGui/native overlay sources.
   - Add `${IMGUIZMO_DIR}` to private includes.
   - Keep optional ImGuizmo helper widgets (`ImSequencer`, `GraphEditor`, etc.) out for now.

2. Update `EngineCore/tests/CMakeLists.txt` similarly if tests link sources directly.

3. Verify CMake config/build can compile `#include <ImGuizmo.h>`.

## Phase 2: Real ImGui Frame Lifecycle

1. Move ImGui context/backend ownership from scattered `Renderer` calls into `ViewportOverlay`.
   - `Renderer::initEngine` calls `m_overlay.initialize()`.
   - `Renderer::onContextLost` calls `m_overlay.shutdown()`.
   - `Renderer::onContextRestored` calls `m_overlay.initialize()` after GL reload.
   - `Renderer::setViewport` calls `m_overlay.setViewport(width, height)`.

2. Add per-frame overlay draw after `PresentPass::presentToOutput(...)` and before readback.
   - Begin ImGui OpenGL frame.
   - Set `io.DisplaySize` to native output FBO size.
   - Draw only viewport overlays, no native editor panels.
   - Render with `ImGui_ImplOpenGL3_RenderDrawData`.

3. Feed pointer events into ImGui IO from `Renderer::handlePointer`.
   - Canvas-document pointer events are mapped to native output pixels using active composition size and output size.
   - Brush tools continue to paint in document/layer space.
   - Transform tool uses the same pointer stream for ImGuizmo interaction.

## Phase 3: Shared Transform Math Cleanup

1. Extract current layer transform matrix construction out of `composition_renderer.h`.
   - Keep existing behavior identical.
   - Update `buildLayerCompositeStateForPayload` to call the extracted function.

2. Add runtime rectangle/corner helpers.
   - Compute active raster layer bounds in composition pixels.
   - Use the currently exposed raster payload dimensions, not viewport size.

3. Default new paint layer anchor to layer center.
   - For a raster payload `width x height`, anchor becomes `{width * 0.5f, height * 0.5f}`.
   - Existing serialized project values still load as stored.

## Phase 4: Brush Tip Preview

1. Forward brush hover moves from Flutter.
   - Keep current pointer ABI.
   - For brush/smudge/blur tools, send `MOVE` events while inside the canvas even when no stroke is active.
   - Native already routes non-drawing move events into `updateHoverPosition`.

2. Extract shared brush shape calculation.
   - `emit_brush_stamp` keeps doing actual packing/drawing.
   - Preview uses the same computed final size, aspect, rotation, and animated-tip layer selection rules.

3. Add `BrushTipPreviewPass`.
   - If the brush has a 2D tip texture, outline the alpha silhouette.
   - If the brush has a texture array / animated tip, preview the selected layer's alpha outline.
   - If no tip texture exists, render a circular outline from the computed size.

4. Implement black/white inverted visibility.
   - Copy the presented output FBO into an overlay-underlay scratch texture before drawing the cursor.
   - Cursor shader samples underlay luminance.
   - Output cursor color is only black or white: white over dark pixels, black over light pixels.
   - Avoid rainbow inversion by never writing sampled RGB hue.
   - Draw only the outline band, with antialiasing.

5. Make dynamic size responsive.
   - Pressure uses the latest pointer pressure.
   - Speed uses the same hover/stroke velocity information already tracked by `PaintLayerRuntime`.
   - During drawing, preview follows the current stroke point and computed dynamic size.

## Phase 5: Paint Layer Transform Tool

1. Add explicit viewport tool command from Flutter to native.
   - `ToolId.brush`, smudge, blur: native overlay brush mode.
   - `ToolId.transform`: native overlay transform mode.
   - Other tools: overlay none for now.

2. Add ImGuizmo transform manipulation.
   - Use an orthographic 2D camera matching native output pixels.
   - Build the active layer matrix in output pixels from layer-to-composition matrix and composition-to-output scale.
   - Lock unwanted 3D axes.
   - Translate: `TRANSLATE_X | TRANSLATE_Y`.
   - Rotate: `ROTATE_Z` / screen rotation behavior.
   - Scale axis mode: `SCALE_X | SCALE_Y`.
   - Bounds mode: `BOUNDS` with local layer bounds for side/corner handles.

3. Commit transforms directly into existing `LayerTransform`.
   - Update position, scale, and rotation.
   - Preserve anchor.
   - Increment `transform_revision`, `render_revision`, and composition `render_revision`.
   - Invalidate active composition frame cache.
   - Request a frame.

4. Draw active anchor point.
   - Default anchor is center for new layers.
   - Draw a small cross/ring through ImGui draw list in transform mode.
   - Future anchor dragging can reuse this same point.

5. Input routing.
   - When transform mode is active, pointer events go to ImGui/ImGuizmo and must not start paint strokes.
   - When brush mode is active, pointer events continue to route to `PaintEditSession`.

## Phase 6: Flutter/Host Bridge Wiring

1. Dart `EngineService`.
   - Add `setViewportTool(...)` with explicit typed arguments.
   - Do not expose a generic string command.

2. Windows plugin.
   - Parse one method-channel method, validate fields, call `engine_set_viewport_tool`.
   - Keep render-thread ownership intact.

3. Viewport input.
   - Forward brush hover `MOVE` events.
   - Forward transform pointer events while transform tool is selected.
   - Cancel active brush stroke on tool switch as current code already does.

4. Toolbar.
   - Existing `ToolId.transform` activates transform overlay.
   - Add the scale-mode toggle later in Flutter UI; initial implementation may default to axis scale and expose bounds mode through a temporary native/test command if needed.

## Phase 7: Tests And Verification

Native unit tests:

- Transform matrix round-trip: `LayerTransform -> matrix -> LayerTransform`.
- Anchor-center default for new raster layers.
- Active layer revision increments after transform commit.
- Brush preview shape matches `emit_brush_stamp` size/aspect/rotation for pressure/speed cases.

Native GL tests:

- ImGui/ImGuizmo source compiles and links.
- Brush preview circle draws black on light pixels and white on dark pixels.
- Brush texture alpha outline draws only edge pixels.
- Overlay pass does not sample from the output texture while drawing to it.

Flutter tests:

- Brush hover move is forwarded without starting a stroke.
- Transform tool forwards pointer events but brush tools still paint.
- Tool switch sends cancel for active brush strokes.

Manual verification:

- `cmake --preset x64-debug-tests -S EngineCore`
- `cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests`
- `cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests`
- `ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure`
- `flutter test -r compact test/features/viewport test/shared/engine`
- `flutter build windows --debug`

## Risks And Guardrails

- Do not sample from `m_renderFBO` color texture while drawing to `m_renderFBO`. Use an explicit scratch copy for the brush preview underlay.
- Do not build native editor panels in ImGui. ImGui stays viewport-only.
- Do not add project serialization mirrors for overlay state. Tool mode and drag state are runtime/editor state.
- Do not allocate textures or buffers per frame. Resize/recreate only when output size changes.
- Do not let transform pointer events also enter paint routing.
- Do not duplicate transform math between compositor and overlay; extract it once.
- Keep Flutter/native bridge explicit. One tool-mode command, not a generic command bus.

## Suggested Implementation Order

1. Link ImGuizmo and prove a no-op ImGui frame renders without changing pixels.
2. Add `ViewportOverlay` and move ImGui lifecycle there.
3. Extract transform math and add tests.
4. Implement transform gizmo against the existing active paint layer.
5. Add brush preview shader pass for circular tips.
6. Add brush texture/animated-tip outline preview.
7. Wire Flutter tool mode and hover forwarding.
8. Run native GL tests and Windows Flutter smoke test.
