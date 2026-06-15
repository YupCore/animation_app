# Native Core Guidance for AnimationAPP Agents

AnimationAPP's native core is the performance engine: rendering, compositing, brush/canvas internals, GPU resources, native asset loading, serialization helpers, and other code that must stay fast, explicit, and testable.

This document is about `EngineCore` internals. For Dart-to-C++ communication, method channels, Windows host glue, C ABI shape, texture presentation, and bridge payloads, read `docs/cpp_flutter_bridge.md`.

Native code should not rot into AI-generated ceremony. A creative engine needs sharp ownership, small modules, visible failure, and boring hot paths. Fake abstractions are worse than direct code because they hide the actual performance and lifetime problems.

## Native Investigation Workflow

Use clangd MCP first when you need to understand or change C++ in `EngineCore`. It understands symbols, references, types, and call structure better than file rg/grep!
Do NOT use rg/grep if you have clangd working and avaliable. Unless clangd proves broken/unreliable at the time, only then you can use rg/grep.

All clangd MCP calls use absolute file paths and zero-based line/column positions.

Tool map:

- `workspace_symbol_search`: search symbols across the workspace. Use when the file name is unknown.
- `get_document_symbols`: list the symbol tree for one file. Use before editing a dense header or implementation.
- `get_hover`: read type and documentation at a source position. Use for overloads, templates, and ownership questions.
- `find_definition`: jump to the declaration or definition of the symbol under the cursor.
- `find_references`: locate all uses of a symbol before changing a contract.
- `get_call_hierarchy`: inspect incoming callers and outgoing callees for a function. Accepts `symbol_name` (preferred) to resolve position internally, or `line`/`column` for exact cursor location (position-sensitive). Use when a render path or bridge entrypoint has surprising fan-out.
- `get_type_hierarchy`: inspect base classes (supertypes) and derived classes (subtypes) for a type. Accepts `symbol_name` (preferred) or `line`/`column`. Use when a class hierarchy or interface contract is unclear.
- `get_diagnostics`: surface current parse and type errors in a file before and after edits.

`get_call_hierarchy` and `get_type_hierarchy` accept either `symbol_name` or `line`+`column`. Prefer `symbol_name="myFunction"` — it runs `documentSymbol` internally and resolves the exact position automatically. The old position-based path (`line`/`column`) is still supported but requires the exact cursor on the symbol name. If `get_call_hierarchy` returns no results for a position-based call, it lists nearby symbols on that line and suggests using `symbol_name` instead.

`find_references` is stricter than that. It does not accept `symbol_name`, so the `line`/`column` should land on the exact token you want references for:

- On qualified definitions, the qualifier token and the member token are different symbols.
- Example: in `PaintEditSession::handlePointer`, cursor on `PaintEditSession` returns class references; cursor on `handlePointer` returns method references.
- Same pattern for `Renderer::handlePointer`, `Renderer::renderFrame`, and similar `Class::method` definitions.
- Cursor on the return type, whitespace, braces, or the wrong side of `::` may return `No references found` even when the symbol obviously has callers.

The MCP server now tries to recover from some bad positions by inspecting nearby same-line symbols and retrying likely candidates. It can also return nearby-symbol suggestions when recovery fails. That makes it more agent-friendly, but it is still a fallback path, not the ideal path.

Practical rule: for `find_references`, prefer the declaration in the header first, or use the exact method-name column from `workspace_symbol_search` / `get_document_symbols`. Do not guess from the line alone unless you are willing to rely on fallback recovery.

Good native workflow:

1. Use `workspace_symbol_search` or `get_document_symbols` to locate the right owner.
2. Use `find_definition`, `find_references`, `get_call_hierarchy`, and `get_type_hierarchy` to understand the contract.
   For overloaded/common names such as `handlePointer` or `renderFrame`, search with the full container when possible, such as `PaintEditSession::handlePointer`.
3. Use `get_hover` and `get_diagnostics` when a type, overload, or compile issue is unclear.
4. Prefer clangd navigation over manual file scanning once you are inside a C++ change.
5. Before adding a new helper, utility, pass helper, or test helper, search for an existing implementation elsewhere in `EngineCore` and reuse or extend the canonical owner instead of cloning logic into the current file.

### Native formatting warning

Do not run broad/default `clang-format` over native files unless the user explicitly asks for formatting cleanup. This repo does not currently have a root `.clang-format` for `EngineCore`, so tool defaults can rewrite large C++ files and create noisy churn unrelated to the actual implementation.

If broad formatting has already been applied in the current worktree, do not revert it just to make the diff look cleaner, and do not spend another edit cycle reapplying the same logic by hand. Treat the formatted files as the current state, verify behavior, and move on unless the user specifically asks to undo formatting. Reverting formatting-only changes after implementation wastes time and token budget and can reintroduce mistakes while replaying already-completed edits.

### Refreshing the clangd index after edits

The clangd MCP server re-reads file content and sends `textDocument/didChange` to clangd when `ensureFileOpen` is called on an already-tracked file, so a normal save-build cycle is usually enough to refresh the index. If clangd `find_references` returns stale results after edits:

1. Verify the index with `get_document_symbols` first — check that symbol names and line numbers match the current source.
2. Before assuming the index is stale, verify that your cursor is on the exact symbol token. For `Class::method`, try the method-name token and the header declaration before concluding clangd is wrong. If `find_references` returns nearby-symbol suggestions or reports that it recovered via a nearby symbol, use that as a hint that your original cursor was imprecise rather than that clangd indexing is broken.
3. If symbols are stale, rebuild the file that changed and try again. clangd parses headers transitively when a `.cpp` that includes them is compiled.
4. If nearly-identical template functions on adjacent lines produce conflated results, use `get_document_symbols` to confirm exact cursor positions, then query `find_references` at the function name column, not the `template` keyword line.
5. As a last resort, a cmake reconfigure ensures `compile_commands.json` is current:

## Current Native Facts

- `EngineCore` builds a C++17 shared library target named `AnimationAPP`.
- `EngineCore/include/engine_api.h` exposes the C ABI used by the Flutter host.
- `EngineCore/src/engine_api.cpp` is a thin C ABI translation unit. Validation lives in `engine_api_validation`, binary command handling lives in `EngineCommandHandler`, and the opaque handle points to `EngineInstance`.
- `EngineInstance` owns the native object graph behind the C ABI and routes bridge-facing operations to focused owners.
- `RendererProjectSession` owns `ProjectDocument`, `RasterLayerRuntimeTable`, `BrushToolState`, active project state, native undo entries, brush stroke history, and project/runtime payload state.
- `Renderer` owns render orchestration: paint edit routing, frame cache, composition renderer, passes, present/readback resources, overlay rendering, and final offscreen presentation FBO. Its public API is limited to rendering/presentation/input access; project and command operations go through `EngineInstance`/`EngineCommandHandler`.
- `ViewportCameraController` owns camera context/state/math for native camera commands (`pan`, `zoom-at`, `reset`, `actual-size`) plus viewport camera context sync. Flutter does not push camera snapshot/state parity in production.
- `ThumbnailRenderer` is raster-only. It owns thumbnail FBOs, shaders, alpha-bounds reduction, crop-to-alpha rendering, and thumbnail readback for raster payload cels. Composition thumbnail rendering was intentionally removed.
- `engine_pump_presentation` is the production viewport pump. It advances playback when requested, renders only when native dirty/continuous state requires it, queues current-frame PBO readback, and publishes the previous completed PBO's pixels/metadata into a caller-provided buffer.
- `engine_render_frame` still exists for narrower debug/test/current-surface paths; production texture playback should use `engine_pump_presentation`.
- Split viewport presentation ABI wrappers were removed; production resize/presentation entrypoints are `engine_resize` and `engine_pump_presentation`.
- Raster thumbnail ABI is `engine_render_raster_payload_thumbnail_rgba8`. It accepts raster payload ids only; composition thumbnail entrypoints and generic thumbnail source kinds were removed.
- Viewport overlays (brush preview/gizmos/debug overlay) render into the same output FBO path as composition presentation; production host flow uses a single texture/readback path with one-frame-behind PBO publication.
- Project state is represented by `ProjectDocument`, `Composition`, `Layer`, `RasterLayer`, effect stacks, onion skin settings, and active composition/layer IDs. Width, height, fps, duration, and background are composition fields only; do not add duplicate project-level format state.
- Raster content is backed by `RasterLayerRuntimeTable`, `PaintLayerRuntime`, frame exposures, and project/runtime payload IO.
- Current GL rendering includes `LayerCompositePass`, `OnionSkinPass`, `EffectPass`, `CompositionRenderer`, `PresentPass`, `FrameCache`, raster-only `ThumbnailRenderer`, `ReadbackBuffer`, and direct GL resource wrappers.
- Current bridge-visible project commands include project creation from composition settings, composition settings updates, save/load, binary brush settings/preset commands, and versioned binary pointer input batches.
- Native brush presets and brush asset cache use the app preference root through `Utilities::getPrefDir(...)`. On Windows this should resolve under `%APPDATA%\AnimationAPP\`, currently `brushes/` and `brush_cache/`.
- `EngineCore/tests` has core tests and Windows GL integration tests.
- ImGui is still vendored, built, and may be used by `Renderer` for debug overlays and in-viewport tooling. It is not the production editor UI.

Treat existing brush/layer runtime, GL wrappers, asset loading, compression, project IO, and context-loss work as valuable. Improve boundaries gradually. Do not torch working code just to replace it with cleaner-looking scaffolding.

Important distinction:

- `## Current Native Facts` describes the current codebase shape, not the desired end-state architecture.
- For renderer ownership refactors, use `docs/native_renderer_refactor_plan.md` as the target direction.
- If current ownership and the refactor plan differ, preserve working behavior but move ownership toward the plan.
- Do not use "current facts" as justification to re-entrench temporary owners that the refactor plan is explicitly trying to shrink.

## Native Coordinate Contract

Coordinates are part of the engine ABI. Do not add a conversion unless the source and destination spaces are named.

Current spaces:

- `flutterViewportLocal`: Flutter logical pixels inside the viewport widget. Origin is top-left, Y goes down. Flutter pointer events start here.
- `engineOutputPixels`: Native presentation FBO pixels. Origin is top-left at the Flutter/native boundary, Y goes down. Flutter converts `flutterViewportLocal` into this space using the current native output size before sending pointer batches.
- `canvasDocumentPixels`: Active composition pixels. Origin is top-left, Y goes down. `ViewportCameraController` maps `engineOutputPixels` to this space using viewport size, output size, DPR, zoom, and pan.
- `layerLocalPixels`: Raster/composition layer pixels before layer transform. Origin is top-left, Y goes down. `RendererBrushInput` maps composition points through `LayerRenderTransform::composition_to_local` before painting.
- `workspaceLocalPixels`: Bounded paint-workspace pixels. Origin is top-left, Y goes down, relative to `PaintLayerRuntime::m_workspaceRect`. Brush stamps are stored in layer coordinates, then translated by `uInstanceTranslation` before draw.
- `glFramebufferPixels`: OpenGL framebuffer/window pixels. Origin is bottom-left, Y goes up. `gl_FragCoord`, `glReadPixels`, `glBlitFramebuffer`, and `glScissor` use this space.
- `textureUv`: Normalized texture coordinates. In current GL passes, `v=0` samples the bottom row unless the shader explicitly flips from top-left pixel math.
- `displayRows`: CPU/display readback rows consumed by Flutter and file/thumbnail callers. Rows are top-to-bottom after `ReadbackBuffer::copy_to` or explicit row flips.

Stable conversion owners:

- Flutter viewport input: `ViewportInputSession.logicalViewportToOutputPixel` converts widget-local logical pixels to `engineOutputPixels`.
- Viewport camera: `ViewportCameraController` and `viewport_camera_math` are the only native owners of `engineOutputPixels <-> canvasDocumentPixels`.
- Active-layer paint routing: `RendererBrushInput::routePointerToActiveRasterLayer` converts `canvasDocumentPixels` to `layerLocalPixels`.
- Layer composition: `visual_transform.h`, `CompositionRenderer`, and `LayerCompositePass` own layer/composition transform math.
- GL top-left helpers: `GlHelpers::enableTopLeftScissor`, `ReadbackBuffer::copy_to`, `layer_composite.frag`, and brush shader helpers are the places that intentionally cross into or out of `glFramebufferPixels`.

Rules for new native coordinate work:

- Function and variable names must identify the space when ambiguity is possible: prefer `output_x`, `composition_y`, `layer_point`, `workspace_rect`, `gl_y`, `uv`.
- Do not compare or mix `gl_FragCoord` with composition, layer, or workspace points directly. Convert first with a local helper such as `targetTopLeftPointFromFragCoord()` or document why the math is GL-local.
- Do not hand-inline top-left scissor math. Use `GlHelpers::enableTopLeftScissor`.
- Do not hand-inline GL readback row flips at a call site that already uses `ReadbackBuffer`. If a custom readback is needed, name the helper for row order, for example `readLinearPaintLayerPixelsRect` plus a top-to-bottom conversion helper.
- Bounded paint workspaces must subtract `m_workspaceRect.{x,y}` before vertex/projection math and must add that origin back before writing canonical layer tiles.
- Shader helpers should state their expected space by name. Brush shaders use names such as `targetUvFromTopLeftPoint`, `targetTopLeftPointFromFragCoord`, and `vInstanceCenterTargetTopLeft` for this reason.
- Pointer events must not reach `PaintEditSession` in `ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS`. `RendererBrushInput` maps production input into `ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS` before the paint session.
- Tests that read GL pixels must say whether their input coordinate is top-left or GL bottom-left. Add helpers such as `readTexturePixelGlBottomLeft` and `readTexturePixelTopLeft` instead of relying on call-site memory.

Coordinate map of the current production viewport path:

```text
Flutter PointerEvent.localPosition
  flutterViewportLocal, top-left, logical px
    -> ViewportInputSession.logicalViewportToOutputPixel
  engineOutputPixels, top-left, native output px
    -> EnginePointerEvent / pointerBatch
    -> windows/runner engine_plugin.cpp decode
    -> Renderer::mapOutputPointerToComposition
    -> ViewportCameraController::mapOutputPointerToComposition
  canvasDocumentPixels, top-left, active composition px
    -> RendererBrushInput::routePointerToActiveRasterLayer
    -> LayerRenderTransform::composition_to_local
  layerLocalPixels, top-left, active raster layer px
    -> PaintEditSession::handlePointer
    -> PaintLayerRuntime / BrushEngine stamps
  workspaceLocalPixels, top-left, optional bounded paint target px
    -> brush.vert subtracts uInstanceTranslation
    -> brush.frag converts gl_FragCoord to top-left when brush math needs points
  glFramebufferPixels / textureUv inside GL passes
    -> ReadbackBuffer::copy_to flips rows
  displayRows, top-to-bottom RGBA8 for Flutter
```

Known coordinate debt:

- `PaintEditSession::handlePointer` now rejects `ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS`; keep it that way. Output-space events belong in `RendererBrushInput` and `ViewportCameraController`, not the paint session.
- Brush shaders still mix GL-local sampling (`gl_FragCoord.xy * uCanvasTexelSize`) with top-left brush math. This is valid only where the operation is framebuffer-local; keep helper names explicit when adding source-driven tools.
- `source_over.frag`, `layer_composite.frag`, and `present.frag` each perform their own top-left/bottom-left mapping. Keep the behavior, but consolidate shared GLSL helper functions or at least standardize helper names.
- `PaintLayerRuntime` uses `m_width/m_height` for current paint target size and `m_layerWidth/m_layerHeight` for canonical layer size. In bounded mode this is easy to misuse. Prefer local names like `target_width`, `target_height`, `layer_width`, and `workspace_rect` in edited code.
- Some tests and debug helpers still read OpenGL pixels in bottom-left order without naming that fact. Coordinate regressions should include off-center and bounded-workspace cases, not only centered strokes.

Refactor plan:

1. Keep small top-left/GL conversion helpers where duplication already exists: `GlHelpers::topLeftRectToGlRect`, `GlHelpers::enableTopLeftScissor`, and test readback helpers. Keep them in existing GL/render test utilities, not a new framework.
2. Preserve the explicit shader helper/varying names added for this boundary: `targetUvFromTopLeftPoint`, `targetTopLeftPointFromFragCoord`, and `vInstanceCenterTargetTopLeft`.
3. Keep `ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS` as an internal native handoff space. Flutter should continue to send `engineOutputPixels`; only native routing should produce layer-local paint-session events.
4. Normalize `PaintLayerRuntime` local variable names around layer/workspace/target dimensions when touching paint code. Do not rename the whole class at once; start around bounded workspace and source-driven brush paths.
5. Add coordinate regression tests for transformed active raster layers, off-center presentation rects, bounded workspace strokes, source-over underlay sampling, and GL readback row order.

## Minimum Useful Native Code Rule

Write the smallest native code that expresses the current behavior clearly.

Use this order:

1. Write direct behavior in the owner that already owns the data.
2. Search for an existing helper or utility in another file before inventing a new local one.
3. Extract a helper only after duplication or a real lifetime boundary exists.
4. Add safety checks for real invalid input, resource failure, context loss, or threading failure.
5. Add a type boundary only when it protects GPU lifetime, CPU document state, asset IO, bridge IO, platform glue, or hot-path performance.
6. Delete dead placeholders and fake abstractions before adding new files.

Good simplification:

- A `BrushEngine` function converts stroke input into stamps.
- A move-only texture wrapper owns one GL texture and explicit context-lifetime rules.
- A pure math helper computes bounds without touching GL.
- A small asset resolver maps engine asset URIs to paths.
- `Renderer` orchestrates passes and delegates brush/canvas work to concrete owners.

Bad simplification:

- `RendererManager`, `CanvasService`, or `BrushCoordinator` that only forwards one call.
- Abstract interfaces with one implementation and no test seam.
- A generic render graph before there are real passes and resource hazards to manage.
- A command bus inside native core for three function calls.
- A global resource registry because ownership was inconvenient.
- Local helper wrappers that only rename one existing function call.
- Constant-currying wrappers that exist only to bake fixed args into another call.
- Alias ABI functions that only forward to another exported entrypoint.
- Catch-all error handling that returns stale pixels or old state without saying why.

### No-op wrapper rule

Do not add wrapper functions whose whole body is effectively:

```cpp
return other_function(args...);
```

or:

```cpp
return other_function(kMagic, kVersion, args...);
```

These are junk unless they protect a real boundary.

Default action:

- Inline the call at the use site.
- Pass the constants directly at the use site.
- Delete the wrapper.

This applies to:

- File-local helper functions.
- Thin translation-unit aliases.
- Duplicate C ABI names where one exported function only forwards to another.
- Tiny validation helpers that only inject the same sink/context every time.

Valid exceptions must be concrete, not hand-wavy:

- The wrapper converts between different coordinate spaces, ownership models, or ABI shapes.
- The wrapper centralizes a real invariant that has already drifted in multiple call sites.
- The wrapper is the narrow public boundary of a type and hides state that callers should not touch directly.
- The wrapper adds logging, metrics, lifetime control, or failure policy that the raw callee does not own.

Bad:

```cpp
bool encode_brush_stroke_token(...) {
    return encode_undo_token(kMagic, kVersion, ...);
}
```

Good:

```cpp
return encode_undo_token(kBrushStrokeUndoTokenMagic,
                         kBrushStrokeUndoTokenVersion,
                         id,
                         generation,
                         out_payload);
```

Review question for every new helper:

- If I delete this function and inline the call, do I lose anything real besides a layer of indirection?
- Did I verify this behavior does not already exist in another file under a different helper, pass utility, or test helper name?

If answer is no, delete it.
If existing code already does the job, reuse it or move both call sites to one canonical helper. Do not keep parallel near-duplicates in different translation units.

Before adding an abstraction, answer:

1. What current duplication or complexity does it remove?
2. Which owner creates, destroys, recreates, and tests it?
3. What concrete boundary does it protect?
4. Can this be a smaller function, plain struct, or move-only resource wrapper?
5. Will another agent safely modify this in one pass?

Weak answers mean the abstraction is probably fake. Delete or inline it.

## Native Ownership Boundaries

EngineCore owns:

- Renderer, canvas, brush engine, effects, assets, native IO, and engine API.
- GPU resource creation/destruction/recreation.
- CPU document data that backs renderable state.
- Engine-side save/load once Flutter supplies explicit paths.
- Render timing decisions inside engine frame calls.

Windows host glue owns:

- WGL context creation/destruction.
- Render thread and texture callback integration.
- Pixel-buffer presentation.
- Flutter plugin and method-channel parsing.

Flutter owns:

- Editor UI and editor policy.
- File picker UX.
- Input capture and normalization.
- Viewport layout and texture display.
- Toolbar, timeline, media panel, inspector, dialogs, and production editor panels.

Do not bind native core to Windows plugin types. Do not put editor UI policy in `EngineCore`. Do not let native systems know about Flutter widgets, Riverpod, shadcn, or method-channel maps.

## Core Design Rules

- Separate durable CPU state from transient GPU state.
- Separate engine logic from platform glue.
- Separate renderer implementation from interop API.
- Separate document/canvas state from viewport/output size.
- Separate asset IO from draw submission.
- Keep non-GL logic unit-testable.
- Prefer small headers with obvious ownership.
- Prefer plain structs for data and move-only classes for owned resources.
- Prefer explicit lifetimes over shared ownership.
- Use RAII where the context/thread contract makes destruction safe.
- Use explicit `create`/`destroy` where GL context lifetime makes destructor cleanup unsafe.
- Avoid raw owning pointers.
- Avoid global mutable state.
- Avoid hidden cross-system dependencies.
- Avoid synchronous file IO, shader compile, and GPU readbacks in hot interaction paths.
- Split monoliths only along real ownership lines.

Small modules are good when they reduce coupling. Many tiny files that pass the same state around through vague names are just distributed mud.

## Suggested Engine Shape

This is direction, not a mandate to create empty layers:

```text
EngineCore API
  - C ABI validation, status/error reporting, and translation into renderer calls.

Renderer
  - Top-level frame entrypoints, subsystem wiring, and render orchestration.

ProjectDocument / Composition / Layer
  - Durable project container, default/active composition IDs, composition format, layer stack, timing, effects, onion skin settings.

RasterLayerRuntimeTable / PaintLayerRuntime
  - Derived raster GPU resources, frame exposures, paint destinations, payload/runtime binding.

CompositionRenderer / CompositionRenderEngine
  - Composition-stack orchestration only.

CompositionCompositor
  - Ordered accumulation/compositing of produced layer outputs.

RasterLayerSourceResolver / CompositionLayerSourceResolver
  - Source lookup and source-construction ownership for raster/composition layers.

TiledLayerAssembler
  - Tile runtime inspection and assembled raster-layer source construction.

LayerPostProcessor
  - Effects, masks, and adjustment hooks after source rendering.

RasterLayerRenderer / CompositionLayerRenderer
  - Produce one layer output for one layer kind.

OverlayPlanner
  - Onion skin and other non-layer render inserts as explicit overlay data.

RendererPresentation
  - Viewport/output mapping and readback.

PaintEditSession
  - Pointer-to-brush-stroke lifecycle and active layer paint commits.

BrushEngine
  - Stroke state, spacing, dynamics, stamps, brush texture use.

ViewportOverlayRenderer
  - Selection bounds, transform gizmos, brush cursor, debug overlays.

Assets
  - URI resolution, decode/load, CPU-side descriptors.

GL wrappers
  - Move-only handles, creation/destruction, explicit context assumptions.
```

Do not create these names just because they are listed. Extract when a current file is mixing responsibilities and the extracted owner has real behavior.

Renderer-refactor vocabulary:

- scratch target: temporary reusable storage, not a cache hit
- cache entry: reusable result addressed by explicit typed identity
- resolver: answers source/result questions; does not absorb post-processing or final compositing
- compositor: blends ordered outputs; does not become a generic framebuffer owner

## Renderer Boundaries

`Renderer` should not become a god object.

Avoid putting all of this in `Renderer`:

- App lifecycle.
- Method-channel handling.
- Windows WGL context handling.
- Pixel-buffer texture ownership.
- Production editor panels.
- File dialogs.
- Asset database policy.
- Project serialization.
- Brush preset persistence.
- Timeline editing.
- Native bridge command parsing.

Current `Renderer` still owns several real rendering responsibilities: paint edit session routing, composition rendering, pass orchestration, frame-cache integration, overlay rendering, presentation readback, raster-thumbnail readback, and some transform/overlay interaction state. Improve this gradually when touched. Extract concrete responsibilities with names that say what they own. Do not add `RendererManager`, `RenderService`, or another vague wrapper.

When refactoring `Renderer`:

- prefer fewer coarse entrypoints over many pass-through methods
- do not replace one god object with a service locator
- if a method only forwards arguments to another owner without adding policy, question whether it belongs on `Renderer`

## OpenGL Context And Thread Contract

- Only issue GL calls on a thread with the correct current context.
- Treat GL object names as belonging to a context/share group.
- Do not pass handles across unrelated contexts.
- Keep WGL/EGL/platform context creation outside renderer helpers.
- Do not create GL resources in global constructors.
- Invalidate state cache when external/raw GL code may have touched state.
- Assume context loss is real for mobile/embedded paths until platform code proves otherwise.
- CPU descriptors must be sufficient to recreate GPU resources that need restoration.

For every new GPU resource, answer:

1. Who owns it?
2. Which context/thread creates it?
3. Which context/thread destroys it?
4. How is it recreated after context loss?
5. Does it need CPU backup data?
6. How does failure surface?

If these answers are not obvious from the code, the resource lifetime is not designed.

## GL Resource Rules

- GL resources are move-only.
- Copy constructors/assignments are deleted unless doing an intentional deep GPU copy.
- Destructors may call `destroy()` only when the context contract allows it.
- `destroy()` must tolerate empty/moved-from handles.
- FBO completeness is checked at creation/recreation.
- Shader compile/link logs include source path, defines/profile, stage, and full log.
- Texture formats and sampler state are explicit.
- Buffer update strategy is explicit: static, dynamic, stream, ring, orphan, or mapped.
- UBO structs mirror GLSL layout with `alignas`, `static_assert`, and `offsetof` where needed.
- Do not leak raw handles into unrelated systems as ownership.

Raw GL handles can be passed inside renderer internals when lifetime is obvious. They should not become the engine's public data model.

## State Change Discipline

OpenGL is global-state heavy. Treat frame-loop GL calls as costs until measured otherwise.

Correctness comes before state-change minimization. Every render pass must establish the
fixed-function state it depends on: FBO binding, viewport, scissor, depth, blend,
blend equation, color/depth masks, `GL_FRAMEBUFFER_SRGB`, program, VAO, texture units,
samplers, and UBO bindings. Do not rely on the previous pass leaving "reasonable"
state behind. If a pass mutates state for its own draw, either restore the state it
promised to preserve or make the next pass explicitly set its own state before drawing.
For helper functions that bind an FBO or texture unit, document or make obvious whether
the helper restores the previous target. If it does not restore it, the caller must bind
the next draw target explicitly.

See `## Renderer GL State Contract` for the concrete helper-level contract used by the
current passes and GL wrappers.

Concrete failure to remember: phase 6 composition introduced alpha-over blending for
layer compositing and presentation. Brush scratch coverage rendering then inherited
`glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA)`.
The coverage brush shader stores coverage in RGB/red while writing alpha as zero
(`vec4(alphaOut, 0, 0, 0)`). With `GL_SRC_ALPHA`, the coverage contribution is multiplied
by zero, so strokes generate stamps and report GL OK, but the scratch target remains
empty and drawing appears to do nothing. Brush scratch rendering must explicitly set
its additive coverage state (`GL_BLEND` enabled, `GL_ONE, GL_ONE`, `GL_FUNC_ADD`) before
drawing. This kind of bug will not necessarily produce a GL error.

Concrete failure to remember: source-driven Blur/Smudge first build a composed
`canvas_sample` read source, then draw a stamp into `scratch`, then composite `scratch`
back into the active layer. `composeCanvasSample()` necessarily binds `canvas_sample`
as the draw framebuffer. If the caller does not bind `scratch` again before the stamp
draw, the brush renders into its own read-source target and the empty scratch gets
composited back. Logs show stamp counts and GL OK, but the app shows no change.

Concrete failure to remember: brush-tip preview is not only the final
`BrushTipPreviewPass`. Texture/procedural tips are first baked into an outline texture
by drawing a synthetic brush stamp through the normal brush shader path. In bounded
paint workspaces, normal stroke rendering sets `uInstanceTranslation` so layer-space
stamps are drawn relative to `m_workspaceRect`. If the outline bake reuses that shader
program without forcing `uInstanceTranslation = vec2(0)`, the synthetic stamp is
translated outside the small 128/256 tip-bake FBO. The source texture can be valid,
sampler bindings can be correct, and GL can report OK, while every baked coverage
pixel is zero. Any offscreen utility draw that reuses a production shader must set
all non-default uniforms it depends on, including "irrelevant" uniforms left by the
real render path.

When debugging brush-tip preview regressions, trace both paths:

- Display path: `Renderer::renderViewportOverlayFrame` ->
  `RendererBrushInput::buildActiveBrushTipPreview` ->
  `PaintLayerRuntime::buildBrushTipPreview` ->
  `ViewportOverlay::render` -> `BrushTipPreviewPass::render`.
- Bake path for non-analytic tips: `BrushToolState::applySettings` ->
  `load_main_brush_runtime_resources` ->
  `PaintLayerRuntime::refreshBrushToolState` ->
  `rebuildBrushTipOutlineCache` -> `bakeBrushTipCoverageLayer` ->
  cached outline texture used by `BrushTipPreviewPass`.

Useful split: if `BrushTipPreviewPass::render` is called with `visible=1` and the host
publishes frames, the bug is probably not Flutter texture publication. Check whether
the outline texture has nonzero red coverage. If `create_outline_texture*` reports
`nonzero=0`, debug the bake path, not the overlay pass.

For brush-tip bake bugs, log or inspect:

- Incoming/applied `BrushSettings`: name, type, URI, size, shape, ratio, hardness,
  threshold, density, randomness, and rotation mode.
- Source texture health before bake: texture id, target, dimensions, layers, channel
  count, and a small texture summary.
- Shader program and uniforms used by the bake: projection, `uCanvasTexelSize`,
  `uInstanceTranslation`, texture-mode uniforms, layer count, tip color mode,
  channel count, masking flags, and UBO binding.
- GL state that can silently zero output: FBO, viewport, scissor, color mask, blend
  equation/factors, current VAO, texture unit bindings, and framebuffer completeness.

Add GL regressions for the actual failure mode. For brush-tip preview, include a
bounded-workspace stroke far from the layer origin, then switch to a procedural or
texture brush and require the cached outline preview to draw visible pixels. Centered
standalone `PaintLayerRuntime::initialize(...)` tests can miss stale workspace-state
bugs because `uInstanceTranslation` remains zero there.

## Renderer GL State Contract

The current renderer contract is explicit state ownership, explicit restore rules, and
no hidden frame-code state queries.

Helpers used for pass-local state:

- `ScopedBlendState`: owns blend enable, blend funcs/equations, color mask, scissor,
  depth, cull, and `GL_FRAMEBUFFER_SRGB` restore for a draw scope.
- `ScopedScissor`: owns temporary scissor enable + rect changes and restores the prior
  enable state and box on exit.
- `ScopedCommonDrawState`: owns the common "draw with depth/cull off and color mask on"
  setup when a call site needs that state bundle without blend changes.
- `ScopedPackAlignment`: owns temporary `GL_PACK_ALIGNMENT` changes around readback.
- `ScopedUnpackAlignment`: owns temporary `GL_UNPACK_ALIGNMENT` changes around uploads.
- `ScopedFramebuffer`: binds an FBO for a short scope, then restores the default
  framebuffer on exit. Use it only when that "bind then return to FBO 0" behavior is
  exactly what the caller wants.

Helpers used for texture/FBO utility work:

- `GlHelpers::clearFramebuffer`: one-shot clear helper that binds the target, clears it,
  then restores FBO 0. This is the documented exception to the normal restore rule.
- `GlHelpers::clearBoundBuffers` and `GlHelpers::clearColorBuffer`: clear the currently
  bound draw target only. They do not bind or restore FBOs.
- `GlHelpers::clearTexture2D`: clears a `GL_TEXTURE_2D` through the shared scratch FBO.
- `GlHelpers::readTexture2D`: reads a `GL_TEXTURE_2D` through the shared scratch FBO.
- `GlHelpers::copyFramebufferColor` and `GlHelpers::blitFramebufferColor`: leave the
  destination FBO bound as `GL_DRAW_FRAMEBUFFER` and the source bound as
  `GL_READ_FRAMEBUFFER`.
- `GlHelpers::runFullscreenPass`: binds the target FBO, applies the requested scoped
  blend state, binds the declared source textures, then draws with the caller-owned
  `FullscreenTriangle`.

FBO restore rule:

- FBO-mutating helpers bind the requested target and leave it bound on return.
- Callers that need FBO 0 must call `GlHelpers::bindDefaultFramebuffer()` explicitly.
- The only documented exception is `GlHelpers::clearFramebuffer`, which restores to FBO
  0 because it is a one-shot clear helper with no expected follow-up draw on that FBO.

No `glGet*` in frame code rule:

- Do not add `glGetIntegerv`, `glGetBooleanv`, `glIsEnabled`, or similar state queries
  to interactive frame code, pass execution, brush stamping, or presentation paths.
- State capture for restore is allowed inside the scoped helper constructors because
  that is the ownership boundary for temporary state mutation.
- One-time setup, debug-only logging, test instrumentation, and explicit postmortem
  diagnostics are acceptable places for `glGet*`.
- If a pass depends on a state value, set it explicitly through the pass or helper
  contract instead of querying "what GL currently looks like."

Practical rule for new pass code:

- Bind the intended target explicitly.
- Use the scoped state helper that matches the mutation.
- Leave the resulting binding state consistent with the documented helper contract.
- Add a regression test when the correctness depends on restore behavior rather than
  just final pixels.

Prefer:

- Pass setup that sets FBO, viewport, clear, depth/blend/scissor once.
- VAOs configured once per mesh/format.
- Cached program, VAO, FBO, texture, sampler, UBO, and fixed-function state.
- Draw queues sorted by pass, pipeline, material, mesh.
- UBOs or compact per-draw buffers over many loose uniforms.
- Persistent resources reused across frames.

Avoid:

- `glGet*` in frame code.
- Shader compilation during interaction.
- Texture/FBO allocation in frame code.
- Rebinding unchanged state per draw after the pass has already established its contract.
- Skipping required state setup because a previous pass "should have" left it that way.
- Re-uploading unchanged buffers.
- `glFinish` in normal frame code.
- Immediate query-result reads.
- `glReadPixels` except behind a clear presentation/readback boundary.

The current Windows pixel-buffer path uses readback. Keep it correct first. Optimize the transport later without changing viewport semantics.

## Viewport Coordinate And Readback Contract

Flutter and the Windows pixel-buffer texture consume display rows from top to bottom. OpenGL framebuffer coordinates and `glReadPixels` rows are bottom-origin. Do not let those facts leak across multiple layers.

The current contract is:

- Dart sends pointer, pan, hover, and zoom anchors as top-left native output pixels.
- `ViewportCameraController` maps top-left output pixels to composition/document pixels. It must not expect Dart to pre-flip Y.
- Composition, layer, paint, and presentation passes should keep their texture sampling orientation explicit and stable.
- `PresentPass` must not secretly flip composition Y just to compensate for `glReadPixels`.
- `ReadbackBuffer::copy_to` is the presentation/readback boundary that converts GL bottom-to-top rows into display top-to-bottom rows for Flutter.
- `RendererPresentation::readOutputFramebufferPixels` and raster thumbnail readback must go through that explicit readback conversion path.
- GL overlays that receive display-space positions but draw directly into an FBO, such as brush tip preview, may convert top-left display Y to framebuffer Y at the overlay draw boundary only.
- Do not add a second Y flip in bridge parsing, camera math, present shader sampling, or Flutter input to make one local test pass.

Concrete failure to remember: the viewport once relied on an accidental double flip: `present.frag` sampled `uCanvas` with `1.0 - uv.y`, then packed `glReadPixels` bottom-origin rows were handed to Flutter as if row zero were the top row. The two mistakes masked each other for some presentation paths while brush preview, brush input, and panning disagreed about the cursor's real output position. The fix was to remove the shader flip, make readback row conversion explicit, and convert only draw-only overlays at the FBO boundary.

When touching this area, add or update GL regressions that read final pixels in display order. Useful cases:

- Brush input at a small top-left output coordinate renders at the top-left display row, not the mirrored bottom row.
- Brush tip preview at top display Y appears at top display Y after final readback.
- Presented composition content keeps the same display orientation before and after `PresentPass`.
- Panning moves the displayed image in the same display direction as the requested drag/pan delta.
- Packed and strided readbacks both flip GL rows into display rows.

When diagnosing blank output with no GL errors, inspect state contracts before chasing
shader math. A correct shader can silently draw nothing if inherited blend, color mask,
scissor, viewport, FBO, texture unit, or sRGB state is wrong. Use opt-in debug logging
or capture tooling for `glGet*` state checks; do not leave those queries in normal
interactive paths.

## Native Render Debugging

Set `ANIMATIONAPP_RENDER_DEBUG=1` before launching the Windows host to enable native
render diagnostics. On desktop GL this installs a debug output callback through
`KHR_debug` first and `ARB_debug_output` as the fallback, so the engine can receive
driver messages without requiring an OpenGL 4.3+ context. The callback is synchronous
when available, which makes driver errors easier to line up with the GL call stack.

With render debug enabled, EngineCore labels textures, framebuffers, renderbuffers,
programs, VAOs, and buffers using their existing runtime names. RenderDoc/Nsight and
driver callback logs should then show targets such as `CanvasSample`, `ScratchFBO`,
`LiveNext`, `BrushBlur`, and `SmudgeStateShader` instead of only numeric handles.

Set `ANIMATIONAPP_RENDER_DEBUG_TEXTURES=1` in addition to `ANIMATIONAPP_RENDER_DEBUG=1`
for expensive texture summaries. This samples target textures after brush update,
canvas-source composition, scratch rendering, and writeback. Use it for Blur/Smudge
sampling bugs and alpha issues, then turn it off; it performs debug readbacks and is
not an interactive-path feature.

Set `ANIMATIONAPP_RENDER_DEBUG_LOG_FILE=1` to mirror native engine logs into
`debug-YYYYMMDD-HHMMSS.log` in the process working directory.

Set `ANIMATIONAPP_RENDER_DEBUG_GL_VERBOSE=1` to include low-value GL driver
notifications that are normally filtered, such as optional sampler unit 0 warnings
and buffer residency hints.

## Color, Alpha, And Sampling Contract

Paint-layer textures and composition targets store straight linear RGBA unless a file
or function explicitly says otherwise. Scratch targets may store coverage or
premultiplied intermediate color, but that must be local to the pass and converted
before writing back to paint-layer storage.

UI, bridge, and serialized color values use display sRGB unless explicitly named
linear. This includes brush color floats, composition `bg_rgba`, onion-skin tint
RGBA, brush-tip image RGB, and imported/exported RGBA8 pixels. Decode these values
once at the render boundary before writing into linear render targets, and encode
linear target pixels once when exporting or presenting to RGBA8 display/readback
buffers. CPU code should use `rendering/color_space.h`; GLSL code should include
`color_space.glsl` instead of duplicating transfer functions.

Keep these rules explicit:

- Stored paint-layer pixels are straight RGBA: `rgb` is color, `a` is coverage.
- Composition background values are durable UI/API sRGB values; clear composition
  targets with their decoded linear equivalent.
- Brush settings colors are UI/API sRGB values; brush shaders decode RGB before
  compositing into linear paint targets.
- Layer composition samples straight RGBA and uses alpha-over blending.
- Brush/smudge/blur shaders may premultiply sampled colors locally for kernels,
  filtering, or accumulation.
- Composite/writeback shaders must output straight RGBA when writing to canvas,
  paint-layer, or composition targets.
- Composition and paint intermediates should use float linear formats such as
  `GL_RGBA16F`. Final viewport/readback/raster-thumbnail targets may use `GL_RGBA8` after
  explicit linear-to-sRGB presentation encoding.
- If a shader computes alpha-over manually into a straight target, it must divide by
  the resulting alpha. `mix(dst.rgb, src.rgb, srcAlpha)` is only valid when
  `dst.a == 1`; it is wrong for transparent or low-alpha paint layers.
- RGB values in alpha-zero pixels must not become visible color. Black in transparent
  pixels is allowed as storage noise only if alpha remains zero and no later path
  treats that RGB as opaque.

The straight alpha-over formula for shader writeback is:

```glsl
float outAlpha = srcAlpha + dst.a * (1.0 - srcAlpha);
vec3 outRgb = outAlpha <= 1e-6
    ? vec3(0.0)
    : (srcRgb * srcAlpha + dst.rgb * dst.a * (1.0 - srcAlpha)) / outAlpha;
```

Concrete failure to remember: Blur/Smudge scratch stores source-driven color in
premultiplied form. `composite.frag` unpremultiplies that scratch color to `S`, then
used `vec4(mix(D.rgb, S, strokeAlpha), outAlpha)`. On transparent or low-alpha active
pixels, that stored a premultiplied-looking RGB value in a texture the rest of the
engine treated as straight RGBA. Later layer compositing multiplied by alpha again,
turning source samples into gray/dark ghost trails. The fix was an explicit
straight-alpha-over writeback.

Concrete failure to remember: fixed-function `GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA`
blending is not straight-alpha compositing when the target will be sampled later as
straight RGBA. `LayerCompositePass` and `RasterPaintPass::composeCanvasSampleRect()`
once used fixed blending into straight-RGBA targets. If the destination or project
background was transparent white, for example `rgb=1, alpha=0`, the RGB blend kept
that hidden white in low-alpha pixels while alpha became the source coverage. Blur and
Smudge later sampled that RGB as real color, causing white/pink blur borders and
smudge strokes that dragged white from nowhere. The fix is shader-computed
straight-alpha-over from separate source and destination textures, written into a
different FBO or ping-pong target. Never sample from the texture currently being drawn
to, and do not use fixed alpha blending for straight-RGBA targets unless the
destination is known opaque or the storage contract is intentionally premultiplied.

Source-driven tools need an extra invariant: sampling is not the same as committing.
Blur/Smudge may sample the downward WYSIWYG source:

```text
project background + visible layers below active layer + active layer live pixels
```

but they commit only the active layer's new pixels. Do not bake the underlay,
background, or upper layers into the active layer just because they were visible in the
sample source. Uniform source should be a no-op for source-only tools:

- Smudge over uniform opaque white should not stamp white into the active layer.
- Smudge over uniform transparent pixels should not create black or alpha.
- Blur over uniform source should emit no coverage.
- Blur/smudge across a real color or alpha edge should produce pixels derived from that
  edge, not from the brush color unless the brush mode intentionally injects color.

When fixing Blur/Smudge, add GL regressions that read pixels, not just tests that
compile shaders or count emitted stamps. Useful cases:

- Source-driven scratch with transparent brush color still composites back.
- Straight RGBA writeback over transparent destination stores white as
  `rgb=1, alpha=0.5`, not `rgb=0.5, alpha=0.5`.
- Straight layer/source compositing over transparent white keeps red falloff pixels
  straight red with alpha; it must not store pink or white RGB.
- Source-only smudge over uniform white/transparent source emits zero coverage.
- Smudge/blur across an alpha or color edge changes pixels and does not inject black,
  green, blue, or hidden transparent-background RGB.
- Render target ping-pong preserves untouched pixels after each stamp.

## Canvas And Document State

Canvas/document state is not viewport state.

- Document raster/layer size changes only through explicit document/composition commands.
- Viewport resize changes output size and presentation buffers only.
- Brush strokes must not be re-sampled because a dock panel resized.
- Durable canvas/layer state must be CPU-described or otherwise recoverable.
- GPU render targets are derived runtime resources, not saved project truth.
- Editor session state is separate from saved project data.

Any code that mixes viewport pixels, document pixels, GL target size, and saved canvas
dimensions needs careful names. Use names like `composition_width`, `output_width`,
`target_width`, and `layer_width` when more than one space is present. Ambiguous
`width`/`height` values are a real bug risk in this engine.

## ImGui / ImGuizmo Policy

ImGui is native rendering plumbing and debug tooling, not the production editor shell.

Allowed:

- Full-viewport canvas blit while that remains current implementation.
- Debug overlays.
- GPU/resource inspection.
- Temporary engine tooling.
- In-viewport gizmos or overlays where immediate mode helps.

Flutter owns:

- Main toolbar.
- Timeline panel.
- Media panel.
- Inspector panels.
- Project UI.
- Settings dialogs.
- Export UI.

Do not build production panels in ImGui. Do not describe ImGui as the current editor UI.

## Asset, IO, And Serialization Rules

- Keep serialization separate from rendering.
- Project/document/layer/effect state is durable and serializable.
- GPU resources are derived from project/assets and can be recreated.
- Brush presets are data, not UI state.
- Native brush presets and cache files belong under the app preference directory (`%APPDATA%\AnimationAPP\` on Windows), not Documents or random working directories.
- Asset decode/load belongs behind explicit native asset APIs, not renderer side quests.
- Human-readable project metadata can use JSON.
- Compact caches/previews can use binary formats later.
- Do not serialize raw GL handles, runtime pointers, or platform objects.
- Do not build large legacy importers or format migration layers unless explicitly requested.

Early project formats can evolve. Keep them versionable and expandable, but do not duplicate nearly identical models just because old names exist.

## CMake Guidance

Current native CMake:

- Builds `AnimationAPP` as a shared library.
- Vendors json, zlib, libzip, libpng, glad, imgui, glm, stb, miniaudio, and test dependencies.
- Uses `ENGINECORE_BUILD_TESTS` to include GoogleTest tests.
- Has `CMakePresets.json` for Windows and Android-oriented builds.
- Windows Flutter build uses `windows/CMakeLists.txt` `ExternalProject_Add` to build EngineCore with Ninja/MSVC, then imports `AnimationAPP.dll`.

Keep:

```cmake
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
```

Potential future split:

```cmake
add_library(AnimationEngineCore STATIC ...)
add_library(AnimationEngineInterop SHARED ...)
add_executable(AnimationEngineStandalone ...)
```

Do not split targets for neatness. Split only when it reduces real coupling, improves testability, or supports a real host boundary. Keep Flutter Windows integration building at every step. Do not modify vendor CMake unless necessary.

## Testing Direction

Design native systems so most logic can be tested without an OpenGL context.

Good non-GL test targets:

- Brush dynamics.
- Stroke smoothing.
- Stamp spacing.
- Asset URI/path resolution.
- Parameter curves.
- Compression/serialization helpers.
- Timeline math.
- Keyframe interpolation.
- Blend mode CPU references.
- Command dispatch.
- Rect/transform math.

GL-dependent units can use the existing Windows WGL test harness under `EngineCore/tests`.

When adding code, ask whether it can be isolated from GL. If yes, keep it in a non-GL module and test it there.

## How To Write Native Tests

Write tests against the real contract of the owner you are changing.

Start with the bucket:

- Put pure logic, document math, serialization, URI/path handling, command validation, and transform math in `engine_core_tests`.
- Put renderer behavior that needs a live GL path but is still testing feature behavior in `engine_render_contract_tests`.
- Put explicit GL state/lifecycle/FBO/readback/upload contracts in `engine_gl_low_level_tests`.

Choose the narrowest contract that proves the change:

- For pure code, test inputs and outputs directly.
- For renderer behavior, assert visible behavior or resolved data, not internal call sequences.
- For low-level GL helpers/passes, assert the postconditions that matter: what stays bound, what is restored, what viewport/scissor/blend state is left behind, and what pixel/order contract the helper guarantees.

Prefer these patterns:

- Use one small fixture per subsystem or contract.
- Reuse the shared WGL harness in `EngineCore/tests/gl_test_fixture.h` for GL-backed tests.
- Reuse shared test helpers for tile restore, readback orientation, and scratch-FBO setup instead of open-coding them in each file.
- Test the canonical API path, not an internal shortcut. If production imports tile data through `restoreTileLinearRgba16`, tests should prefer that over mutating runtime-owned framebuffers directly.
- Name tests after the contract they pin down, not the implementation detail they happen to touch.
- Add narrow regression tests when fixing lifecycle/state leaks. One failing contract test is better than burying the case inside a giant integration file.
- Keep line-of-failure obvious. A reader should know from the test name and assertion message what contract broke.

Avoid these patterns:

- Do not put GL-linked code back into `engine_core_tests` just because a file lives outside `rendering/`.
- Do not use full-engine source globs as a shortcut for making a test link. Trim the source set or move the test to the correct bucket.
- Do not duplicate ad hoc `glReadPixels`, scratch-FBO bind/unbind, or tile framebuffer mutation helpers across files when a shared helper already exists.
- Do not test private implementation order when the real contract is visible state, output pixels, returned data, or resource ownership.
- Do not preserve stale accidental behavior in tests during cleanup work. Update the tests to the intended final contract.
- Do not let a render-contract test become a low-level GL state test by accident. If the point of the test is FBO binding/viewport restoration, put it in the low-level bucket.
- Do not hide environment/toolchain issues behind test edits. If the build cache or configure path is poisoned, fix the build setup first.

Practical review questions before adding a native test:

- Is this the smallest bucket that can honestly cover the behavior?
- Am I testing the public owner contract instead of a shortcut around it?
- If this test fails later, will the failure explain a real regression or just incidental churn?
- Can the same regression be caught with a narrower contract test?
- Did I reuse the existing harness/helper instead of adding another local variant?

## Performance Guidance

Rendering/editor code should be designed for desktop and mobile.

Prefer:

- Persistent GPU resources.
- Batched draw calls.
- Instancing where appropriate.
- Dirty rects when useful.
- GPU-side effects.
- Compact command data.
- Per-frame allocators or reusable buffers for transient data.
- Explicit upload/readback boundaries.
- Measured optimization over vibes.

Be suspicious of:

- Per-frame heap churn.
- Per-stamp allocations.
- Lock contention in render/presentation paths.
- Large JSON parsing during interaction.
- State queries in draw loops.
- Texture/buffer recreation during normal drawing.
- CPU readbacks in interactive rendering.
- Shader permutation explosions without visible keys.

Use frame time, not FPS folklore. Measure CPU submission, GPU time, synchronization, bandwidth, and allocation separately when possible.

## Error Handling

Inside native core:

- Use explicit return values for recoverable initialization/load failures.
- Use `[[nodiscard]]` on important status-returning functions.
- Log useful context: subsystem, resource/path/name, dimensions, GL status, command.
- Crash only for programmer invariants that cannot be recovered safely.
- Fail loudly on shader compile/link and FBO creation errors.
- Keep hot-path error checking cheap after setup succeeds.

Avoid:

- Catch-all handlers that hide failures.
- Returning stale output without logging why.
- Continuing with program `0`, incomplete FBOs, or invalid textures.
- Turning bad project/user data into undefined behavior.
- Making `nullptr` mean five unrelated failures.

## Native Validation

Windows native quick path:

```bash
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_render_contract_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_low_level_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"
```

Current suite split:

- `engine_core_tests`: genuinely non-GL coverage. Keep this target free of OpenGL helper/object links and prefer test-only stubs over dragging render-only debug/GL plumbing back in. Discovered names are prefixed `core::`.
- `engine_render_contract_tests`: renderer behavior coverage that requires the shared GL harness. Discovered names are prefixed `render_contract::`.
- `engine_gl_low_level_tests`: explicit GL state/lifecycle/contract tests. This is where pass/FBO/readback/media-upload state contracts belong. Discovered names are prefixed `gl_low_level::`.

Windows targeted-test path:

- Prefer `cmd /c` or `shell: cmd` for `ctest` filter commands on Windows.
- Do not send `ctest -R "A|B|C"` through PowerShell unless you have escaped it for PowerShell parsing. Unescaped `|` is a pipeline operator there and the command can fail before `ctest` sees the regex.
- If a test build cache accidentally records `CMAKE_AR` as an MSYS/MinGW `ar.exe`, delete `EngineCore/out/build/x64-debug-tests` and re-run the documented `cmd /c` configure flow. If the environment still resolves the wrong archiver, reconfigure with `-D CMAKE_AR=D:\VS2026\VC\Tools\MSVC\14.50.35717\bin\Hostx64\x64\lib.exe` instead of trying to salvage the poisoned cache in place.
- Good patterns:

```bash
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R \"^core::MediaProbeTest\\.ProbePngFileClassifiesAsStaticImage$\" --output-on-failure"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests -R \"^render_contract::TiledLayerAssemblerFixture\\.AssemblesTilesIntoOneLayerSourceFramebuffer$\" --output-on-failure"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-low-level-tests -R \"^gl_low_level::LayerCompositePassContract\\.BeginCompositionTargetLeavesTargetBoundAndRestoresState$\" --output-on-failure"
```

- If `ctest -R` unexpectedly reports `No tests were found`, do not guess. First list discovered names:

```bash
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -N | findstr /I render_contract::TiledLayerAssembler"
```

- Then either:
  - rerun with the exact discovered full test name, or
  - use discovered numeric ids with `ctest -I first,last` when name filtering is acting strangely:

```bash
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -I 571,575 --output-on-failure"
```

- Practical rule: prefer the suite-specific preset when the bucket is known:
  - `x64-debug-tests` for mixed/full runs and `core::...`
  - `x64-debug-gl-tests` for `render_contract::...`
  - `x64-debug-gl-low-level-tests` for `gl_low_level::...`
- For one test, prefer the exact full discovered name including the prefix. For several adjacent tests in one fixture, `ctest -N` then `ctest -I` is often the least fragile option in this repo's Windows setup.

Integrated Windows path:

```bash
flutter build windows --debug
```

If a build uses local machine-specific compiler paths from `CMakePresets.json`, say so when a command cannot run in another environment.

## Post-Implementation Simplification Check

After native work, check:

- Did any class gain unrelated lifecycle, IO, UI, GL, and command responsibilities?
- Did I add an abstraction with only one implementation and no real test/platform seam?
- Did I add a manager/coordinator/service that only forwards calls?
- Did I create a new local helper even though an equivalent helper/utility already existed in another file?
- If similar native logic already existed, did I collapse to one canonical owner instead of preserving duplicates?
- Did I add a GL resource without clear create/destroy/recreate ownership?
- Did I mix viewport size with document/canvas size?
- Did I hide an error behind stale state, `false`, `nullptr`, or a generic status?
- Did I add global mutable state because ownership was hard?
- Can the new logic be tested without GL? If yes, is it isolated enough?
- Did this preserve the current Flutter texture/readback path?
- Is the changed code smaller, clearer, or better bounded than what it replaced?

## What Agents Must Avoid

- Binding engine code permanently to Windows plugin types.
- Expanding `Renderer` with unrelated host/plugin responsibilities.
- Building production panels in ImGui when Flutter owns them.
- Exposing raw C++ classes directly to Dart.
- Exposing raw OpenGL handles casually.
- Adding global mutable state for convenience.
- Adding manager hierarchies before current code needs them.
- Mixing math, IO, GL, and platform code into one untestable lump.
- Future-proofing with fake interfaces.
- Hiding native failures behind silent fallbacks.
- Treating readback as the forever viewport strategy without measurement.
- Splitting files to look architectural while preserving the same bad coupling.

## Definition Of Good Native Work

Good native work in AnimationAPP is:

- Direct.
- C++17-clean.
- RAII-based where context rules allow it.
- Context-loss-aware.
- Explicit about ownership.
- Minimal at the Flutter boundary.
- Clear about CPU state versus GPU resources.
- Testable without GL when possible.
- Correct with the current Windows texture/readback bridge.
- Structured so render/effect/brush systems can grow without rewriting unrelated code.
- Smaller, clearer, or better bounded than what it replaced.
