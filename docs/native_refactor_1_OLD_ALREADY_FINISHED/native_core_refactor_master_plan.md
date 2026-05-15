# EngineCore Refactor Master Plan

This is the master plan for breaking up `EngineCore` while keeping the current drawing pipeline working. It intentionally does not include detailed phase subplans. Each phase links to a future subplan file that another agent can write in a smaller context.

## Goal

Prepare the native core for an After Effects / Alight Motion style editor:

- Projects with resolution, FPS, duration, and background color.
- Compositions with ordered layers.
- A basic `Layer` model.
- A `RasterLayer` that hosts the current brush-driven paint surface and can later hold imported PNGs, video frames, and editable raster content.
- Renderer structure ready for onion skinning, image/video import, tiered frame cache, effect stacks, and composition rendering.
- OpenGL resource code that removes repeated boilerplate without hiding lifetime, context, or ownership.

Keep the Windows readback texture path working at every phase.

## Current Findings

`EngineCore/src/rendering/canvas.cpp` is the main monolith at roughly 3k lines. It currently owns all of these:

- Canvas render targets and ping-pong FBOs.
- Stroke input smoothing and Catmull-Rom sampling.
- Stamp dynamics, fade, smudge, color mix, masking, and packed instance generation.
- Brush shader variant compilation and static sampler binding.
- Brush draw submission and scratch-to-canvas compositing.
- PNG save/load for canvas content.
- Brush preset save/load/list behavior.
- Brush texture URI resolution and animated brush tip loading.
- Context-loss backup/restore.
- Default brush preset generation.

`EngineCore/src/rendering/renderer.cpp` is smaller but mixes:

- Engine GL initialization.
- Output FBO/readback presentation.
- ImGui debug resource setup.
- Canvas bootstrap.
- Pointer coordinate conversion and stroke lifecycle.
- File operation flushing.

`EngineCore/src/engine_api.cpp` currently mixes:

- C ABI handle validation and status/error reporting.
- Input batch validation.
- Binary payload encode/decode.
- Brush command dispatch.
- Save/load calls directly to `Canvas`.

`EngineCore/include/brush_engine/brush.h` is runtime-heavy. It is mostly plain data and already serializes in place, which is good. But `BrushSettings` also contains derived GPU resources (`Texture2D`, `Texture2DArray`) beside persistent URI fields. That makes brush state harder to reuse for project serialization and context restoration.

The existing GL wrappers are useful, but they are not yet shaped for a larger compositor:

- `Texture2D`, `Texture2DArray`, `Framebuffer`, `Shader`, `Mesh`, and UBO wrappers exist.
- `GLResourceManager` uses `shared_ptr`, virtual dispatch, weak registration, and callbacks. This is acceptable for current context-loss recovery but should not become the hot-path ownership model.
- Shader uniform caching uses `unordered_map<string, GLint>`, which is fine during setup/debug but should not be used as the long-term contract for hot render passes.

## Non-Negotiables

- No duplicated schema structs.
- No DTO/envelope for internal native state.
- No layer manager, renderer manager, factory, command bus, or service class that only forwards calls.
- No virtual layer/effect hierarchy until multiple real implementations require it.
- No heap allocation in serialization.
- No copying large runtime structs for serialization.
- Runtime structs that are durable project state get `serialize()` directly.
- GPU resources stay derived runtime state and are never serialized.
- Viewport/output resize stays separate from document/composition resize.
- Each phase must preserve current brush drawing and Windows pixel-buffer presentation.

## Planned New Types And Functions

These are the types/functions this plan expects future phases to consider. Subplan agents should trim, rename, or defer them if a phase can be smaller. Do not add one-line aliases.

### Durable Project And Composition State

- `ProjectSettings`: Plain runtime struct for resolution, FPS, duration, and background color. Needed because these are project creation invariants, not viewport state.
- `Composition`: Plain runtime struct owning composition settings and ordered layers. Needed to separate document state from renderer output size.
- `Layer`: Plain runtime struct for common layer fields: id, name, kind, visibility, opacity, blend mode, transform, time range. Needed because the editor target is layer-based.
- `LayerKind`: Small enum for concrete layer payload selection. Needed to avoid virtual dispatch while only raster layers exist.
- `RasterLayer`: Plain runtime struct for raster-layer durable state plus owned raster surface handle/index. Needed because current canvas becomes one layer type, and imported PNG/video frames need the same editable raster destination later.
- `LayerTransform`: Plain struct for position, scale, rotation, anchor, and opacity-related transform math. Needed because composition and effects need shared transform math independent of Flutter UI.
- `ProjectDocument`: Owns `ProjectSettings`, one or more `Composition` objects, and active composition/layer ids. Needed as the CPU-side durable document root.

### Project Creation Bridge

- `EngineProjectCreateParams`: Versioned C ABI struct with size/version, width, height, fps numerator/denominator, duration frames, and background RGBA. Needed because project creation crosses the C ABI and needs validation.
- `engine_create_project(void* handle, const EngineProjectCreateParams* params)`: Explicit C ABI command for document semantics. Needed so viewport resize does not mutate document size.
- `Renderer::createProject(const ProjectSettings&)`: Applies a validated project to native runtime state. Needed because renderer owns native document lifetime, not the bridge.

### Brush CPU Pipeline

- `BrushRuntimeResources`: Holds resolved brush/mask textures and texture arrays derived from `BrushSettings` URIs. Needed to remove GPU resource ownership from serializable brush settings without duplicating settings.
- `BrushStamp`: Move current `Canvas::StampData` into brush code. Needed because fade-out and rerender store stamp state independent of GL.
- `BrushStrokeState`: Owns current stroke points, smoothing history, distance remainder, fade state, dirty bounds, and timed dab state. Needed because stroke sampling should be testable without GL and should not live inside layer/composition code.
- `BrushStrokeSampler`: Direct functions over `BrushStrokeState`, `BrushSettings`, and output vectors. Needed to remove non-GL stroke sampling from `Canvas` while preserving the current algorithm.
- `emit_brush_stamp(...)`: Nontrivial brush dynamics function that computes one stamp. Needed because current `Canvas::emitStamp` is a large algorithm, not a one-line wrapper.
- `append_packed_stamp(...)`, `append_packed_coverage_stamp(...)`, `append_packed_soft_segment(...)`: Move current packing helpers out of generic `Utilities`. Needed because packed layout is a shader ABI rule.

### Raster Painting GPU Pipeline

- `BrushProgramSet`: Owns brush shader variants and static sampler/block bindings. Needed because shader variant selection and GL program lifetime are separate from raster layer content.
- `BrushDrawCache`: Plain struct for cached brush draw state currently stored as many `m_cached...` fields. Needed to reset/carry cached GL state explicitly per program set without bloating layer data.
- `RasterPaintTargets`: Owns scratch, clean/live ping-pong, and smudge state targets for one raster layer. Needed because future layer stack will contain multiple raster layers, not one global canvas.
- `RasterPaintPass`: Direct draw/composite functions that render packed stamps into `RasterPaintTargets`. Needed to move GL pass submission out of document/layer state.
- `PresentPass`: Owns the output blit/present shader and fullscreen VAO. Needed because output presentation is independent of painting.

### GL Resource Layer

- `TextureDesc`: Plain allocation descriptor for target, dimensions, format, type, filter, wrap. Needed to recreate textures/FBOs without scattering format arguments.
- `FramebufferDesc`: Plain allocation descriptor for color/depth attachments. Needed because compositor passes will create many targets with explicit formats.
- `FullscreenTriangle`: Move-only VAO wrapper for full-screen passes. Needed because OpenGL 3.3 core requires a bound VAO and multiple passes need this exact invariant.
- `ReadbackBuffer`: Owns reusable CPU byte storage for readback and stride repack. Needed to keep presentation readback allocation behavior explicit and local.
- `RenderTargetPool`: Deferred until cache/effect phases. Only add when repeated temporary targets exist. Needed later for effect stack and frame cache, but not during the first canvas split.

### IO And Serialization

- `save_project(ProjectDocument&, const char* path)` / `load_project(ProjectDocument&, const char* path)`: Nontrivial format functions. Needed because project files combine metadata and raster payloads.
- `serialize()` functions on `ProjectSettings`, `Composition`, `Layer`, `RasterLayer`, `LayerTransform`, and brush structs. Needed for in-place serialization with no mirror schema.
- `ImageRgba8`: Plain decoded RGBA8 image buffer for PNG/project payload IO. Needed so import/save/load code shares one explicit row-order/channel contract.
- `read_png_rgba8(...)` / `write_png_rgba8(...)`: IO functions moved from broad utilities in the project IO phase. Needed because image IO has format, color-space, and row-order rules. Later import phases must reuse these functions, not create a second PNG path.

### Timeline, Cache, Effects

- `FrameTime`: Plain integer frame index plus FPS conversion helpers only when needed. Needed to avoid mixing seconds, frames, and sample times.
- `FrameRange`: Plain inclusive/exclusive frame range. Needed for layer visibility and cache keys.
- `FrameCacheKey`: Plain key for composition id, frame, layer/effect revision, resolution, and quality tier. Needed before adding a tiered cache.
- `FrameCache`: Add only after keys and invalidation rules exist. Needed later for preview/render acceleration.
- `Effect`: Plain runtime struct for effect type and parameters, initially data-only. Needed before implementing effect stack.
- `EffectStack`: Owned vector of `Effect` on a layer. Needed once at least one real GPU effect pass exists.

## Phase Plan

### Subplan Coverage Status

Current repository has authored subplans for all planned phases `00..11`:

- `docs/native_refactor_phase_00_baseline.md`
- `docs/native_refactor_phase_01_project_document.md`
- `docs/native_refactor_phase_02_brush_runtime_resources.md`
- `docs/native_refactor_phase_03_stroke_sampler.md`
- `docs/native_refactor_phase_04_raster_paint_pass.md`
- `docs/native_refactor_phase_05_raster_layer.md`
- `docs/native_refactor_phase_06_composition_renderer.md`
- `docs/native_refactor_phase_07_project_creation_io.md`
- `docs/native_refactor_phase_08_gl_resources.md`
- `docs/native_refactor_phase_09_onion_skin.md`
- `docs/native_refactor_phase_10_frame_cache.md`
- `docs/native_refactor_phase_11_effects_import_readiness.md`

Do not start implementation for a phase unless its subplan still matches the master intent and the previous phase exit criteria are satisfied. If a subplan drifts from the master, patch the plan first rather than improvising during implementation.

### Phase 0: Baseline And Guardrails

Subplan: [native_refactor_phase_00_baseline.md](native_refactor_phase_00_baseline.md)

Purpose: make current behavior measurable before moving code.

Scope:

- Record current file responsibilities and build/test commands.
- Add or extend focused tests around input batch validation, bridge status errors, brush settings payload round-trip, viewport resize versus document size, GL resource smoke, and PNG save/load if practical.
- Add a small `docs/native_refactor_progress.md` checklist if useful.
- No production architecture changes.

Exit:

- `engine_core_tests` and `engine_gl_tests` pass on Windows.
- Current drawing, save/load PNG, brush preset commands, and viewport resize still work.
- Known test gaps are written down.

### Phase 1: Project And Composition CPU State

Subplan: [native_refactor_phase_01_project_document.md](native_refactor_phase_01_project_document.md)

Purpose: create real document/composition/layer concepts before splitting render code around them.

Scope:

- Add plain durable structs: `ProjectSettings`, `ProjectDocument`, `Composition`, `Layer`, `RasterLayer`, `LayerTransform`.
- Keep one default composition and one raster layer matching current 1920x1080 behavior.
- Move hardcoded bootstrap canvas dimensions into project settings.
- Keep current `Canvas` implementation as the raster payload renderer for now.
- Add serialization functions directly on new runtime structs, but do not replace save/load yet unless tiny.

Exit:

- Engine initializes a project document with one raster layer.
- Viewport resize only changes output FBO/readback size.
- Project creation settings exist in native state even if Flutter still uses defaults.

### Phase 2: Brush Data Versus Brush GPU Resources

Subplan: [native_refactor_phase_02_brush_runtime_resources.md](native_refactor_phase_02_brush_runtime_resources.md)

Purpose: make brush settings serializable project data and keep derived GPU resources separate.

Scope:

- Remove `Texture2D` / `Texture2DArray` ownership from `BrushSettings` by moving resolved resources into `BrushRuntimeResources`.
- Keep URI fields in `BrushSettings`.
- Update preset load/apply to preserve current behavior without serializing GPU pointers.
- Move brush texture loading/resolution out of `Canvas` into direct brush asset functions.
- Keep `BrushSettings::serialize()` in place on the runtime struct.

Exit:

- Brush preset list/load/set/get still works.
- Brush settings payload still round-trips.
- No duplicated brush settings schema exists.

### Phase 3: Extract Non-GL Brush Stroke Pipeline

Subplan: [native_refactor_phase_03_stroke_sampler.md](native_refactor_phase_03_stroke_sampler.md)

Purpose: pull stroke sampling and stamp generation out of the GL canvas.

Scope:

- Move current stroke state into `BrushStrokeState`.
- Move `Canvas::StampData` to `BrushStamp`.
- Move `Canvas::emitStamp`, smoothing, timing, fade, dirty bounds, and Catmull-Rom sampling into brush CPU functions.
- Move packed instance helpers from `Utilities` into brush/shader ABI packing code.
- Leave actual GL drawing/compositing in `Canvas` for this phase.

Exit:

- Current stroke rendering is pixel-equivalent or visually equivalent.
- Brush CPU behavior has non-GL unit tests for spacing, fade, rotation mode, timed dabs, and packing sizes.
- `Canvas` no longer owns stroke sampling details.

### Phase 4: Extract Raster Paint GPU Passes

Subplan: [native_refactor_phase_04_raster_paint_pass.md](native_refactor_phase_04_raster_paint_pass.md)

Purpose: separate raster layer state from the GL passes that modify it.

Scope:

- Add `RasterPaintTargets` for scratch, clean/live ping-pong, and smudge FBOs.
- Add `BrushProgramSet` for shader variants and static uniforms.
- Add `BrushDrawCache` for cached GL uniform/state fields.
- Add `RasterPaintPass` for brush instance draw, soft mask draw, scratch composite, smudge state update, and target clear.
- Keep GL state explicit inside pass functions.
- Keep current `Canvas` as a thin compatibility owner until later phase removes it.

Exit:

- Painting still works.
- Shader variant code is no longer in `Canvas`.
- Render target ownership for a raster layer is visible and reusable.

### Phase 5: Replace Global Canvas With Raster Layer

Subplan: [native_refactor_phase_05_raster_layer.md](native_refactor_phase_05_raster_layer.md)

Purpose: turn the current canvas into the first real layer type.

Scope:

- Make the default project contain one active `RasterLayer`.
- Route pointer strokes to the selected editable raster layer.
- Make raster layer dimensions come from the composition/project, not viewport.
- Keep one active raster layer path first; do not add multi-layer editing UI policy in native.
- Preserve public engine behavior.

Exit:

- Current brush pipeline paints into a `RasterLayer`.
- Adding a second raster layer is mechanically possible in native state.
- Renderer no longer assumes one global canvas as the document.

### Phase 6: Composition Renderer And Layer Stack

Subplan: [native_refactor_phase_06_composition_renderer.md](native_refactor_phase_06_composition_renderer.md)

Purpose: render ordered layers into a composition output.

Scope:

- Add direct composition render code for ordered visible layers.
- Add a simple layer compositing shader/pass using current blend modes where possible.
- Add layer opacity and transform support at the render level.
- Keep render graph ideas out until real dependency hazards appear.
- Keep `Renderer` as frame orchestrator: update active edit target, render composition, present output.

Exit:

- One or more raster layers can be composited.
- Layer visibility/order/opacity/transform have native behavior.
- `Renderer` delegates painting, composition, and presentation to concrete owners.

### Phase 7: Project Creation And Save/Load

Subplan: [native_refactor_phase_07_project_creation_io.md](native_refactor_phase_07_project_creation_io.md)

Purpose: add project creation scaffolding and move save/load from "PNG canvas" to real project documents.

Scope:

- Add `EngineProjectCreateParams` and `engine_create_project`.
- Add typed Flutter/Windows bridge method later in the matching bridge subplan, but keep native ABI first.
- Add project save/load format around actual runtime structs.
- Serialize project/composition/layer data in place.
- Store raster content as explicit payloads, not raw GL handles.
- Keep existing `engine_save` / `engine_load` behavior compatible enough for early dev, or intentionally replace it with project semantics if the subplan documents the break.

Exit:

- New project can specify resolution, FPS, duration, and background color.
- Save/load restores at least one raster layer and project settings.
- Viewport resize remains presentation-only.

### Phase 8: GL Resource Cleanup And Pass Utilities

Subplan: [native_refactor_phase_08_gl_resources.md](native_refactor_phase_08_gl_resources.md)

Purpose: make GL boilerplate reusable without hiding ownership.

Scope:

- Add `TextureDesc`, `FramebufferDesc`, and `FullscreenTriangle` only where current call sites repeat real setup.
- Convert single-owner resources away from `shared_ptr` where practical.
- Make recreate paths explicit from owning systems instead of relying only on global weak registration.
- Keep `GLResourceManager` until context-loss behavior is replaced safely.
- Improve shader logging with source names/variant defines.
- Avoid `unordered_map` uniform lookups in hot pass code by caching explicit locations in pass/program structs.

Exit:

- Raster/composition/present passes have clear create/destroy/recreate ownership.
- No raw GL handle is treated as durable state.
- Existing context-loss behavior is preserved or improved.

### Phase 9: Onion Skin Foundation

Subplan: [native_refactor_phase_09_onion_skin.md](native_refactor_phase_09_onion_skin.md)

Purpose: prepare animation drawing workflow without building a full timeline rewrite.

Scope:

- Add frame/time structs and active frame state to the project/composition.
- Add raster exposure or per-frame raster surface references in the simplest form that supports onion skin.
- Add onion skin render settings as composition/editor render state, not saved UI chrome unless desired.
- Render previous/next frames with tint and opacity in composition renderer.

Exit:

- Native renderer can draw current frame plus nearby raster frames.
- Current single-frame painting still works.
- Frame state does not leak into viewport size or Flutter widget concepts.

### Phase 10: Frame Cache Foundation

Subplan: [native_refactor_phase_10_frame_cache.md](native_refactor_phase_10_frame_cache.md)

Purpose: add cache keys and invalidation before effects/video make rendering expensive.

Scope:

- Define `FrameCacheKey` and invalidation counters for composition, layer, raster content, and effect settings.
- Add a small cache for composition preview targets only after key rules are stable.
- Keep cache storage explicit and bounded.
- Avoid asset/video decode caching until import exists.

Exit:

- Re-rendering unchanged frames can reuse cached results.
- Dirty edits invalidate the right layer/composition keys.
- No generic render graph or cache manager exists without measured need.

### Phase 11: Effect Stack And Import Readiness

Subplan: [native_refactor_phase_11_effects_import_readiness.md](native_refactor_phase_11_effects_import_readiness.md)

Purpose: create the minimum useful surface for GPU effects and imported media.

Scope:

- Add data-only `Effect` and `EffectStack` once at least one real effect pass is implemented.
- Add image import path that creates or fills a `RasterLayer`.
- Reserve video frame providers behind explicit asset APIs, but do not build video decode abstraction until importing video is in scope.
- Use composition renderer passes and frame cache keys from earlier phases.

Exit:

- A layer can have at least one native effect applied during composition.
- Imported image content can become editable raster layer content.
- The architecture can accept video/image providers without changing brush internals.

## Suggested Final Shape

Target direction after these phases:

```text
EngineCore/include/engine_api.h
EngineCore/src/engine_api.cpp
  - C ABI, validation, explicit command entrypoints, last error

EngineCore/include/project/
EngineCore/src/project/
  - ProjectSettings, ProjectDocument, Composition, Layer, RasterLayer
  - In-place serialization

EngineCore/include/brush_engine/
EngineCore/src/brush_engine/
  - BrushSettings, BrushRuntimeResources
  - BrushStrokeState, BrushStamp, stroke sampling, stamp packing
  - Preset IO

EngineCore/include/rendering/
EngineCore/src/rendering/
  - Renderer frame orchestration
  - CompositionRenderer
  - RasterPaintPass, RasterPaintTargets
  - PresentPass

EngineCore/include/rendering/gl/
EngineCore/src/rendering/gl/
  - Texture, framebuffer, shader, mesh, UBO, fullscreen triangle
  - Explicit descs and recreate ownership

EngineCore/include/io/
EngineCore/src/io/
  - PNG IO, project IO, asset decode/load helpers
```

## Phase Discipline

Each subplan must include:

- Files to touch.
- Types/functions to add, with justification.
- Types/functions to delete or inline.
- Tests to run.
- Expected compile/build impact.
- Migration steps that preserve current drawing.
- Simplification check at the end.

Each implementation phase should stop before starting the next phase if:

- Current drawing breaks.
- Save/load or brush preset commands break without intentional replacement.
- Viewport resize starts changing document size.
- A new class only forwards to one other class.
- Serialization duplicates runtime structs.
- A GL resource lacks clear create/destroy/recreate ownership.
