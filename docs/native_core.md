# Native Core Guidance for AnimationAPP Agents

`EngineCore` is AnimationAPP's performance engine: rendering, compositing, brush/canvas internals, GPU resources, native assets, serialization helpers, and other code that must stay fast, explicit, and testable. This document is only for native internals. For Dart/C++ bridge payloads, method channels, Windows host glue, C ABI shape, and texture presentation details, read `docs/cpp_flutter_bridge.md`.

The main rule is simple: do not add AI-generated ceremony. A creative engine needs sharp ownership, direct behavior, visible failure, and boring hot paths. Prefer the smallest clear implementation over fake abstractions, service layers, wrapper functions, and speculative architecture.

## 1. How To Investigate Native Code

Use clangd MCP first for C++ work in `EngineCore`. It understands symbols, references, types, overloads, and call graphs better than raw text search. Use `rg`/grep only when clangd is unavailable or clearly wrong.

Useful clangd tools:

- `workspace_symbol_search`: find a symbol when the file is unknown.
- `get_document_symbols`: inspect a dense file before editing.
- `get_hover`: confirm types, overloads, templates, and ownership.
- `find_definition`: jump to declaration/definition.
- `find_references`: locate uses before changing a contract.
- `get_call_hierarchy`: inspect incoming/outgoing calls. Prefer `symbol_name="Class::method"` where supported.
- `get_type_hierarchy`: inspect base/derived relationships.
- `get_diagnostics`: check parse/type errors before and after edits.

For `find_references`, put the cursor on the exact token. In `Class::method`, cursor on `Class` finds class references; cursor on `method` finds method references. Prefer header declarations or exact columns from `workspace_symbol_search` / `get_document_symbols`.

Workflow:

1. Locate the real owner with clangd.
2. Read definitions, references, call hierarchy, and diagnostics before editing.
3. Search for existing helpers/utilities before adding new ones.
4. Make the smallest contract-preserving change.
5. Run the narrowest relevant tests.

Do not run broad/default `clang-format` unless explicitly asked. `EngineCore` has no root `.clang-format`; tool defaults can create unrelated churn. If clangd appears stale, verify exact cursor placement and current symbols first, then rebuild/reconfigure only if the index is genuinely stale.

## 2. Current Native Shape

These are current facts, not final-architecture mandates.

- `EngineCore` builds a C++17 shared library target named `AnimationAPP`.
- `engine_api.h` exposes the C ABI. `engine_api.cpp` should stay thin.
- C ABI validation belongs in `engine_api_validation`; binary command handling belongs in `EngineCommandHandler`; the opaque handle points to `EngineInstance`.
- `EngineInstance` owns the native object graph behind the C ABI and routes bridge-facing operations to focused owners.
- `RendererProjectSession` owns `ProjectDocument`, `RasterLayerRuntimeTable`, `BrushToolState`, active project state, native undo entries, brush stroke history, and project/runtime payload state.
- `Renderer` owns render orchestration: paint edit routing, frame cache, composition renderer, passes, present/readback resources, overlay rendering, and final offscreen presentation FBO. Project/command operations should go through `EngineInstance` / `EngineCommandHandler`.
- `ViewportCameraController` owns native camera commands and output-pixel-to-composition mapping.
- `ThumbnailRenderer` is raster-only. Composition thumbnails and generic thumbnail source kinds were intentionally removed.
- `engine_pump_presentation` is the production viewport pump. It advances playback when requested, renders only when dirty/continuous state requires it, queues current-frame PBO readback, and publishes the previous completed PBO into the caller buffer.
- `engine_render_frame` remains for debug/test/current-surface paths. Production texture playback should use `engine_pump_presentation`.
- Production resize/presentation entrypoints are `engine_resize` and `engine_pump_presentation`.
- Raster thumbnail ABI is `engine_render_raster_payload_thumbnail_rgba8` and accepts raster payload IDs only.
- Viewport overlays render through the same output FBO/readback path as composition presentation.
- Project state is `ProjectDocument`, `Composition`, `Layer`, `RasterLayer`, effect stacks, onion skin settings, and active composition/layer IDs. Width, height, fps, duration, and background are composition fields only; do not duplicate them at project level.
- Raster content is backed by `RasterLayerRuntimeTable`, `PaintLayerRuntime`, frame exposures, and project/runtime payload IO.
- Current GL rendering includes `LayerCompositePass`, `OnionSkinPass`, `EffectPass`, `CompositionRenderer`, `PresentPass`, `FrameCache`, raster-only `ThumbnailRenderer`, `ReadbackBuffer`, and direct GL resource wrappers.
- Native brush presets/cache use `Utilities::getPrefDir(...)`; on Windows this should resolve under `%APPDATA%\AnimationAPP\`, currently `brushes/` and `brush_cache/`.
- `EngineCore/tests` contains core tests and Windows GL integration tests.
- ImGui may be used for debug overlays and in-viewport tooling. It is not the production editor UI.

If current ownership conflicts with `docs/native_renderer_refactor_plan.md`, preserve working behavior while moving ownership toward the plan. Do not use current facts to preserve temporary owners forever.

## 3. Ownership Boundaries

`EngineCore` owns renderer/canvas/brush/effects/native assets/native IO/engine API, GPU resource creation/destruction/recreation, CPU document state that backs renderable state, engine-side save/load once paths are supplied, and render timing inside engine frame calls.

Windows host glue owns WGL context creation/destruction, render thread integration, texture callback integration, pixel-buffer presentation, Flutter plugin code, and method-channel parsing.

Flutter owns editor UI/policy, file picker UX, input capture and normalization, viewport layout/texture display, toolbar, timeline, media panel, inspector, dialogs, settings, export UI, and production panels.

Hard boundaries:

- Do not bind `EngineCore` to Windows plugin types.
- Do not put editor UI policy in native core.
- Do not expose raw C++ classes directly to Dart.
- Do not let native systems know about Flutter widgets, Riverpod, shadcn, or method-channel maps.
- Do not build production panels in ImGui.

## 4. Minimum Useful Native Code

Write the smallest native code that expresses current behavior clearly.

Use this order:

1. Put behavior in the owner that already owns the data.
2. Reuse/extend an existing helper before adding a new one.
3. Extract a helper only after duplication or a real lifetime/contract boundary exists.
4. Add safety checks for real invalid input, resource failure, context loss, or threading failure.
5. Add type boundaries only when they protect GPU lifetime, CPU document state, asset IO, bridge IO, platform glue, or hot-path performance.
6. Delete dead placeholders and fake abstractions before adding files.

Good examples: a `BrushEngine` function that turns stroke input into stamps; a move-only GL texture wrapper with explicit context lifetime; a pure transform/bounds helper; a small asset URI resolver; `Renderer` orchestrating passes and delegating brush/canvas work to concrete owners.

Bad examples: `RendererManager`, `CanvasService`, or `BrushCoordinator` that only forward calls; one-implementation interfaces with no test seam; generic render graphs before real hazards exist; native command buses for a few calls; global registries because ownership was hard; alias ABI functions that only forward; wrappers that only curry constants; catch-all fallbacks that return stale state.

No-op wrapper rule: do not add functions whose body is basically `return other_function(args...)` or `return other_function(kMagic, kVersion, args...)`. Inline them unless the wrapper converts ABI/coordinate/ownership shape, centralizes a real invariant, hides state behind a valid public boundary, or adds logging/metrics/lifetime/failure policy.

Before adding an abstraction, answer: what duplication/complexity does it remove, who owns/tests it, what boundary does it protect, could it be a smaller function/plain struct/move-only wrapper, and can another agent safely modify it in one pass? Weak answers mean the abstraction is probably fake.

## 5. Core Design Rules

Separate durable CPU state from transient GPU state, engine logic from platform glue, renderer internals from interop API, document/canvas state from viewport/output size, and asset IO from draw submission. Keep non-GL logic unit-testable. Prefer small headers, plain data structs, move-only resource owners, explicit lifetimes, RAII where context rules allow it, and explicit `create`/`destroy` where GL context lifetime makes destructor cleanup unsafe.

Avoid raw owning pointers, global mutable state, synchronous file IO in interaction paths, shader compile in interaction paths, GPU allocation/readback in hot paths, and monolith splits that only move mud into more files.

## 6. Renderer Refactor Direction

This vocabulary describes direction, not files to create on sight.

- `Renderer`: frame entrypoints, subsystem wiring, render orchestration.
- `ProjectDocument` / `Composition` / `Layer`: durable project data.
- `RasterLayerRuntimeTable` / `PaintLayerRuntime`: derived raster GPU resources, frame exposures, paint destinations, payload/runtime binding.
- `CompositionRenderer`: composition-stack orchestration.
- `CompositionCompositor`: ordered blending of produced layer outputs.
- Source resolvers: source lookup/construction only, not post-processing or compositing.
- `TiledLayerAssembler`: tile runtime inspection and assembled raster-layer source construction.
- `LayerPostProcessor`: effects, masks, and adjustment hooks after source rendering.
- Layer renderers: produce one layer output for one layer kind.
- `OverlayPlanner`: explicit non-layer render inserts such as onion skin.
- `RendererPresentation`: viewport/output mapping and readback.
- `PaintEditSession`: pointer-to-brush-stroke lifecycle and active-layer commits.
- `BrushEngine`: stroke state, spacing, dynamics, stamps, and brush texture use.
- `ViewportOverlayRenderer`: selection bounds, transform gizmos, brush cursor, debug overlays.
- `Assets`: URI resolution, decode/load, CPU descriptors.
- GL wrappers: move-only handles with explicit context assumptions.

Do not create these names just because they are listed. Extract only when current code mixes responsibilities and the extracted owner has real behavior. When refactoring `Renderer`, prefer a few coarse entrypoints over many pass-through methods. Do not replace one god object with a service locator.

Renderer vocabulary: a scratch target is temporary reusable storage, not a cache hit; a cache entry is reusable output addressed by typed identity; a resolver answers source/result questions; a compositor blends ordered outputs.

## 7. Coordinate And Presentation Contract

Coordinates are ABI-sensitive. Never add a conversion unless the source and destination spaces are named.

Current spaces:

- `flutterViewportLocal`: Flutter logical viewport pixels, top-left origin, Y down.
- `engineOutputPixels`: native presentation FBO pixels at Flutter/native boundary, top-left origin, Y down.
- `canvasDocumentPixels`: active composition pixels, top-left origin, Y down.
- `layerLocalPixels`: layer pixels before layer transform, top-left origin, Y down.
- `workspaceLocalPixels`: bounded paint-workspace pixels relative to `PaintLayerRuntime::m_workspaceRect`, top-left origin, Y down.
- `glFramebufferPixels`: OpenGL framebuffer/window pixels, bottom-left origin, Y up.
- `textureUv`: normalized texture coordinates.
- `displayRows`: CPU/readback rows consumed by Flutter/file/thumbnail callers, top-to-bottom.

Stable conversion owners:

- Flutter input to output pixels: `ViewportInputSession.logicalViewportToOutputPixel`.
- Output/composition camera math: `ViewportCameraController` and `viewport_camera_math`.
- Active-layer paint routing: `RendererBrushInput::routePointerToActiveRasterLayer`.
- Layer/composition transforms: `visual_transform.h`, `CompositionRenderer`, `LayerCompositePass`.
- GL/display boundary helpers: `GlHelpers::enableTopLeftScissor`, `ReadbackBuffer::copy_to`, `layer_composite.frag`, brush shader helpers.

Production pointer path:

```text
Flutter PointerEvent.localPosition
  -> flutterViewportLocal
  -> engineOutputPixels
  -> EnginePointerEvent / pointerBatch
  -> Renderer::mapOutputPointerToComposition
  -> ViewportCameraController::mapOutputPointerToComposition
  -> canvasDocumentPixels
  -> RendererBrushInput::routePointerToActiveRasterLayer
  -> LayerRenderTransform::composition_to_local
  -> layerLocalPixels
  -> PaintEditSession::handlePointer
  -> PaintLayerRuntime / BrushEngine
  -> workspaceLocalPixels when bounded
  -> GL passes / ReadbackBuffer::copy_to
  -> displayRows
```

Rules:

- Name ambiguous values by space: `output_x`, `composition_y`, `layer_point`, `workspace_rect`, `gl_y`, `uv`.
- Do not compare `gl_FragCoord` directly with composition/layer/workspace points.
- Do not hand-inline top-left scissor flips; use `GlHelpers::enableTopLeftScissor`.
- Use `ReadbackBuffer` for GL row conversion when possible.
- Bounded workspaces subtract `m_workspaceRect.{x,y}` before local draw math and add it back before writing canonical layer tiles.
- `PaintEditSession` must not receive `ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS`; native routing converts to `ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS`.
- Tests that read GL pixels must say whether coordinates are top-left or GL bottom-left.

Flutter and the Windows pixel-buffer texture consume top-to-bottom rows. OpenGL readback is bottom-origin. `ReadbackBuffer::copy_to` is the presentation/readback boundary that converts GL rows into display rows. Do not add hidden Y flips in bridge parsing, camera math, present shader sampling, or Flutter input.

Regression cases: top-left brush input stays top-left after readback; brush preview appears at the requested display position; `PresentPass` preserves orientation; panning direction matches the requested drag; packed and strided readbacks both flip rows correctly.

## 8. OpenGL Context, Resources, And State

Only issue GL calls on a thread with the correct current context. GL object names belong to a context/share group. Keep WGL/EGL/platform context creation outside renderer helpers. CPU descriptors must be sufficient to recreate GPU resources that need restoration.

For each GPU resource, make ownership obvious: who creates it, which context/thread creates it, which context/thread destroys it, how it is recreated after context loss, whether CPU backup data exists, and how failure surfaces.

GL resource rules:

- GL resources are move-only.
- Copy operations are deleted unless doing an intentional deep GPU copy.
- `destroy()` tolerates empty/moved-from handles.
- Destructors call `destroy()` only when the context contract allows it.
- FBO completeness is checked at creation/recreation.
- Shader compile/link logs include source path, defines/profile, stage, and full log.
- Texture formats, sampler state, and buffer update strategy are explicit.
- UBO structs mirror GLSL layout with `alignas`, `static_assert`, and `offsetof`.
- Raw GL handles may pass inside renderer internals when lifetime is obvious, but they are not the engine data model.

Every pass must establish the state it depends on: FBO, viewport, scissor, depth, blend, blend equation, color/depth masks, `GL_FRAMEBUFFER_SRGB`, program, VAO, texture units, samplers, and UBO bindings. Do not rely on previous passes leaving useful state. Helpers that bind targets must make restore behavior obvious.

Current helper contract:

- Most FBO-mutating helpers bind the target and leave it bound.
- Callers that need FBO 0 call `GlHelpers::bindDefaultFramebuffer()`.
- `GlHelpers::clearFramebuffer` is the one-shot exception: it clears a target and restores FBO 0.
- `clearBoundBuffers` / `clearColorBuffer` clear the currently bound draw target only.
- `clearTexture2D` / `readTexture2D` use the shared scratch FBO.
- `copyFramebufferColor` / `blitFramebufferColor` leave destination bound as draw FBO and source as read FBO.
- `runFullscreenPass` binds the target FBO, applies scoped blend state, binds declared source textures, and draws with caller-owned fullscreen triangle.

Use existing scoped helpers: `ScopedBlendState`, `ScopedScissor`, `ScopedCommonDrawState`, `ScopedPackAlignment`, `ScopedUnpackAlignment`, and `ScopedFramebuffer`.

No `glGet*` in interactive frame code. Do not add `glGetIntegerv`, `glGetBooleanv`, `glIsEnabled`, or similar queries to pass execution, brush stamping, or presentation paths. State capture is acceptable inside scoped helper constructors. One-time setup, debug logging, tests, and postmortem diagnostics may use `glGet*`.

## 9. High-Signal Render Pitfalls

Do not re-expand these into long stories; they are known failure modes.

- Brush scratch coverage can draw nothing if it inherits alpha blending. Coverage shaders may write alpha as zero, so `GL_SRC_ALPHA` zeroes the contribution. Set additive coverage blending (`GL_ONE, GL_ONE`, `GL_FUNC_ADD`) where required.
- Blur/Smudge build `canvas_sample`, then stamp into `scratch`, then composite `scratch` back. After composing the sample, bind `scratch` again before stamp drawing.
- Brush-tip preview for procedural/texture tips bakes an outline by reusing the brush shader. Offscreen bake code must set every relevant uniform, including `uInstanceTranslation = vec2(0)` for the small bake FBO.
- Blank output with no GL errors is often inherited state: blend, color mask, scissor, viewport, FBO, texture units, or sRGB. Use RenderDoc/Nsight or opt-in debug logging; do not leave permanent frame-path `glGet*`.

Debug env vars:

- `ANIMATIONAPP_RENDER_DEBUG=1`: GL debug callback and object labels.
- `ANIMATIONAPP_RENDER_DEBUG_TEXTURES=1`: expensive texture summaries/readbacks.
- `ANIMATIONAPP_RENDER_DEBUG_LOG_FILE=1`: mirror logs to `debug-YYYYMMDD-HHMMSS.log`.
- `ANIMATIONAPP_RENDER_DEBUG_GL_VERBOSE=1`: include low-value driver notifications.

## 10. Color, Alpha, And Source Sampling

Brush scratch/filter outputs stay straight linear RGBA, but paint-layer storage, canonical raster tiles, tiled-layer assembly targets, and composition targets now store premultiplied linear RGBA. Convert once at the layer writeback boundary before the data re-enters stored layer/composition ownership.

UI, bridge, and serialized colors are display sRGB unless explicitly named linear. Decode once at the render boundary before writing linear targets. Encode once when exporting or presenting to RGBA8 display/readback buffers. CPU code should use `rendering/color_space.h`; GLSL should include `color_space.glsl`.

Project raster payload chunks now serialize stored premultiplied linear RGBA16F words directly. Do not add straight-alpha save/load conversions or old-version file readers.

Rules:

- Stored paint-layer/composition pixels are premultiplied RGBA: `rgb = color * a`, `a = coverage`.
- Composition background and brush setting colors are UI/API sRGB values; decode before rendering.
- Layer composition samples premultiplied RGBA and uses premultiplied alpha-over.
- Brush/smudge/blur shaders may premultiply locally for kernels/filtering/accumulation.
- Brush/filter outputs may stay straight, but composite/writeback into stored layer/composition targets must output premultiplied RGBA.
- Composition/paint intermediates should use float linear formats such as `GL_RGBA16F`.
- Final viewport/readback/raster-thumbnail targets may use `GL_RGBA8` after explicit linear-to-sRGB encoding.
- Manual straight alpha-over must divide by resulting alpha. `mix(dst.rgb, src.rgb, srcAlpha)` is only valid when `dst.a == 1`.
- RGB in alpha-zero pixels must not become visible color.

Straight alpha-over writeback:

```glsl
float outAlpha = srcAlpha + dst.a * (1.0 - srcAlpha);
vec3 outRgb = outAlpha <= 1e-6
    ? vec3(0.0)
    : (srcRgb * srcAlpha + dst.rgb * dst.a * (1.0 - srcAlpha)) / outAlpha;
```

Avoid fixed alpha blending into straight-RGBA targets unless the destination is known opaque or storage is intentionally premultiplied. For transparent/low-alpha destinations, use shader-computed straight-alpha-over into a separate FBO or ping-pong target.

Source-driven tools may sample the WYSIWYG source — background + visible layers below active layer + active layer live pixels — but commit only active-layer pixels. Do not bake underlay, background, or upper layers into the active layer. Uniform source should be a no-op for source-only tools. Blur/smudge across a real edge should derive pixels from that edge, not from brush color unless the mode intentionally injects color.

Regression cases: transparent brush color still composites source-driven scratch when appropriate; straight writeback over transparent destination stores straight color/alpha; source-only smudge over uniform white/transparent emits zero coverage; edge blur/smudge does not inject hidden background RGB; ping-pong preserves untouched pixels.

## 11. Canvas, Assets, IO, Serialization

Canvas/document state is not viewport state. Document/layer size changes only through explicit document/composition commands. Viewport resize changes output size and presentation buffers only. Brush strokes must not resample because a dock panel resized. Durable canvas/layer state must be CPU-described or recoverable; GPU render targets are derived runtime resources, not saved project truth. Use explicit names when dimensions coexist: `composition_width`, `output_width`, `target_width`, `layer_width`.

Keep serialization separate from rendering. Project/document/layer/effect state is durable and serializable. GPU resources are derived and recreatable. Brush presets are data, not UI state. Native brush presets/cache belong under app preferences (`%APPDATA%\AnimationAPP\` on Windows), not Documents or random working directories. Asset decode/load belongs behind explicit native asset APIs. Do not serialize raw GL handles, runtime pointers, or platform objects. Do not build large legacy importers or migration layers unless requested.

## 12. CMake, Tests, And Validation

Current native CMake builds `AnimationAPP` as a shared library, uses C++17, vendors native dependencies, uses `ENGINECORE_BUILD_TESTS` for GoogleTest, and supports Windows/Android-oriented presets. Windows Flutter build uses `windows/CMakeLists.txt` `ExternalProject_Add` with Ninja/MSVC, then imports `AnimationAPP.dll`.

Keep:

```cmake
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
```

Do not split targets for neatness. A future split such as `AnimationEngineCore` static + `AnimationEngineInterop` shared is valid only if it reduces real coupling, improves testing, or supports a real host boundary. Keep Flutter Windows integration building at every step.

Design native systems so most logic can be tested without GL. Good non-GL tests include brush dynamics, stroke smoothing, stamp spacing, asset URI/path resolution, curves, keyframe interpolation, timeline/transform math, serialization, blend CPU references, and command validation.

Test buckets:

- `engine_core_tests`: non-GL logic. Keep it free of GL links.
- `engine_render_contract_tests`: renderer behavior needing the shared GL harness.
- `engine_gl_low_level_tests`: GL state/lifecycle/FBO/readback/upload contracts.

Test the public owner contract, not internal call order. Use the narrowest bucket. Reuse `EngineCore/tests/gl_test_fixture.h` and shared helpers. Name tests after the contract they pin down. Do not preserve stale accidental behavior during cleanup.

Windows quick path:

```bash
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_render_contract_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_low_level_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"
```

Integrated Windows path:

```bash
flutter build windows --debug
```

Windows targeted-test notes: prefer `cmd /c` for `ctest -R`; unescaped `|` breaks in PowerShell. If no tests are found, list names with `ctest -N`. Prefer suite-specific presets: `x64-debug-tests` for full/core, `x64-debug-gl-tests` for `render_contract::...`, and `x64-debug-gl-low-level-tests` for `gl_low_level::...`.

## 13. Performance And Failure Policy

Design for desktop and mobile. Prefer persistent GPU resources, batched draw calls, instancing where useful, dirty rects when useful, GPU-side effects, compact command data, reusable transient buffers, explicit upload/readback boundaries, and measured optimization.

Be suspicious of per-frame heap churn, per-stamp allocations, lock contention in render/presentation paths, large JSON parsing during interaction, GL state queries in draw loops, texture/FBO/buffer recreation during normal drawing, CPU readbacks in interactive rendering, shader permutation explosions without visible keys, `glFinish`, and immediate query-result reads.

Use frame time, not FPS folklore. Measure CPU submission, GPU time, synchronization, bandwidth, and allocation separately where possible.

Failure policy:

- Use explicit return values for recoverable initialization/load failures.
- Use `[[nodiscard]]` on important status-returning functions.
- Log subsystem, resource/path/name, dimensions, GL status, and command.
- Crash only for programmer invariants that cannot be recovered safely.
- Fail loudly on shader compile/link and FBO creation errors.
- Keep hot-path checks cheap after setup succeeds.
- Do not hide failures with catch-all handlers, stale output, generic `false`, overloaded `nullptr`, program `0`, incomplete FBOs, or invalid textures.

## 14. Final Review Checklist

After native work, ask:

- Did any class gain unrelated lifecycle, IO, UI, GL, and command responsibilities?
- Did I add a one-implementation abstraction with no real test/platform seam?
- Did I add a manager/coordinator/service that only forwards calls?
- Did I add a helper even though an equivalent one already existed?
- Did I collapse similar logic to one canonical owner?
- Is every new GL resource's create/destroy/recreate ownership clear?
- Did I mix viewport size with document/canvas size?
- Did I hide an error behind stale state, `false`, `nullptr`, or a generic status?
- Did I add global mutable state because ownership was hard?
- Can the new logic be tested without GL, and is it isolated enough?
- Did this preserve the current Flutter texture/readback path?
- Is the changed code smaller, clearer, or better bounded than what it replaced?

Good native work is direct, C++17-clean, context-loss-aware, explicit about ownership, minimal at the Flutter boundary, clear about CPU state versus GPU resources, testable without GL where possible, correct with the current Windows texture/readback bridge, and smaller or better bounded than what it replaced.
