# Native Renderer Refactor Plan

## Purpose

This plan is the renderer ownership plan for `EngineCore`.

It is not a generic render-graph proposal, not an RHI plan, and not a request to
split the renderer into a taxonomy of tiny classes. Its purpose is narrower:

- shrink god-object ownership in `Renderer` and `CompositionRenderer`
- make layer rendering responsibilities explicit
- separate source resolution, post-processing, compositing, overlay insertion, and presentation
- turn cache tiers into real behavior instead of enum names

The goal is simpler ownership and clearer data flow, not more architecture.

## Inputs Used

- current native guidance in `docs/native_core.md`
- current repo structure in `docs/index.md`
- direct inspection of current `EngineCore/` render code, especially:
  - `EngineCore/include/rendering/renderer.h`
  - `EngineCore/src/rendering/renderer.cpp`
  - `EngineCore/include/rendering/composition/composition_renderer.h`
  - `EngineCore/src/rendering/composition/composition_renderer.cpp`
  - `EngineCore/include/rendering/composition/frame_cache.h`
  - `EngineCore/src/rendering/composition/frame_cache.cpp`
  - `EngineCore/include/rendering/presentation/renderer_presentation.h`
  - `EngineCore/include/rendering/presentation/thumbnail_renderer.h`
  - `EngineCore/include/rendering/composition/layer_composite_pass.h`
  - `EngineCore/include/rendering/gl/gl_helpers.h`

## Why This Rewrite Exists

The original plan had the right direction, but it left too much shape up to
interpretation. That allowed transitional implementations that technically
"moved code out" while still preserving the same architectural ambiguity.

The main gaps that needed to be said out loud were:

- scratch reuse is not the same thing as a cache
- recursion depth is not valid cache identity
- raw pointer identity is not the target cache-key architecture
- a resolver must not quietly absorb post-processing or compositing policy
- a compositor must not become the next framebuffer junk drawer
- a layer renderer must not composite directly into the composition accumulator
- an overlay must become explicit render data, not hidden fields on source results
- a render plan must describe operations, not deferred calls back into old owners
- `Renderer` must become a facade, not a service locator or pass-through shell

This rewritten plan makes those constraints explicit.

## Current Code Reality

### 1. `Renderer` still owns too much

`Renderer` still coordinates or owns:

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

That is too many unrelated responsibilities for one owner.

### 2. `CompositionRenderer` still owns too much

`CompositionRenderer` is still the place where many unrelated decisions gather:

- layer source resolution
- workspace/runtime framebuffer choice
- tiled raster assembly
- onion data collection and insertion
- effect-chain execution
- mask/adjustment hooks
- recursive child-composition rendering
- scratch/output target management
- final compositing

That is exactly the ownership shape this refactor must undo.

### 3. Tiled raster assembly is particularly muddy

Tiled assembly currently tends to mix:

- raster-runtime inspection
- layer-source identity
- temporary target reuse
- assembled output reuse
- composition recursion depth

Those are related, but they are not the same concern.

### 4. Cache tier names exist, but tier behavior is still weak

`FrameCacheTier` already names:

- `LayerSource`
- `PostEffectLayer`
- `CompositionPreview`
- `CompositionExport`

But the implementation is still mostly composition-preview-centric, and
layer-level reuse/invalidation is not yet first-class.

## Non-Negotiable Vocabulary

These terms are strict in this plan.

### Scratch

A scratch target is temporary reusable storage.

- it may own a `Framebuffer`
- it may be reused across calls or recursion depth
- it is not addressed by a stable typed cache key
- reusing it is not a cache hit

### Cache Entry

A cache entry is reusable render output addressed by explicit identity.

- it has a typed key
- it represents meaningful reuse across calls/frames/owners
- it is not merely "the framebuffer we happened to reuse this time"

### Resolver

A resolver answers:

- what source/result a layer has
- what runtime state or child composition that source comes from
- what target is needed to construct that source, if construction is part of source ownership

A resolver does not own:

- effect policy
- onion-overlay policy
- final composition compositing policy

### Layer Renderer

A layer renderer produces one layer output.

It may:

- call resolvers
- call post-processors
- allocate/use layer-local scratch as needed

It does not:

- choose stack order
- composite directly into the composition accumulator
- silently absorb overlay policy

### Compositor

A compositor owns ordered accumulation of already-produced outputs.

It does not own:

- layer-source caches
- child-composition render targets
- layer-effect scratch
- tiled assembly policy

## Hard Rules

1. Do not reopen descriptor normalization or GL-state centralization as headline work.
2. Do not keep growing `Renderer` or `CompositionRenderer` while this plan is in flight.
3. Layer rendering, post-processing, compositing, overlay planning, and presentation must stay separate responsibilities.
4. Tiled raster assembly must become a raster-layer subsystem, not more `CompositionRenderer` glue.
5. Onion skin must leave layer-source ownership and become an external insert.
6. Keep the frame-cache tier split in the plan and make it real later.
7. Keep the render-plan idea only as a small internal IR.
8. Simpler beats more architectural. Prefer dense clear files over wrapper trees.
9. Do not invent a fake render device, generic framework, or manager tree to justify the split.
10. Do not call depth-local scratch reuse a cache.
11. Cache identity must be explicit typed data.
12. Raw owner pointers may be temporary migration guards; they are not the final cache-key model.
13. A phase is not done if it only renames the blob while preserving the same hidden ownership.

## Explicit Non-Goals

- no full RHI
- no public render-graph DSL
- no virtual-class-per-node framework
- no service/factory/manager hierarchy that mostly forwards calls
- no tile-level graph system in the first pass
- no attempt to solve every hypothetical future layer kind before raster and composition layers are clean

## Target Mental Model

Use this rule:

```text
Layer renderer produces pixels.
Post processor modifies pixels.
Compositor blends pixels.
Overlay planner inserts non-layer pixels.
Presentation maps final pixels to viewport/output.
GL helpers bind/draw/clear; they do not define render architecture.
```

## Target Ownership

The code should converge toward owners with responsibilities like these:

```text
Renderer
  high-level facade only
  owns frame entrypoints and subsystem wiring

CompositionRenderEngine
  renders one composition at one frame
  orchestrates ordered layer work
  does not own tiled assembly internals
  does not own onion policy
  does not own presentation

CompositionCompositor
  owns accumulation targets and ordered stack compositing

RasterLayerSourceResolver
CompositionLayerSourceResolver
  resolve layer source inputs/results

TiledLayerAssembler
  builds one assembled raster-layer source from tiles/runtime state

LayerPostProcessor
  effects
  masks
  adjustment hooks

RasterLayerRenderer
CompositionLayerRenderer
  render one layer kind into one layer output

OverlayPlanner
  onion skin
  brush preview
  transform/debug overlay inserts

RendererPresentation
  viewport/output/readback mapping
```

This does not require one file per owner immediately. Combined files are acceptable
only while ownership is still obvious and local.

## File Placement Rules

File placement must follow ownership, not extraction history.

When code is split out during later phases, do not leave new owners in the old
directory just because that made the first patch smaller.

Required placement guidance:

- raster-layer source owners, tiled assembly owners, and raster-specific layer
  renderers belong under `rendering/raster/`
- composition-layer source owners, composition stack orchestration, and
  composition compositing owners belong under `rendering/composition/`
- overlay planners and overlay-only rendering owners belong under
  `rendering/overlays/`
- presentation/output/readback owners belong under `rendering/presentation/`
- generic GPU primitives or low-level reusable GL helpers belong under
  `rendering/passes/` or `rendering/gl/` only when they are truly cross-subsystem
  primitives rather than hidden owners of raster/composition policy

Practical rules for future phases:

- if a new split owner is clearly raster-specific, create or move it into
  `rendering/raster/` in the same phase unless there is a concrete temporary
  blocker
- if a temporary blocker forces a wrong-location landing spot, that file move
  must be treated as follow-up required work, not optional cleanup
- do not add more raster-specific files to `rendering/composition/` or more
  composition-specific files to `rendering/raster/` once the ownership split is
  understood
- when moving an old file would make ownership materially clearer, prefer moving
  it over preserving a misleading path for inertia alone
- directory churn for its own sake is not the goal; misleading subsystem
  placement is still a correctness problem in this refactor

## Minimal Data Contracts

These are intent-level shapes, not a framework mandate.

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

For tiled raster assembly, the intended distinction is:

```cpp
struct TiledLayerAssemblySlot {
    Framebuffer target;
    // temporary reuse stamp only
};

struct TiledLayerSourceKey {
    std::uint32_t layer_id = 0;
    DrawingId drawing_id = kInvalidDrawingId;
    std::int64_t frame_index = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint64_t layer_revision = 0;
    std::uint64_t tile_layout_hash = 0;
    std::uint64_t tile_revision = 0;
};

struct TiledLayerSourceEntry {
    TiledLayerSourceKey key;
    Framebuffer assembled_target;
};
```

The exact fields may differ, but the concepts must not collapse back together.

## Phase Plan

Each phase below includes:

- what it must do
- what it must not do
- what shape is expected afterward
- how to re-check it

### Phase 1: Extract `CompositionCompositor`

Goal:

- remove accumulation-target and final-output ownership from `CompositionRenderer`

In scope:

1. Move composition accumulation ownership out of `composition_renderer.cpp`.
   - `LayerCompositeCursor`
   - ping-pong target selection
   - output-target finalization
2. Keep `LayerCompositePass` as a GPU primitive, not the owner of stack policy.
3. Let the compositor own:
   - begin target/background clear
   - composite item into accumulator
   - finalize current output target
   - accumulator scratch reuse

Must not happen:

- `CompositionCompositor` must not absorb layer-source caches
- it must not own child-composition render targets
- it must not own effect scratch or post-process scratch just because those also use framebuffers
- it must not become the next generic framebuffer owner

Expected shape afterward:

- `CompositionRenderer` or `CompositionRenderEngine` asks a compositor to accumulate ordered outputs
- compositor code is about stack compositing only

Exit criteria:

- `CompositionRenderer` no longer hand-manages accumulation ping-pong mechanics
- compositor methods describe composition accumulation, not arbitrary target ownership

Re-check questions:

- Does the compositor own only composition accumulation targets?
- Did any unrelated scratch/cache/child-output owner get moved there by convenience?
- Does the compositor know anything about raster runtime, onion policy, or effect chains? If yes, phase failed.

### Phase 2: Split layer source resolution out of `CompositionRenderer`

Goal:

- make "what source does this layer render from?" explicit and separately owned

In scope:

1. Extract layer-source resolution into focused owners.
2. Split raster source logic and composition/precomp source logic.
3. Move these helpers out of `composition_renderer.cpp`:
   - `resolve_layer_render_source`
   - `resolve_workspace_framebuffer_source`
   - `resolve_runtime_framebuffer_source`
4. Keep the first version narrow:
   - raster layers
   - composition layers
   - no speculative future taxonomy

Must not happen:

- a resolver must not absorb effect execution
- a resolver must not absorb onion-overlay policy
- a resolver must not absorb final composition compositing
- "split" must not mean moving helpers into another file while `CompositionRenderer` still dictates all details of source construction

Expected shape afterward:

- composition traversal can ask a resolver for a source/result without knowing workspace/runtime/precomp details
- raster source resolution and composition source resolution have different owners

Exit criteria:

- `CompositionRenderer` no longer directly owns source-resolution internals
- source-construction ownership is explicit and local to the relevant resolver/subsystem

Re-check questions:

- Does the resolver only answer source/result questions?
- Did it quietly become a post-processor or compositor?
- Are current-layer source lookup and child-composition source lookup genuinely outside `CompositionRenderer`?

### Phase 3: Extract `TiledLayerAssembler`

Goal:

- move tile assembly and tile-source cache policy into a raster-layer subsystem

Why separate from Phase 2:

- tiled rendering has a sharper ownership problem than ordinary source lookup
- bundling it with all other source paths makes the split muddy

In scope:

1. Create a focused tiled-assembly owner for raster layers.
2. Move out of composition traversal:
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

Must not happen:

- depth-local scratch must not be named or treated as a real cache entry
- recursion depth must not become layer-source cache identity
- raw pointer identity must not be presented as the final cache-key model
- a struct shaped like `Framebuffer + layer_id + drawing_id + runtime_identity + revision + tile_count + tile_coord_hash + valid`
  must not survive as the Phase 3 end state under the same or a different name
- compositor must not learn about tiles
- tile assembly must not become a mini frame graph

Expected shape afterward:

- tiled assembly is its own raster-source owner
- scratch reuse and real cache identity are separate concepts
- if assembly reuse exists, it is a clearly named scratch/assembly slot
- if reusable cached results exist, they are addressed by a typed key rather than ad hoc validity fields

Exit criteria:

- no tiled layer assembly logic remains in `CompositionRenderer`
- tiled raster work produces one coherent layer-source result
- temporary assembly slots and reusable cache entries are named and treated differently
- no surviving tiled-source owner mixes owned output, pseudo-key fields, and validity flags into one ambiguous struct

Re-check questions:

- Is there still a struct that mixes framebuffer ownership, ad hoc cache fields, and recursion depth identity?
- Is a scratch target being reported as a cache hit?
- Can another engineer tell the difference between "assembly slot" and "cache entry" from names alone?

### Phase 4: Move effects, masks, and onion skin out of layer-source resolution

Goal:

- separate "render this layer" from "modify this layer" and from "insert extra non-layer visuals"

In scope:

1. Extract a `LayerPostProcessor` or similarly small owner for:
   - `execute_layer_effect_chain`
   - `apply_mask_hook`
   - `apply_adjustment_hook`
2. Remove onion data from source-result contracts.
   - delete `previous_onion_drawings`
   - delete `next_onion_drawings`
3. Move onion skin into an overlay-planning step.
   - it emits ordered inserts around the active layer
   - it does not redefine raster-layer source ownership

Must not happen:

- overlays must not remain hidden as ad hoc fields on layer-source result structs
- onion skin must not keep masquerading as part of the raster layer's fundamental source
- post-processing must not stay hard-wired inside main composition traversal

Expected shape afterward:

- source results describe source outputs
- post-processing describes source modifications
- overlays are explicit render inserts

Exit criteria:

- onion data is no longer attached to raster source results
- effect/mask/adjustment policy is no longer embedded in the main traversal body

Re-check questions:

- Can traversal see "this is an overlay item" explicitly?
- Does a source-result struct still carry overlay-only data?
- Are effects still being executed as anonymous inline traversal logic?

### Phase 5: Introduce explicit layer renderers

Goal:

- make per-layer-kind rendering explicit without building a giant framework

In scope:

1. Add real layer rendering owners for the supported kinds:
   - `RasterLayerRenderer`
   - `CompositionLayerRenderer`
2. Each layer renderer answers one question:
   - given this layer at this frame, what output do I produce?
3. `CompositionRenderer` shrinks into composition-stack orchestration.
4. Rename `CompositionRenderer` to `CompositionRenderEngine` only when that shape is real.
5. A registry is optional.
   - direct switch is acceptable if only two concrete kinds remain

Must not happen:

- a layer renderer must not composite directly into the composition accumulator
- stack order must not be hidden inside per-layer render methods
- a registry must not be introduced just to look architectural

Expected shape afterward:

- layer renderers produce `LayerRenderOutput`-style results
- composition traversal becomes "iterate ordered layer items -> get outputs -> composite outputs"

Exit criteria:

- raster and composition layer behavior are no longer fused inside one giant composition traversal file
- compositing remains a separate owner

Re-check questions:

- Does a layer renderer return an output, or does it secretly paint into the composition stack?
- Did the code really become more explicit, or just split into files that still cross-own everything?

### Phase 6: Make cache tiers real

Goal:

- preserve and implement the `FrameCacheTier` split in a layer-centric pipeline

In scope:

1. Keep the tier vocabulary:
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
4. Keep tiled-runtime internal bookkeeping local to raster/tile owners.
5. Make `FrameCache::invalidateLayer()` stop behaving like composition-wide theater.

Must not happen:

- scratch-target reuse must not be mistaken for a cache hit
- `FrameCacheTier::LayerSource` must not become a dumping ground for tile-local bookkeeping
- depth slot, `bool valid`, or pointer identity must not be presented as final cache architecture

Expected shape afterward:

- lower-tier cache entries are addressable by typed keys
- invalidation is tier-aware and meaningful

Exit criteria:

- layer edits do not automatically imply full composition-preview invalidation
- layer-source and post-effect reuse are real observable behaviors

Re-check questions:

- Can a cache entry be described as a typed key plus a reusable result?
- Are scratch pools and cache entries still conceptually separate?
- Does invalidation stop at the lowest correct tier?

### Phase 7: Add a minimal internal render plan

Goal:

- keep the frame-graph idea, but aim it at explicit layer-centric execution instead of generic infrastructure

What this is:

- a small frame-local IR
- built from ordered layer outputs, post-process steps, and overlay inserts
- useful for visibility, cache boundaries, and future export reuse

What this is not:

- not a public API
- not a graph DSL
- not a node-class zoo
- not a tile scheduler
- not a second renderer architecture living beside the real one

In scope:

1. Introduce a tiny `RenderPlan` / `RenderNode` model.
2. Keep node kinds narrow and current-feature-driven, for example:
   - `RenderLayer`
   - `ApplyEffects`
   - `ApplyMask`
   - `CompositeItem`
   - (presentation/readback intent can exist temporarily during transition, then moves to renderer outer plan in phase 9)
3. Keep the executor deterministic and boring.
4. Integrate with cache boundaries where that adds clarity.
5. Add text/debug dumps of the plan instead of building tooling theater.

Must not happen:

- node meaning must not be "call back into the old owner and let it do whatever it wants"
- the plan must not collapse into a list of lambdas or opaque deferred methods
- tile-level nodes must not appear unless real pressure proves they are necessary

Expected shape afterward:

- a frame can be described as explicit operations over explicit resources

Exit criteria:

- plan nodes mean concrete operations
- the IR is still small enough that one engineer can understand it in one pass

Re-check questions:

- Does the plan actually describe work, or does it only wrap existing calls in indirection?
- Can you inspect a node and know what resource and operation it represents?

### Phase 8: Make layer-step truth authoritative

Goal:

- remove plan-vs-execution drift by deriving plan nodes from real layer-render execution steps

In scope:

1. Replace predictive plan building with typed step results emitted by real renderers.
   - add `LayerStepResult` (or equivalent) records for concrete stage outputs
   - build `RenderPlan` from emitted steps, not from a separate prediction path
2. Make post-processing stages first-class.
   - split `LayerPostProcessor` into explicit stage operations with explicit intermediate outputs
   - represent mask/effect/adjustment stages as concrete step boundaries
3. Remove callback-style child composition rendering.
   - replace `std::function` child callbacks with typed child render requests + dedicated executor interface
4. Consolidate traversal/execution state into a named execution context.
   - introduce `RenderPlanExecutionContext` for compositor session, per-layer outputs, step cursors, and cache handles

Must not happen:

- no second "predicted plan" codepath in parallel with execution-derived plan nodes
- no stage boundaries represented only by booleans on final layer output structs
- no callback/lambda child render flow that hides execution ownership
- no god-method local-state sprawl as a replacement for real context ownership

Expected shape afterward:

- one source of truth: executed layer steps
- plan nodes are a reflection of actual work and resources
- mask/effect stages are explicit operations, not annotations

Exit criteria:

- `RenderPlan` nodes are produced from typed step outputs returned by renderers
- `ApplyMask`/`ApplyEffects` nodes correspond to real stage outputs
- `CompositionLayerRenderer` no longer requires callback-style child execution
- composition traversal/execution state is organized under a dedicated context owner

Re-check questions:

- Can plan generation diverge from actual executed layer stages?
- Can each stage node point to an explicit input/output resource?
- Is child composition rendering ownership explicit from type contracts?
- Did traversal state become clearer, or just renamed into similar sprawl?

### Phase 9: Move presentation intent to renderer-level outer plan

Goal:

- keep composition planning composition-centric and move final present/overlay/readback intent to the renderer frame level

In scope:

1. End composition plan at composition output readiness.
   - remove composition-level `Present` / `Readback` intent from `CompositionRenderer` plan
2. Add a tiny renderer-level outer frame plan.
   - node kinds can stay minimal, for example:
     - `PresentComposition`
     - `RenderOverlay`
     - `ReadbackOutput`
3. Execute the outer plan deterministically in `Renderer`.
4. Keep this plan private/internal and practical, same constraints as phase 7.

Must not happen:

- presentation intent must not be split ambiguously between composition and renderer plans
- outer plan must not become a second generic frame graph framework
- overlay and readback ordering must not become implicit side-effects

Expected shape afterward:

- composition planning describes composition work
- renderer outer plan describes presentation pipeline work

Exit criteria:

- composition plan no longer owns `Present`/`Readback` policy
- renderer-level frame pipeline is explicit and inspectable
- overlay/present/readback order is represented by concrete outer-plan nodes

Re-check questions:

- Is there exactly one owner for final present/readback ordering?
- Can frame-final operations be inspected without reading interleaved ad hoc code paths?
- Did this reduce ownership confusion, or just rename it?

### Phase 9.5: Pay down renderer coupling debt before facade shrink

Goal:

- remove known ownership/coupling debt that blocks a real `Renderer` facade

In scope:

1. Move transform-overlay interaction/state/math out of `Renderer`.
   - drag state and interaction flow
   - transform bounds lookup/cache for overlay bounds policy
   - snap/handle geometry policy
2. Remove `RendererBrushInput` friend-style reach into `Renderer`.
   - replace direct member access with narrow typed dependencies
   - keep brush-input routing focused on input + paint session flow
3. Move composition/layer invalidation graph traversal out of `Renderer`.
   - `invalidateCompositionAndParents`
   - `invalidateLayerAndParents`
   - keep the owner close to frame-cache/composition dependency policy
4. Keep renderer outer-frame plan as the single frame-final pipeline owner.
   - `PresentComposition`
   - `RenderOverlay`
   - `ReadbackOutput`

Must not happen:

- no extraction that only moves methods while preserving hidden cross-owner field access
- no new service/manager bus just to route three calls
- no overlay owner that quietly reabsorbs presentation/readback policy
- no reintroduction of friend-style renderer internals access by other helpers

Expected shape afterward:

- transform overlay has a focused owner under `rendering/overlays/`
- brush input depends on explicit interfaces/contexts instead of renderer internals
- cache invalidation graph policy is owned by cache/composition-facing code
- `Renderer` retains orchestration, not interaction-policy bulk

Exit criteria:

- `Renderer` no longer owns transform-overlay drag/cache/geometry policy
- `RendererBrushInput` no longer requires friend access to renderer internals
- parent invalidation traversal is no longer implemented in `Renderer`
- frame-final present/overlay/readback ownership is still explicit in renderer outer plan

Re-check questions:

- Can overlay behavior evolve without editing `Renderer` monolith methods?
- Can brush input be reasoned about from its own dependencies without peeking at renderer fields?
- Does invalidation policy live with cache/composition ownership rather than renderer convenience?
- Did coupling actually decrease, or were private calls replaced by thin pass-through wrappers?

### Phase 10: Shrink `Renderer` into a facade (after 9.5 debt payoff)

Goal:

- finish ownership cleanup by reducing `Renderer` to frame entrypoints + subsystem wiring

Important sequencing note:

- do this after composition/compositor/layer/overlay/cache splits, outer-plan ownership cleanup, and phase 9.5 coupling payoff
- shrinking `Renderer` first mostly moves glue around without fixing the real boundaries

In scope:

1. Keep in `Renderer`:
   - init/shutdown
   - top-level frame entrypoints
   - wiring between project session, composition engine, outer frame plan, and presentation
2. Collapse residual renderer policy not already moved in phase 9.5.
   - any remaining frame policy that is not top-level orchestration
   - remaining helper clusters that still hide subsystem ownership
3. Preserve already-good boundaries like `RendererPresentation` and `ThumbnailRenderer`.
4. Prefer deletion/folding over leaving half-dead forwarding helpers behind.

Must not happen:

- `Renderer` must not become a service locator
- `Renderer` must not become a pass-through wrapper for every subsystem call
- method count reduction without ownership reduction does not count as success

Expected shape afterward:

- `Renderer` is a small facade with coarse entrypoints and subsystem wiring

Exit criteria:

- `renderer.h` no longer reads like the inventory of the whole render stack
- `Renderer` methods are mostly coarse entrypoints/wiring, not subsystem policy bodies

Re-check questions:

- Does `Renderer` still own policy, or mostly wiring?
- Are there pass-through methods that should disappear?
- Did the god object actually shrink, or only get cosmetically renamed?

## Migration Priority

Order matters:

1. extract compositor
2. split layer source resolution
3. extract tiled layer assembler
4. split post-processing and onion/overlay policy
5. introduce explicit layer renderers
6. make cache tiers real
7. add the minimal render plan
8. make layer-step truth authoritative
9. move presentation intent to renderer-level outer plan
10. pay down renderer coupling debt (phase 9.5)
11. shrink `Renderer`

Do not pull the render plan ahead of the ownership split. That would add graph ceremony over the wrong architecture.

Do not pull `Renderer` surgery ahead of the `CompositionRenderer` split and outer-plan ownership cleanup. The biggest leverage is still inside composition rendering and layer-step ownership.

## File Direction

Likely touched or replaced areas:

- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/rendering/renderer_brush_input.h`
- `EngineCore/src/rendering/renderer_brush_input.cpp`
- `EngineCore/include/rendering/overlays/viewport_overlay.h`
- `EngineCore/src/rendering/overlays/viewport_overlay.cpp`
- `EngineCore/include/rendering/composition/composition_renderer.h`
- `EngineCore/src/rendering/composition/composition_renderer.cpp`
- `EngineCore/include/rendering/composition/render_plan.h`
- `EngineCore/src/rendering/composition/render_plan.cpp`
- `EngineCore/include/rendering/composition/layer_post_processor.h`
- `EngineCore/src/rendering/composition/layer_post_processor.cpp`
- `EngineCore/include/rendering/composition/composition_layer_renderer.h`
- `EngineCore/src/rendering/composition/composition_layer_renderer.cpp`
- `EngineCore/include/rendering/raster/raster_layer_renderer.h`
- `EngineCore/src/rendering/raster/raster_layer_renderer.cpp`
- `EngineCore/include/rendering/composition/frame_cache.h`
- `EngineCore/src/rendering/composition/frame_cache.cpp`
- `EngineCore/include/rendering/composition/layer_composite_pass.h`
- `EngineCore/src/rendering/composition/layer_composite_pass.cpp`
- `EngineCore/include/rendering/presentation/renderer_presentation.h`
- `EngineCore/src/rendering/presentation/renderer_presentation.cpp`
- `EngineCore/include/rendering/presentation/thumbnail_renderer.h`
- `EngineCore/src/rendering/presentation/thumbnail_renderer.cpp`

New ownership files expected during phase 9.5 are allowed and encouraged when they
clarify boundaries, for example:

- `EngineCore/include/rendering/overlays/transform_overlay_controller.h`
- `EngineCore/src/rendering/overlays/transform_overlay_controller.cpp`
- `EngineCore/include/rendering/composition/frame_cache_invalidator.h`
- `EngineCore/src/rendering/composition/frame_cache_invalidator.cpp`

New files are allowed where they sharpen ownership, but avoid file taxonomy for its
own sake. Prefer a few dense legible files over architectural confetti.

## Success Criteria

Success means:

- `Renderer` is no longer a god object
- `CompositionRenderer` or its replacement is no longer a god object
- tiled raster assembly is owned by raster-layer code, not composition traversal
- scratch reuse and cache identity are clearly separated
- onion skin is planned as an explicit external insert
- layer rendering and compositing are separate responsibilities
- cache tiers are real below full-composition preview
- any internal render plan stays practical and explicit
- composition plan nodes come from executed typed layer steps
- mask/effect stages are explicit first-class operations with explicit intermediate outputs
- child composition rendering ownership is explicit (no callback-style hidden control flow)
- presentation/overlay/readback intent is explicit at renderer outer-plan level
- transform-overlay interaction/state/math ownership no longer lives in `Renderer`
- brush-input routing no longer relies on friend-style renderer internals reach
- composition/layer parent invalidation traversal is no longer owned by `Renderer`
- the resulting code is easier to reason about than the current renderer

Failure means:

- ownership only moved names, not responsibilities
- a compositor became a generic framebuffer owner
- a resolver became a hidden post-processor/compositor
- tiled rendering is "split" only by moving helpers while preserving the same ad hoc cache shape
- onion skin remains attached to source results
- layer renderers still composite directly into the stack
- cache tiers remain enum names without meaningful behavior
- a generic frame graph appears before the ownership split is actually done
- plan construction drifts from real execution because prediction and execution paths diverge
- mask/effect stage nodes remain inferred annotations instead of explicit stage outputs
- child composition rendering still relies on opaque callback flow
- presentation intent remains split ambiguously between composition and renderer owners
- transform overlay debt remains inside `Renderer` under renamed methods
- brush input still reaches renderer internals through friend access or equivalent hidden coupling
- parent invalidation traversal remains renderer-owned convenience logic
