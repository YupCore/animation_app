# Native Core Streamline Refactor Master Plan

This plan follows the earlier `docs/native_refactor_1_OLD_ALREADY_FINISHED/` work. That refactor successfully added project/composition/layer data, early paint/raster runtime bindings, frame cache, onion skin, an effect pass, and GL wrappers. The next refactor should not restart those phases. It should make the current native core leaner, less repetitive, and safer for an After Effects / Alight Motion style editor.

This pass should be more invasive than a cleanup pass. The goal is a DAG-ready composition and paint-layer runtime foundation, not a full generic render graph. Build the seams that future timeline, undo, masks, keyframes, adjustment layers, effects, tiled cache, and export can attach to without another large rewrite.

## Product Direction

The native core should grow toward:

- Ordered layer stacks with clear CPU document state and derived GPU runtime state.
- GPU effect chains, preview/render cache tiers, and explicit invalidation.
- Paint layer runtime as the editable project-owned raster surface. The old `Canvas` class should disappear or become a short-lived compatibility wrapper.
- Brush engine as one editing mode on paint layers, not the owner of imported media or generic raster content.
- Imported image, image sequence, and video layers stay read-only source layers. Users paint on paint layers, mask layers, or later attached paint tracks that remain separate edit data.
- Future vector/text/media engines that plug into composition without rewriting brush internals.
- OpenGL code contained in GL resources and render passes, with every pass declaring its state contract.
- Stable IDs and property addresses that future keyframes and undo can reference.

Keep the Windows readback texture path working throughout. Defer bridge/API breaking changes until a phase owns both native and Flutter/Windows glue.

## Current Findings

The codebase is no longer a single-canvas engine, but several phase artifacts remain.

- `Renderer` still mixes engine frame orchestration, paint/runtime allocation, project save/load/import, pointer session state, ImGui resource setup, readback, cache invalidation, and document mutation. It is the main coordination bottleneck.
- `Canvas` still owns raster surface lifecycle, brush preset IO, noise texture loading, brush mesh layout, UBO projection/settings updates, stroke update scheduling, PNG import/export, context backup/restore, and paint pass wiring. Treat it as temporary compatibility code, not a destination architecture.
- `RasterPaintPass` is the largest direct OpenGL caller. That is acceptable in principle, but its state setup is verbose, repeated, and protected by local uniform caches that are specific to brush drawing rather than a reusable pass contract.
- `CompositionRenderer` does layer traversal, cache key construction, effect ping-pong allocation, effect dispatch, onion skin overlay collection, and GL error debug logging in one flow. It is close to becoming the next god object.
- GL wrappers exist (`Texture2D`, `Texture2DArray`, `Framebuffer`, `Shader`, `Mesh`, `UniformBufferObject`, `FullscreenTriangle`), but higher-level code still reaches for raw `GLuint`, repeated `glUniform*`, repeated sampler binding, and ad hoc temporary FBO/readback helpers.
- Project data and runtime paint payloads are split, but lookup is vector-scan based and copied in several forms (`find_raster_runtime_state`, `RasterLayerRuntimeLookup`, active payload resolution). Current names still say raster; the next phase should migrate the concept toward paint payload/runtime naming so imported media remains distinct.
- Effects are represented as `param0..param3` and one `EffectPass`. This is fine for a first effect, but the next phase needs a small typed effect execution table before more effects duplicate pass code.
- `FrameCache` is a useful first cache, but it keys whole composition output only. It lacks layer/effect tier language, memory policy hooks, and targeted invalidation beyond composition-wide clearing.
- `ProjectRuntimeRasterSource` / `ProjectRuntimeRasterSink` still identify saved pixels by composition/layer only, while `RasterFrameExposure` already allows multiple raster payloads per layer. Current project IO writes one raster chunk per layer, not one chunk per exposed payload. Fix that before timeline/onion-skin payload work relies on save/load.
- `engine_api.cpp` still routes brush command payloads through `Renderer::getCanvas()` and active `Canvas` brush preset methods. Canvas removal needs a replacement brush/settings/preset owner before this API path can be cleaned up.
- Brush asset loading is split awkwardly: `AssetResolver` is a singleton with placeholder `uid://` cloud/cache behavior, and `AnimatedBrushTipLoader` performs both CPU decode and GL texture creation. Phase 06 should decide what is real now and separate CPU asset decode from context-bound GPU upload where practical.
- Presentation/readback is an explicit boundary, but `Renderer::readPixels` still owns raw `glReadPixels` state and `ReadbackBuffer` row-copy behavior. Include this in the pass/readback contract audit so it does not remain an unplanned GL leak.
- Tests are broad and valuable. Keep them as phase gates, especially the WGL integration tests around brush, composition, effects, frame cache, import, and context restore.

## Render Plan Direction

Do not build a full generic render graph in this pass. Build the render plan foundation that can become one later:

```text
evaluate composition frame
  -> resolve layer stack at time
  -> for each visible layer:
       resolve source
       apply masks
       apply layer effects
       composite or feed adjustment layer
  -> present/cache/export target
```

This shape creates graph seams without a scheduler, resource aliasing system, or generic pass hierarchy.

Foundation worth adding now:

- Stable IDs for composition, layer, paint payload, media source, effect, mask, and animatable property.
- `LayerKind` prepared for Paint, Image, Video, Text, Shape, Adjustment, and Audio. Current `Raster` naming in code should be treated as a migration artifact unless the type is truly low-level texture storage.
- Runtime payload table keyed by composition/layer/frame/payload, replacing repeated vector scans.
- Project IO payload identity keyed by composition/layer/payload or equivalent stable payload ID, not just composition/layer.
- `LayerEvaluation` or `RenderSource` data that describes source framebuffer/texture, bounds, color space, revision, and validity.
- Effect chain executor with explicit ping-pong targets.
- Cache key model that includes time, layer revision, effect revision, mask revision, quality tier, and output size.
- Property path/address model for future keyframes and undo: layer transform, opacity, effect parameter, mask parameter.
- Mutation/revision discipline where each edit increments the exact dirty owner.

Do not implement now:

- Full timeline UI.
- Full undo stack.
- Real tiled cache.
- Adjustment layer behavior beyond planned traversal contracts.
- Mask editor.
- Full keyframe engine.
- Automatic graph scheduler or transient resource aliasing.

## OpenGL Direction

Low-level GL calls should be allowed in only these places:

- `rendering/gl/*`: owning wrappers and small GL utilities.
- Render passes: `RasterPaintPass`, `LayerCompositePass`, `OnionSkinPass`, `PresentPass`, `EffectPass`, future vector/text/media/effect passes.
- Presentation/readback boundary: `PresentPass`, `Renderer::readPixels`, and `ReadbackBuffer` until the Windows texture path changes.
- Debug/test harness code.

Every render pass should have an explicit contract:

- Inputs: source framebuffers/textures, UBOs, samplers, dimensions, blend mode, scissor/dirty rect, color space.
- Outputs: target framebuffer(s), modified ping-pong targets, cache target.
- GL state set by the pass: FBO, viewport, blend, blend equation, scissor, depth, cull, sRGB, color/depth masks, program, VAO, sampler units, UBO bindings.
- Recreate behavior after context loss.
- Failure behavior and log context.

Do not hide OpenGL behind a generic render graph yet. Add small pass helpers only when they remove repeated setup now:

- Fullscreen source-to-target pass setup.
- Ping-pong effect chain target switching.
- Blend/composite state setup.
- Mask application pass shape.
- Render target allocation/reuse.
- Explicit sampler and UBO binding contracts.

## Generic Pass Interface Decision

Do not add `IRenderPass` yet.

Likely pass families from the feature checklist:

- Paint-layer editing: brush stamps, erase, fill, selections, and mask painting.
- Fullscreen image effects: blur, glow, hue/saturation, curves, levels, noise, transform.
- Compositing: layer blend modes, opacity, transforms, adjustment layers.
- Masks: raster mask apply, vector mask rasterize/apply, feather.
- Text/shape/vector: source generation, then normal effects/composite flow.
- Cache/export/present/readback.

That is enough render work to justify shared pass utilities, but not enough yet to justify one base interface. These passes do not share one useful call shape. Raster paint mutates ping-pong layer targets and consumes brush instance buffers. Effects consume one source and write one target. Compositing consumes source, layer state, and destination. Masks may consume source, mask, feather settings, and target. Text/vector may generate source textures from CPU/vector data.

A guessed interface such as `IRenderPass::execute(RenderContext&, RenderResources&)` would probably create a vague context bag and push type safety into runtime checks. Direct typed entrypoints are better until the common shape is proven:

```cpp
EffectChainExecutor::apply(layer_source, layer.effect_stack, scratch_targets);
LayerCompositePass::compositeRasterLayer(state, source, target);
RasterPaintPass::renderBrushInstances(...);
MaskPass::applyRasterMask(source, mask, target, settings);
```

Revisit a generic pass interface only after the engine has masks, several real effects, and at least one non-raster visual source. At that point the interface can be based on real common data: pass dependencies, read/write targets, profiling hooks, backend constraints, and cache/export sharing.

## Target Ownership Shape

```text
Engine API
  - C ABI validation, command decoding, last error, no render policy.

Renderer
  - Frame tick orchestration, active render session, output FBO/readback, high-level dirty/cache decisions.

Project runtime
  - ProjectDocument CPU state.
  - Runtime payload table mapping composition/layer/payload/frame to concrete runtime surfaces.
  - Project IO payload source/sink helpers that round-trip every exposed paint payload.

Paint engine
  - PaintLayerRuntime / PaintSurfaceRuntime owns editable raster paint state and targets.
  - BrushController / StrokeRuntime owns current brush edit session.
  - Brush settings and preset operations reachable from engine_api without exposing Canvas.
  - RasterPaintPass owns brush GL submission and scratch compositing.

Media engine
  - Image/video sequence layers resolve immutable decoded source frames.
  - Paint and masks are separate project-owned edit data, not mutations of source media.

Composition engine
  - Layer traversal and visibility/time resolve.
  - Per-layer source resolve.
  - Effect chain execution.
  - Onion skin overlay scheduling.
  - Mask/effect/composite sequence.
  - Adjustment-layer-ready traversal contract.

GL resources
  - Move-only handles, descriptors, recreate rules, shader/program contracts.

IO/assets
  - Project file format, PNG decode/encode, brush asset resolution, media/vector/text assets later.
```

These names are direction, not a mandate. If an extraction only forwards calls, inline it.

## Subplan Index

- [Progress And Handoff Tracker](native_core_streamline_progress.md)
- [Phase 00: Baseline Audit And Contracts](native_core_streamline_subplans/phase_00_baseline_audit_and_contracts.md)
- [Phase 01: GL Pass Contracts And State Helpers](native_core_streamline_subplans/phase_01_gl_pass_contracts_and_state_helpers.md)
- [Phase 02: Paint Layer Runtime And Canvas Removal](native_core_streamline_subplans/phase_02_paint_layer_runtime_and_canvas_removal.md)
- [Phase 03: Renderer Orchestration And Edit Sessions](native_core_streamline_subplans/phase_03_renderer_orchestration_and_edit_sessions.md)
- [Phase 04: Composition, Effects, And Cache Pipeline](native_core_streamline_subplans/phase_04_composition_effects_and_cache_pipeline.md)
- [Phase 05: Project Runtime Payloads And IO Boundaries](native_core_streamline_subplans/phase_05_project_runtime_payloads_and_io_boundaries.md)
- [Phase 06: Brush Resources And Shader ABI Cleanup](native_core_streamline_subplans/phase_06_brush_resources_and_shader_abi_cleanup.md)
- [Phase 07: GL Resource Lifecycle And Context Restore](native_core_streamline_subplans/phase_07_gl_resource_lifecycle_and_context_restore.md)
- [Phase 08: Validation, Tests, And Regression Gates](native_core_streamline_subplans/phase_08_validation_tests_and_regression_gates.md)

## Phase Order

Do phases in order unless a subplan explicitly proves independence.

Phase 00 records current behavior and marks state contracts. Phase 01 makes GL state explicit so later file movement does not preserve flaky state. Phase 02 kills `Canvas` as the target abstraction and replaces it with paint layer runtime ownership. Phase 03 shrinks `Renderer` after paint/runtime ownership is clear. Phase 04 turns composition/effects/cache into a DAG-ready render plan foundation without building a full render graph. Phase 05 cleans document/runtime/IO mapping and property identity. Phase 06 removes brush-specific duplication in resource and shader ABI setup. Phase 07 tightens context restore and GL wrapper consistency. Phase 08 keeps this refactor from becoming another unverified architecture pass.

## Execution Handoff

Every phase must start by reading this master plan, `docs/native_core_streamline_progress.md`, the Phase 00 audit document once it exists (`docs/native_core_streamline_audit.md`), and the current phase subplan. If the audit document is missing, Phase 00 has not completed and implementation phases should not start.

At the end of each phase, update `docs/native_core_streamline_progress.md` with:

- phase status,
- changed files,
- tests run and failures,
- behavior intentionally deferred,
- next phase recommendation.

Phase 00 must create `docs/native_core_streamline_audit.md`. Later phases should append only concise updates to the progress file, not rewrite the audit unless a discovered fact invalidates it.

## Deferrable Breaking Changes

Allowed to defer until both native and bridge/UI phases are ready:

- Replacing `engine_save` / `engine_load` with project-only semantics.
- Renaming `Canvas` publicly if Flutter/Windows code still expects old behavior.
- Replacing readback presentation with direct shared texture presentation.
- Introducing non-paint layer kinds across the C ABI.
- Changing effect parameter payload format from four floats to typed parameters.
- Moving ImGui debug tooling behind a build flag if tests still depend on current setup.
- Real mask/keyframe/undo behavior beyond IDs, property paths, revision counters, and render plan seams.

Do not defer correctness issues:

- Hidden GL state dependencies between passes.
- Raw GL handles used as durable state.
- Viewport resize mutating document/layer dimensions.
- Cache hits that ignore layer/effect/raster content revisions.
- Silent project/import failures.

## System Refactor Direction

### Renderer

Shrink `Renderer` into orchestration. It should own output FBO/readback, frame timing, active project, pass instances, and calls into runtime systems. Move paint runtime allocation/lookup, project save/load payload callbacks, import scaling, pointer stroke session state, and dialog/file pending state into concrete owners or direct helper functions.

Subplan: `phase_03_renderer_orchestration_and_edit_sessions.md`

### Canvas / Paint Layer Runtime

Kill `Canvas` as the destination abstraction. Replace it with paint layer runtime ownership: paint targets, editable project-owned raster content, stroke session, selections later, masks later, and brush as one edit mode. Move preset IO and PNG IO out. Keep hot drawing paths local and direct.

Guardrail: do not turn paint layers into generic media layers. Imported stills, image sequences, and video remain source layers. Paint layers can overlay, matte, parent/link, or later attach to a media layer, but their pixels remain separate edit payloads.

Subplan: `phase_02_paint_layer_runtime_and_canvas_removal.md`

### Brush Engine

Keep `BrushSettings` durable and plain. Keep GPU brush resources derived. Move mesh instance layout creation and packed shader ABI descriptions near `stamp_packing` or a raster brush draw module so layout and packing cannot drift. Brush preset commands should stop depending on the active `Canvas` once a paint runtime / brush settings owner exists.

Subplan: `phase_06_brush_resources_and_shader_abi_cleanup.md`

### Raster Paint Pass

Keep OpenGL submission here, but make state setup declarative and local. Remove repeated uniform/sampler branch ladders where a small brush material state struct can express the active texture/mask mode. Avoid frame-loop `glGet*` except debug builds.

Subplan: `phase_01_gl_pass_contracts_and_state_helpers.md`

### Composition Renderer

Separate layer traversal/time resolve from GL compositing. Add a small per-layer render source result that can represent paint, image, video, text, shape, adjustment, and audio timing. Keep current paint-layer rendering first, but shape the traversal around source, masks, effects, adjustment-layer hook, and composite.

Subplan: `phase_04_composition_effects_and_cache_pipeline.md`

### Effects

Before adding a second real effect, replace `param0..param3` dispatch habits with a minimal typed effect execution path or parameter address model. Avoid virtual effect hierarchies until there are multiple meaningful implementations. Use ping-pong targets through a small chain executor, not ad hoc code in `CompositionRenderer`.

Subplan: `phase_04_composition_effects_and_cache_pipeline.md`

### Frame Cache

Keep the current composition cache, but define future tiers now: layer source cache, post-effect layer cache, composition preview cache, export-quality cache, and eventual tile cache. Do not implement all tiers immediately. First make keys and invalidation explicit enough to add tiers safely.

Subplan: `phase_04_composition_effects_and_cache_pipeline.md`

### Project Runtime And IO

Keep `ProjectDocument` as durable truth. Create a runtime payload table with stable keys and direct helpers for active/editable paint payload resolve. Move paint payload export/import callbacks away from `Renderer`. Project IO must round-trip every exposed paint payload, not only the canonical layer payload. Add property address conventions for future keyframes and undo, but do not implement full undo or graph editor behavior here.

Subplan: `phase_05_project_runtime_payloads_and_io_boundaries.md`

### GL Wrappers

Keep wrappers move-only and descriptor-backed. Add only small helpers with real invariants: shader program contract, texture binding slot, fullscreen target pass setup, scoped debug-only state probes. Do not create a `GLResourceManager` style hot-path owner.

Subplan: `phase_07_gl_resource_lifecycle_and_context_restore.md`

## Phase Exit Rules

Each phase must leave:

- `engine_core_tests` passing.
- Relevant WGL tests passing when the phase touches GL/rendering.
- Brush drawing, import, save/load, project creation, effects, onion skin, and frame cache behavior either preserved or deliberately documented as deferred/broken behind a planned follow-up.
- No new forwarding-only manager/service/factory.
- No project serialization mirror schema.
- No GL resource without clear create/destroy/recreate ownership.
- No broadened `Renderer` or `CompositionRenderer` responsibility.

## Suggested Validation Commands

From the repo root:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"
```

Run narrower tests during inner loops, but every phase that changes render behavior should end with the full native test set.
