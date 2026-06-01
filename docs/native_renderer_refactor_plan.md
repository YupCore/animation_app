# Native Renderer Refactor Plan

## Purpose

This plan replaces the old "fix GL foundations first" sequence with the next plan the codebase actually needs.

`TextureDesc` / `FramebufferDesc` work and `GlHelpers` centralization already happened. Those changes were useful groundwork, but they did not solve the structural problem: rendering logic is still centered around large owners that know too many unrelated things.

This plan pushes `EngineCore/` toward a layer-centric renderer:

- layer renderers produce layer outputs
- post-processing modifies layer outputs
- a compositor blends ordered outputs
- overlay planning inserts non-layer items like onion skin
- presentation maps the final composition output to the viewport/readback path

The goal is simpler ownership, not a bigger architecture.

## Inputs Used

- user-provided AI direction notes from the attached text file
- current native guidance in `docs/native_core.md`
- current repo structure in `docs/index.md`
- direct inspection of current `EngineCore/` code, especially:
  - `EngineCore/include/rendering/renderer.h`
  - `EngineCore/include/rendering/composition/composition_renderer.h`
  - `EngineCore/src/rendering/composition/composition_renderer.cpp`
  - `EngineCore/include/rendering/composition/frame_cache.h`
  - `EngineCore/src/rendering/composition/frame_cache.cpp`
  - `EngineCore/include/rendering/presentation/renderer_presentation.h`
  - `EngineCore/include/rendering/presentation/thumbnail_renderer.h`
  - `EngineCore/include/rendering/composition/layer_composite_pass.h`
  - `EngineCore/include/rendering/gl/gl_helpers.h`

## Current Code Reality

### 1. `Renderer` is still a god object

`EngineCore/include/rendering/renderer.h` still owns or coordinates:

- frame lifecycle and dirty-state policy
- project/session access
- composition rendering
- layer composite/effect passes
- frame cache
- presentation
- thumbnail rendering
- viewport overlay rendering
- brush input routing
- transform overlay drag state
- transform-content-bounds cache
- camera mapping helpers

That is too many responsibilities for one type. The final state should leave `Renderer` as a facade/wiring owner, not the place where rendering policy accumulates.

### 2. `CompositionRenderer` is still a second god object

`EngineCore/src/rendering/composition/composition_renderer.cpp` is still the center of too many decisions. It currently contains:

- layer source resolution
- workspace/runtime framebuffer decisions
- tiled raster assembly
- onion drawing collection
- effect-chain execution
- mask/adjustment hooks
- recursive composition rendering
- scratch/output target management
- final compositing and target finalization

Concrete helpers currently welded into this file include:

- `resolve_layer_render_source`
- `resolve_workspace_framebuffer_source`
- `resolve_runtime_framebuffer_source`
- `assemble_tiled_layer_source`
- `execute_layer_effect_chain`
- `apply_mask_hook`
- `apply_adjustment_hook`
- `composite_texture`
- `finalize_output_target`

That is exactly the shape this refactor must undo.

### 3. Tiled raster assembly lives in the wrong owner

`assemble_tiled_layer_source()` and its cache state live inside `CompositionRenderer`. That mixes:

- raster-runtime knowledge
- layer-source cache identity
- tile assembly policy
- composition-stack orchestration

Tile assembly should build a raster layer's own source output. It should not be composition orchestration code.

### 4. Onion skin is embedded in composition rendering

Current source resolution collects `previous_onion_drawings` and `next_onion_drawings`, and `renderCompositionToTarget()` composites them around the active raster layer.

That is the wrong ownership.

Onion skin is not part of "what this raster layer fundamentally is." It is an external render insert around a layer output.

### 5. Cache tier names exist, but tier behavior does not

`FrameCacheTier` already reserves:

- `LayerSource`
- `PostEffectLayer`
- `CompositionPreview`
- `CompositionExport`

But current cache behavior is still composition-preview-centric, and `FrameCache::invalidateLayer()` still falls back to composition-wide invalidation.

The tier split stays in the plan. It just needs to become real in a layer-centric pipeline.

### 6. GL foundation work is done, but not the destination

`GlHelpers` already centralized a useful amount of state/bind/draw setup. Good. That work should not be reopened as the main plan.

But the renderer still has many ownership problems above that GL layer. This plan starts there.

## Refactor Rules

### Hard rules

1. Do not re-open descriptor normalization or GL-state-centralization as new headline phases. They are done enough for this refactor.
2. Do not keep growing `Renderer` or `CompositionRenderer` while this plan is in flight.
3. Layer rendering, compositing, overlay planning, and presentation must be separate responsibilities.
4. Tiled raster assembly must become a layer-source subsystem, not more `CompositionRenderer` glue.
5. Onion skin must move out of layer source resolution and out of composition rendering internals.
6. Keep the frame-cache tier split in the plan.
7. Keep the internal render-plan / frame-graph idea in the plan, but only as a small internal IR.
8. Renaming, moving, folding, or deleting existing files is allowed.
9. Simpler beats more "architectural." One focused file is better than five tiny wrappers.
10. Do not invent a fake "render device" or generic framework to justify the split.

### Explicit non-goals

- no full RHI
- no public render-graph DSL
- no virtual-class-per-node system
- no manager/service/factory tree that mostly forwards calls
- no attempt to solve every future layer kind before raster and composition layers are clean
- no tile-level graph system in the first pass of this split

## Target Mental Model

Use this rule:

```text
Layer renderer produces pixels.
Post processor modifies pixels.
Compositor blends pixels.
Overlay planner injects non-layer pixels.
Presentation maps final pixels to viewport/output.
GL helpers bind/draw/clear; they do not define render architecture.
```

## Target Ownership

The direction should converge toward owners like these:

```text
Renderer
  high-level facade only
  owns frame entrypoints and wires major subsystems together

CompositionRenderEngine
  renders one composition at one frame
  does not own tiled assembly internals
  does not own onion policy
  does not own viewport presentation

CompositionCompositor
  owns accumulation/ping-pong targets
  composites ordered outputs

LayerSourceResolver
  resolves what a layer needs to render

TiledLayerAssembler
  assembles full raster-layer source output from tiles/cache/runtime

LayerPostProcessor
  effects
  masks
  adjustment hooks

RasterLayerRenderer
CompositionLayerRenderer
  render one layer kind into a layer output

OverlayPlanner
  onion skin
  brush preview
  transform/debug overlay inserts

RendererPresentation
  maps composition output to viewport output
  owns present/readback path
```

Important constraint: this does not require one file per noun on day one. Some of these can begin in combined files if the ownership is still clear.

## Minimal Data Contracts

The plan should converge toward plain data shapes like these:

```cpp
struct LayerRenderItem {
    std::uint32_t composition_id = 0;
    std::uint32_t layer_id = 0;
    LayerKind kind = LayerKind::Raster;
    FrameTime frame;
    const Layer* layer = nullptr;
};

struct LayerRenderOutput {
    const Framebuffer* framebuffer = nullptr;
    const Texture* texture = nullptr;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    RasterIntRect content_bounds;
    std::uint64_t revision = 0;
};

struct OverlayRenderItem {
    enum class Kind {
        OnionSkinDrawing,
        BrushTipPreview,
        TransformGizmo,
        DebugOverlay,
    };

    Kind kind;
    std::uint32_t composition_id = 0;
    std::uint32_t layer_id = 0;
};
```

These are intent/output contracts. They are not another framework.

## Phase Plan

### Phase 1: Extract `CompositionCompositor`

Goal:

- remove accumulation-target and final-output ownership from `CompositionRenderer`

Why first:

- it is the cleanest split already visible in current code
- it reduces `CompositionRenderer` size without requiring a whole new layer system first

Concrete work:

1. Move composition accumulation ownership out of `composition_renderer.cpp`.
   - `LayerCompositeCursor`
   - ping-pong target selection
   - output-target finalization
2. Keep `LayerCompositePass` as a GPU primitive, not as the owner of stack policy.
3. Let the new compositor own:
   - begin target/background clear
   - composite item into accumulator
   - finalize current output target
   - accumulator scratch reuse
4. If naming helps clarity, rename `LayerCompositePass` toward a narrower compositing/pass name later. Do not block the split on the exact name.

Likely moves:

- `composite_texture()`
- `finalize_output_target()`
- output/scratch framebuffer maps now hanging off `CompositionRenderer`

Exit criteria:

- `CompositionRenderer` no longer directly owns composition accumulation mechanics
- composition traversal asks a compositor to blend outputs instead of hand-managing ping-pong targets

### Phase 2: Split layer source resolution out of `CompositionRenderer`

Goal:

- make "what source does this layer render from?" explicit and separately owned

Concrete work:

1. Extract layer-source resolution into a focused owner.
2. Split raster and composition/precomp source logic.
3. Move these helpers out of `composition_renderer.cpp`:
   - `resolve_layer_render_source`
   - `resolve_workspace_framebuffer_source`
   - `resolve_runtime_framebuffer_source`
4. Keep the first version narrow:
   - raster layers
   - composition layers
   - no speculative future layer taxonomy yet

Important tiled-rendering rule:

- this phase must not merely move tiled code into another helper inside `CompositionRenderer`
- tile assembly becomes its own raster-source owner

Exit criteria:

- composition traversal can ask for a layer source/result without knowing how workspace/runtime/precomp resolution works internally

### Phase 3: Extract `TiledLayerAssembler`

Goal:

- move tile assembly and tile-source cache policy into a raster-layer subsystem

Why separate from Phase 2:

- tiled rendering needs careful ownership; bundling it with every other source path makes the split muddy

Concrete work:

1. Create a focused tiled-assembly owner for raster layers.
2. Move out of `composition_renderer.cpp`:
   - `assemble_tiled_layer_source`
   - `state_for_source_tile`
   - `state_for_source_framebuffer`
   - `ensure_tiled_layer_source_cache`
3. Let the assembler own:
   - tile runtime inspection
   - full-layer source target creation/reuse
   - tile coordinate/revision identity
   - tile-to-full-layer assembly
4. Keep the first contract simple:
   - input: raster runtime + drawing identity + target/cache access
   - output: full layer source framebuffer/result

Careful split rule:

- do not turn each tile into a first-class render-plan node yet
- do not make the compositor understand tiles
- first make tiled rendering produce one coherent raster-layer output

Exit criteria:

- no tiled layer assembly logic remains inside `CompositionRenderer`
- tiled raster work produces a layer-source result, not direct composition output

### Phase 4: Move effects, masks, and onion skin out of layer-source resolution

Goal:

- separate "render this layer" from "modify this layer" and from "insert extra non-layer visuals"

Concrete work:

1. Extract a `LayerPostProcessor` or similarly small owner for:
   - `execute_layer_effect_chain`
   - `apply_mask_hook`
   - `apply_adjustment_hook`
2. Remove onion data from `LayerRenderSourceResult`-style contracts.
   - delete `previous_onion_drawings`
   - delete `next_onion_drawings`
3. Move onion skin into an overlay-planning step.
   - it emits ordered render inserts around the active layer
   - it does not redefine raster-layer source ownership

Important simplification rule:

- one focused overlay-planning file is fine at first
- do not explode this into many overlay classes unless the code actually earns that split

Exit criteria:

- `CompositionRenderer` no longer collects onion drawings during raster source resolution
- layer effects/masks are not hard-wired inside the main composition traversal body

### Phase 5: Introduce explicit layer renderers

Goal:

- make per-layer-kind rendering explicit without building a giant framework

Concrete work:

1. Add real layer rendering owners for the kinds the engine already has to support cleanly:
   - `RasterLayerRenderer`
   - `CompositionLayerRenderer`
2. Each layer renderer should answer one question:
   - given this layer at this frame, what output do I produce?
3. `CompositionRenderer` should shrink into composition-stack orchestration.
4. Rename `CompositionRenderer` to `CompositionRenderEngine` only when the file/class shape actually matches the new responsibility.
5. A registry is optional.
   - if there are still only two concrete kinds, a direct switch is acceptable
   - add a registry only once it removes real branching clutter

Exit criteria:

- raster/composition layer behavior is no longer fused inside one giant composition traversal file
- composition rendering becomes "iterate ordered layer items -> get outputs -> composite outputs"

### Phase 6: Make cache tiers real

Goal:

- preserve and implement the `FrameCacheTier` split in a layer-centric pipeline

Concrete work:

1. Keep the existing tier vocabulary:
   - `LayerSource`
   - `PostEffectLayer`
   - `CompositionPreview`
   - `CompositionExport`
2. Add real key data for lower tiers.
   - layer identity
   - drawing/source identity
   - frame/time
   - target desc / output desc
   - content/effect/mask revisions
   - child composition revision for composition layers
3. Make invalidation tier-aware.
   - source dirty
   - post-effect dirty
   - final composition dirty
4. Keep tiled-runtime internal cache details local to raster/tile owners.
   - `FrameCacheTier::LayerSource` should cache assembled layer outputs or equivalent layer-level results
   - it should not become a dumping ground for tile bookkeeping that belongs inside raster runtime/assembler code
5. `FrameCache::invalidateLayer()` must stop being composition-wide theater.

Naming note:

- `FrameCache` may keep its name or be renamed later
- behavior matters more than name

Exit criteria:

- layer edits do not automatically mean full composition-preview invalidation
- layer-source and post-effect reuse are real behaviors, not reserved enum values

### Phase 7: Add a minimal internal render plan

Goal:

- keep the frame-graph idea, but aim it at explicit layer-centric execution instead of generic infrastructure

What this is:

- a small frame-local IR
- built from ordered layer outputs, post-process steps, overlay inserts, and final presentation intent
- useful for visibility, cache boundaries, and future export reuse

What this is not:

- not a public API
- not a graph DSL
- not a node-class zoo
- not a tile scheduler
- not a second engine architecture

Concrete work:

1. Introduce a tiny `RenderPlan` / `RenderNode` model.
2. Keep node kinds narrow and current-feature-driven, for example:
   - `RenderLayer`
   - `ApplyEffects`
   - `ApplyMask`
   - `CompositeItem`
   - `Present`
   - `Readback`
3. Keep the executor deterministic and boring.
4. Integrate with cache-tier boundaries where it helps clarity.
5. Add text/debug dumps of the plan instead of building tooling theater.

Important tiled-rendering constraint:

- tiled raster assembly stays inside raster/source ownership unless real pressure proves that tile-level planning belongs in the IR
- the first render-plan version should operate on layer outputs, not raw tiles

Exit criteria:

- a frame can be described as explicit operations over explicit resources
- the plan is still small enough that one agent can understand it in one pass

### Phase 8: Shrink `Renderer` into a facade

Goal:

- finish the ownership cleanup by removing rendering-policy bulk from `Renderer`

Important sequencing note:

- do this after the composition/compositor/layer/overlay/cache splits
- shrinking `Renderer` first would mostly move glue around without improving the real boundaries

Concrete work:

1. Keep in `Renderer`:
   - init/shutdown
   - top-level frame entrypoints
   - wiring between project session, composition engine, overlay flow, and presentation
2. Move or collapse out of `Renderer` as earlier phases make possible:
   - frame-loop dirty scheduling if it still stays bulky
   - transform-overlay interaction state
   - transform-bounds cache ownership
   - composition rendering internals
   - overlay-building internals
3. Preserve already-good boundaries like `RendererPresentation` and `ThumbnailRenderer`.
4. Prefer deletion/folding over leaving half-dead helpers behind.

Exit criteria:

- `renderer.h` no longer reads like the inventory of the whole render stack
- `Renderer` wires owners together; it does not implement every rendering policy itself

## Migration Priority

Order matters:

1. extract compositor
2. split layer source resolution
3. extract tiled layer assembler
4. split post-processing and onion/overlay policy
5. introduce explicit layer renderers
6. make cache tiers real
7. add the minimal render plan
8. shrink `Renderer`

Do not pull the render plan ahead of the layer/compositor/source split. That would build graph ceremony over the wrong ownership.

Do not pull `Renderer` surgery ahead of the `CompositionRenderer` split. The bigger immediate leverage is still inside composition rendering.

## File Direction

Likely touched or replaced areas:

- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/rendering/composition/composition_renderer.h`
- `EngineCore/src/rendering/composition/composition_renderer.cpp`
- `EngineCore/include/rendering/composition/frame_cache.h`
- `EngineCore/src/rendering/composition/frame_cache.cpp`
- `EngineCore/include/rendering/composition/layer_composite_pass.h`
- `EngineCore/src/rendering/composition/layer_composite_pass.cpp`
- `EngineCore/include/rendering/presentation/renderer_presentation.h`
- `EngineCore/src/rendering/presentation/renderer_presentation.cpp`
- `EngineCore/include/rendering/presentation/thumbnail_renderer.h`
- `EngineCore/src/rendering/presentation/thumbnail_renderer.cpp`

New files are allowed where they sharpen ownership, but avoid folder/file explosion. A few dense, legible files are preferred over a taxonomy of tiny types.

## Success Criteria

Success means:

- `Renderer` is no longer a god object
- `CompositionRenderer` is no longer a god object
- tiled raster assembly is owned by raster-layer source code, not composition traversal
- onion skin is planned as an external insert, not embedded in raster source resolution
- layer rendering and compositing are separate responsibilities
- cache tiers are real below full-composition preview
- the internal render-plan idea survives, but in a practical layer-centric form
- the resulting code is easier to reason about than the current renderer, not more complicated

Failure means:

- `CompositionRenderer` stays the place that knows source resolution, tiled assembly, effects, onion, recursion, and compositing all at once
- `Renderer` stays the place that also knows everything else
- tiled rendering is "split" only by moving helpers around while composition ownership stays the same
- onion skin remains attached to layer source resolution
- cache tiers remain enum names without behavior
- a generic frame graph appears before the real ownership split exists
