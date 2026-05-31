# Native Renderer Refactor Plan

## Purpose

This plan turns the current renderer direction into a concrete repo-level refactor sequence for `EngineCore/`.

Target shape:

- Layer-centered renderer.
- Explicit GPU resource descriptors and recreate contracts.
- Minimal internal render graph / render plan IR.
- Small GPU operations instead of fat pass/controller classes.
- No compatibility shims kept alive just to protect temporary legacy call sites.
- No full generic frame graph yet.

This plan is intentionally bold. Some phases may break intermediate code while the new ownership model is being established. That is acceptable. Do not preserve legacy APIs or state paths just because a future phase will replace them anyway.

Low-ceremony rule:

- prefer a few dense practical files over taxonomy sprawl
- do not split code into tiny type-per-file hierarchies just to look architectural
- if one header/cpp pair can hold a focused subsystem clearly, keep it that way
- only split files when responsibility is actually different or file size becomes a real maintenance problem

## Inputs Used

- User-provided design direction from attached notes.
- Repo shape from [docs/index.md](/D:/source/animation_app/docs/index.md).
- Native guidance from [docs/native_core.md](/D:/source/animation_app/docs/native_core.md).
- Local code inspection across `EngineCore/include/rendering`, `EngineCore/src/rendering`, and `EngineCore/include/project`.
- Explorer findings on GL/resource ownership and composition/runtime/cache flow.

## Current Engine Facts

### 1. GL ownership already exists, but authority is fragmented

Existing wrappers:

- `Texture`, `Framebuffer`, `Shader`, `Mesh`, `UniformBuffer<T>`, `FullscreenTriangle`.
- Descriptors exist only in thin form: `TextureDesc`, `FramebufferDesc`.

Current problems:

- Direct `gl*` calls remain spread through passes and runtime code, not just `rendering/gl/`.
- `gl_pass` is only a small state helper, not a real state authority.
- Readback, blits, uniform setup, and scissor/blend control still happen in many non-backend files.
- Some wrappers recreate from descriptors; others still depend on live GPU state or ad hoc CPU backup.
- Descriptor vocabulary is already visible outside `rendering/gl/`. That is acceptable for resource creation and pooling, but not as an excuse for passes to keep owning allocation policy.

Concrete pressure points:

- [EngineCore/src/rendering/layer_composite_pass.cpp](/D:/source/animation_app/EngineCore/src/rendering/layer_composite_pass.cpp:188)
- [EngineCore/src/rendering/effect_pass.cpp](/D:/source/animation_app/EngineCore/src/rendering/effect_pass.cpp:40)
- [EngineCore/src/rendering/present_pass.cpp](/D:/source/animation_app/EngineCore/src/rendering/present_pass.cpp:70)
- [EngineCore/src/rendering/raster_paint_pass.cpp](/D:/source/animation_app/EngineCore/src/rendering/raster_paint_pass.cpp:256)
- [EngineCore/src/rendering/paint_layer_runtime.cpp](/D:/source/animation_app/EngineCore/src/rendering/paint_layer_runtime.cpp:1751)
- [EngineCore/src/rendering/renderer_presentation.cpp](/D:/source/animation_app/EngineCore/src/rendering/renderer_presentation.cpp:120)

Current `rendering/gl/` leakage inventory:

- `FramebufferDesc` is used directly in composition/output allocation, render-target helpers, alpha-bounds reduction, and tests.
- `TextureDesc` is still created by brush runtime and paint runtime when decoding animated brush tips and outline arrays.
- `gl_pass` is imported by `RasterPaintPass`, `LayerCompositePass`, `EffectPass`, `PresentPass`, `BrushTipPreviewPass`, `CompositionRenderer`, `ThumbnailRenderer`, `AlphaBoundsGpuReducer`, and `PaintLayerRuntime`.
- `FullscreenTriangle` is owned independently by several pass-like classes: `LayerCompositePass`, `EffectPass`, `PresentPass`, `BrushTipPreviewPass`, `ThumbnailRenderer`, `AlphaBoundsGpuReducer`, and `RasterPaintPass`.
- `Framebuffer` is included by many render owners because it is both the resource wrapper and the de facto render-target handle.

Implication:

- descriptor structs may remain public value types, but render passes should receive already-owned targets or pooled target handles, not construct targets directly
- `gl_pass` and `FullscreenTriangle` should be absorbed by the backend state/draw authority in Phase 2, not folded into random pass classes
- target allocation sites that currently touch `FramebufferDesc` belong in Phase 3 target-pool migration, not in pass APIs

### 2. Composition rendering is still immediate and composition-driven

`Renderer` calls `CompositionRenderer`, which walks `composition.layers`, resolves raster exposure/runtime, recurses for composition layers, runs effects, then composites into scratch/output FBOs.

Concrete flow:

- [EngineCore/src/rendering/renderer.cpp](/D:/source/animation_app/EngineCore/src/rendering/renderer.cpp:308)
- [EngineCore/src/rendering/composition_renderer.cpp](/D:/source/animation_app/EngineCore/src/rendering/composition_renderer.cpp:1069)

Current shape already hints at future seams:

- per-layer source resolve
- effect-chain execution seam
- recursive composition-layer render
- tiled raster source assembly cache

But ownership still lives in one large traversal body instead of explicit layer render contracts.

### 3. Cache/runtime model is useful but too coarse at the top

Good raw material already present:

- `Layer` and `Composition` revision fields.
- `RasterLayerRuntimeTable` keyed by `(composition, layer, drawing)` with dedupe by `drawing_id`.
- `TiledRasterRuntime` as canonical sparse payload storage.
- `PaintLayerRuntime` as bounded edit workspace.
- `FrameCache` vocabulary already reserves `LayerSource` and `PostEffectLayer` tiers.

Current failure mode:

- top-level frame cache is still composition-preview only
- `FrameCache::invalidateLayer()` invalidates the whole composition
- live painting bypasses composition cache entirely
- runtime dirtiness is not first-class in cache keys

Concrete references:

- [EngineCore/include/rendering/frame_cache.h](/D:/source/animation_app/EngineCore/include/rendering/frame_cache.h:10)
- [EngineCore/src/rendering/frame_cache.cpp](/D:/source/animation_app/EngineCore/src/rendering/frame_cache.cpp:179)
- [EngineCore/src/rendering/composition_renderer.cpp](/D:/source/animation_app/EngineCore/src/rendering/composition_renderer.cpp:931)
- [EngineCore/src/rendering/composition_renderer.cpp](/D:/source/animation_app/EngineCore/src/rendering/composition_renderer.cpp:558)

### 4. Pass topology is broad and overlapping

Current major owners:

- `CompositionRenderer`
- `LayerCompositePass`
- `EffectPass`
- `PresentPass`
- `RendererPresentation`
- `BrushTipPreviewPass`
- `ViewportOverlay`
- `ThumbnailRenderer`
- `AlphaBoundsGpuReducer`

Important current overlaps:

- onion skin is not its own pass; orchestration lives in `CompositionRenderer` while onion-specific entrypoints live in `LayerCompositePass`
- tiled raster assembly logic is duplicated in spirit between `CompositionRenderer` and `ThumbnailRenderer`
- readback logic is duplicated between `RendererPresentation` and `ThumbnailRenderer`
- `BrushTipPreviewPass` mixes overlay draw with underlay snapshot ownership
- `CompositionRenderer` still performs low-level blit/final target logic in addition to orchestration

Concrete references:

- [EngineCore/src/rendering/composition_renderer.cpp](/D:/source/animation_app/EngineCore/src/rendering/composition_renderer.cpp:1395)
- [EngineCore/src/rendering/layer_composite_pass.cpp](/D:/source/animation_app/EngineCore/src/rendering/layer_composite_pass.cpp:358)
- [EngineCore/src/rendering/thumbnail_renderer.cpp](/D:/source/animation_app/EngineCore/src/rendering/thumbnail_renderer.cpp:88)
- [EngineCore/src/rendering/renderer_presentation.cpp](/D:/source/animation_app/EngineCore/src/rendering/renderer_presentation.cpp:108)
- [EngineCore/src/rendering/brush_tip_preview_pass.cpp](/D:/source/animation_app/EngineCore/src/rendering/brush_tip_preview_pass.cpp:140)

Implication:

- this refactor must not just “clean up GL wrappers”
- it must also separate orchestration, source assembly, GPU operations, and readback/presentation ownership in a strict order

## Refactor Rules

### Hard rules

1. New GL state authority lives in one backend layer. New code must not add fresh direct `gl*` calls in pass/composition logic.
2. Resources must be describable and recreatable from CPU state. If a wrapper cannot answer that, it is incomplete.
3. Resource descriptors come before layer/pass refactors.
4. Render target pooling comes before layer render contracts.
5. Layer traversal stays in `CompositionRenderer` until layer contracts exist.
6. Do not build a generic frame graph in this refactor.
7. Do not keep dual legacy/new paths longer than one migration phase.
8. If a phase needs a breaking rename or temporary compile break to eliminate old assumptions, do it.
9. The render graph in this plan is internal IR only, not a public framework.
10. File count is not a success metric. Low ceremony beats taxonomy.

### Explicit non-goals

- No full RHI abstraction.
- No Vulkan-style pipeline object system.
- No generic dependency graph DSL or builder-heavy graph authoring API.
- No compatibility adapter that forwards old pass APIs to new resource/state APIs for multiple phases.
- No attempt to solve every future layer type before raster/composition layers are clean.
- No folder explosion like separate files for every tiny layer/resource/pass noun unless responsibility is genuinely distinct.

## Target Architecture

### Stable ownership

- `Renderer`
  - frame entrypoint
  - viewport/presentation orchestration
  - dirty scheduling
- `CompositionRenderer`
  - composition traversal
  - layer ordering
  - render-plan assembly for current composition frame
- `RenderPlan`
  - minimal internal IR
  - named resource reads/writes
  - topological pass order for one frame intent
  - no public DSL, no backend abstraction theater
- `LayerRenderSystem`
  - dispatch by real layer kind
  - raster first
  - composition/precomp second
- GPU operation units
  - clear
  - source resolve/copy
  - effect
  - blend/composite
  - onion skin
  - present
  - readback
- backend GL device/state layer
  - framebuffer binding
  - viewport/scissor
  - blend/depth/cull/color-mask
  - texture binding
  - draw calls
  - debug labels/groups
- resource pools/caches
  - transient render targets
  - persistent layer-source surfaces
  - post-effect surfaces

### Minimal future data contracts

Not first-phase code, but the refactor should converge toward contracts like:

```cpp
struct GpuTextureDesc;
struct RenderTargetDesc;
struct BufferDesc;
struct SamplerDesc;

struct LayerRenderRequirements;
struct LayerRenderInputs;
struct LayerRenderResult;

class ILayerRenderer;
class RenderTargetPool;
class GlRenderDevice;

struct RenderResourceDesc;
struct RenderResourceRef;
struct RenderNode;
struct RenderPlan;
```

Keep names practical. If existing names are good enough, reuse them.

### Minimal render graph scope

The renderer should gain a small internal graph after descriptors/state/pooling are in place.

What it is:

- a frame-local IR built by `CompositionRenderer`
- explicit node list with read/write resource edges
- enough structure for masks, effect chains, preview resolution tiers, precomp cache, and export path reuse
- executor stays simple and deterministic

What it is not:

- not a generic engine framework
- not a plugin API
- not a data-driven graph editor
- not a Vulkan-style pipeline system
- not a universal scheduling optimizer

Allowed shape:

```cpp
enum class RenderNodeKind {
    Clear,
    ResolveRasterSource,
    ResolveCompositionSource,
    ApplyMask,
    ApplyEffect,
    CompositeLayer,
    Present,
    Readback,
};

struct RenderNode {
    RenderNodeKind kind;
    SmallVector<RenderResourceRef> reads;
    SmallVector<RenderResourceRef> writes;
    bool cacheable = false;
    // small typed params or compact variant payload
};

struct RenderPlan {
    SmallVector<RenderNode> nodes;
};
```

The point is to capture:

- pass order
- resource lifetime
- output intent
- cacheable boundaries

The point is not to invent a second architecture.

## Phase Plan

### Phase 0: Freeze Rules And Inventory

Goal:

- Establish single written source of truth before edits start.

Deliverables:

- this plan
- tracker doc
- optional `gl_call_inventory.md` if implementation phase wants a machine-updated list

Required decisions:

- treat `rendering/gl/` as backend seed, not final design
- treat `gl_pass` as migration material, not destination architecture
- accept breaking cleanup of old helpers if they conflict with backend authority

Exit criteria:

- plan accepted
- future agent work references this plan instead of ad hoc renderer ideas

### Phase 1: Normalize GL Resource Descriptors

Goal:

- Make GPU resources explicit, reproducible, and comparable before touching layer semantics.

Scope:

- unify texture/fbo/buffer/sampler descriptor vocabulary
- remove ad hoc per-class descriptor fragments
- make recreate rules honest

Concrete work:

1. Expand thin descriptor coverage.
   - evolve `TextureDesc` and `FramebufferDesc`
   - add missing descriptor types for buffers and multi-attachment targets
   - stop burying quasi-descriptors in private members like `Mesh::BufferConfig`
   - keep descriptor definitions close to the resource wrapper when that reduces file sprawl, but do not hide them from render-target pooling code
2. Split resource description from resource lifetime.
   - wrappers keep owning handles
   - descriptors become reusable value types
3. Audit recreate behavior.
   - either a resource can recreate from descriptor plus owned CPU payload
   - or it must explicitly declare itself non-restorable and be owned by a higher-level rebuilder
4. Name usage intent.
   - source texture
   - transient render target
   - readback target
   - mask target
   - workspace scratch

Breaking cleanup allowed:

- delete or rename wrapper methods that hide missing descriptor data
- replace fake generic UBO layers with typed uniform buffers that own CPU restore payloads
- replace overlapping ad hoc texture-array and two-attachment creation paths instead of wrapping both
- collapse one-resource wrapper files when they only split one GL concept across extra headers/cpps

Must not do yet:

- no layer contract refactor
- no render graph work yet
- no pass-owned allocation cleanup beyond obvious wrapper duplication

Exit criteria:

- every long-lived GPU object used by renderer has a concrete CPU descriptor owner
- descriptors are sufficient to compare compatibility for pooling
- no new resource type is introduced without descriptor coverage
- pass code may still mention descriptors only where it is still an allocation owner scheduled for Phase 3

### Phase 2: Establish One GL State Authority

Goal:

- stop adding new GL state mutations outside one backend authority

Scope:

- centralize bind/state/draw operations
- delete `gl_pass`

Concrete work:

1. Introduce or rename backend authority.
   - likely `GlRenderDevice`
   - can absorb `gl_pass`
   - is central, cannot be duplicated - diverges state and complicates ownership and
2. Backend owns:
   - framebuffer bind
   - viewport/scissor
   - blend/depth/cull/color-mask
   - texture binds
   - fullscreen triangle setup/draw
   - clear
   - debug groups/labels
3. Convert first-wave call sites:
   - `LayerCompositePass`
   - `EffectPass`
   - `PresentPass`
   - `BrushTipPreviewPass`
4. Tag remaining raw GL as migration debt with a short list, not dozens of TODOs.
5. Finish split-authority cleanup before leaving Phase 2.
   - `Framebuffer` may temporarily forward `bind` / `bindDefault` / `clear` into
     `GlRenderDevice` during migration
   - Phase 2 is not complete until those public state-entry wrappers are removed or
     reduced to pure resource-only helpers with no competing state authority
   - do not defer that ownership cleanup to Phase 3+; later phases may depend on one
     state authority, but they do not own this split-authority fix

Breaking cleanup allowed:

- remove direct pass-local state helpers
- break old assumptions about shared texture unit constants
- ban direct `glUniform*` from code paths that can be served by backend/program binding helpers
- delete pass-owned `FullscreenTriangle` members once the backend can draw a fullscreen triangle itself

Why now:

- if descriptor work lands without state authority, later agents will keep bolting new units onto split legacy state logic

Exit criteria:

- new simple passes use backend state APIs only
- pass code no longer toggles random GL state directly
- backend surface area is still small and concrete
- GlRenderDevice is not duplicated per class or per pass, stays central orchestration framework 
- 'gl_pass.' files are gone from the curernt worktree or renamed to proper gl_render_device to not keep confusion in naming
- Phase 2 stays active while legacy `Framebuffer::bind` / `bindDefault` / `clear` wrappers still exist for migration compatibility, even if they only forward into `GlRenderDevice`
- completion of Phase 2 requires eliminating split public state authority rather than carrying it into pooling, render-plan, or later layer phases

Closure note:

- Phase 2 closes once `GlRenderDevice` is the only public GL state authority for bind/default-bind/clear/draw state
- `Framebuffer` now remains a resource wrapper only; it no longer exposes public GL state entrypoints
- remaining specialized raw GL paths are follow-on cleanup for later phases, not a reason to reopen split-authority ownership

### Phase 3: Create Render Target And Readback Pools

Goal:

- move transient FBO/texture lifetime out of composition/pass bodies

Scope:

- transient render targets first
- readback surfaces second
- no generic graph allocator

Concrete work:

1. Build `RenderTargetPool` around descriptors.
2. Move scratch/output allocation out of:
   - `CompositionRenderer`
   - effect ping-pong setup
   - present/readback helpers where sensible
   - alpha-bounds reduction scratch targets
   - thumbnail render scratch targets
3. Separate persistent from transient:
   - persistent: layer source caches, composition preview cache, workspace/runtime surfaces
   - transient: effect scratch, composite scratch, per-pass intermediates
4. Normalize readback helpers.
   - `renderer_presentation.cpp`
   - `thumbnail_renderer.cpp`
   - `alpha_bounds_gpu_reducer.cpp`
   - `tiled_raster_runtime.cpp`
   should stop hand-owning tiny readback state patterns independently

Breaking cleanup allowed:

- remove pass-owned scratch FBO members where pooling replaces them
- delete duplicated “ensure framebuffer” helpers that become thin wrappers over the pool
- remove `FramebufferDesc` construction from pass-like classes once target requests route through the pool

Must preserve:

- current Windows texture/readback bridge behavior

Exit criteria:

- composition/effect/present code request targets by descriptor instead of constructing them ad hoc
- transient targets have one reuse policy
- readback code no longer hardcodes pack/bind cleanup in many separate places
- render passes consume target handles and operation params; they do not own target allocation policy

### Phase 4: Add Minimal Render Graph Core

Goal:

- insert a small internal render-plan IR before masks/effects/preview tiers harden the current traversal shape

Scope:

- internal render graph only
- one-frame plan assembly and execution
- no generic framework
- no public DSL

Concrete work:

1. Add a minimal `RenderPlan` / `RenderNode` model.
   - node kind
   - read resources
   - write resources
   - compact params
   - cacheable boundary flag where needed
2. Add a tiny executor.
   - deterministic order
   - no fancy reordering beyond dependency-safe sequence
   - resource pool integration
3. Make `CompositionRenderer` build a plan instead of directly owning every execution detail.
4. Keep node vocabulary narrow and current-feature-driven.
   - clear
   - resolve raster source
   - resolve composition source
   - apply mask seam
   - apply effect
   - composite layer
   - present
   - readback
5. Add debug visibility.
   - textual dump/log of node order and resource refs is enough

Strict anti-overengineering rules:

- one subsystem, not twenty files
- prefer one `render_plan.h/.cpp` pair over a folder full of node classes
- no virtual class per node kind
- no builder DSL
- no generic “graph compiler” layer
- no attempt to model backend barriers/synchronization

Why now:

- masks, preview tiers, precomp cache, export, and effect growth are near-term
- if graph-like planning waits until after those land, they will likely weld into `CompositionRenderer` again

Exit criteria:

- frame execution can be described as a plan with explicit resource reads/writes
- preview/export/full-half-quarter resolution paths can reuse the same IR shape
- the graph stays small enough that one agent can still understand it in one pass

### Phase 5: Split Source Surfaces From Operations

Goal:

- make layer source acquisition explicit before layer renderer refactor

Scope:

- raster source resolve
- composition/precomp source resolve
- no new layer taxonomy yet

Concrete work:

1. Extract layer-source resolution from `CompositionRenderer`.
   - live paint workspace source
   - tiled runtime assembly source
   - composition-layer child output source
2. Keep current raster/composition layer kinds only.
3. Define small source result objects.
   - source texture/target handle
   - logical source bounds
   - cache identity
4. Promote the existing tiled source assembly cache into first-class “layer source cache” language.

Why before layer renderers:

- current composition traversal mixes source discovery, cache policy, effect policy, and blend execution in one body
- source split lands better once the render plan exists as the place those operations are scheduled

Exit criteria:

- composition traversal can ask for a layer source without knowing how tiled/live/precomp assembly works internally
- source acquisition is cache-aware and descriptor-aware

### Phase 6: Introduce Layer Render Contracts

Goal:

- make layer type behavior explicit without building a giant framework

Scope:

- raster layer renderer
- composition/precomp layer renderer
- adjustment/mask hooks only as seams if still not implemented

Concrete work:

1. Add minimal layer renderer interface.
2. First implementations:
   - `RasterLayerRenderer`
   - `CompositionLayerRenderer`
3. Each renderer answers:
   - output requirements
   - source needs
   - cacheability
   - render result
4. Do not pull project traversal into renderers.
   - `CompositionRenderer` still owns stack order
   - renderers stay layer-local

Breaking cleanup allowed:

- delete helper code that assumes “raster means composition knows every detail”
- replace overloaded lambdas in `CompositionRenderer` with explicit small owners

Exit criteria:

- composition traversal dispatches per layer kind through render contracts
- raster/composition layers stop embedding full render policy inside one monolithic traversal function

### Phase 7: Shrink Passes Into GPU Procedures

Goal:

- reduce pass classes to narrow GPU operations

Scope:

- `LayerCompositePass`
- `EffectPass`
- `PresentPass`
- onion skin composite work
- targeted brush-related passes where they intersect shared compositing behavior

Concrete work:

1. Recast passes as operation objects with explicit params.
2. Passes stop owning:
   - allocation policy
   - traversal
   - cache invalidation
   - high-level layer semantics
3. Keep real value:
   - shader program ownership if still practical
   - draw procedure
   - uniform/program bind contract

Intentional stance:

- no “maybe we still keep old public helpers until later”
- if a pass API reflects old hidden-state behavior, replace it

Exit criteria:

- passes read like GPU verbs, not controller classes
- composition and layer renderers own meaning

### Phase 8: Make Cache Tiers Real

Goal:

- move from whole-composition preview cache toward explicit layer-source and post-effect tiers

Scope:

- real use of `FrameCacheTier::LayerSource`
- real use of `FrameCacheTier::PostEffectLayer`
- keep composition preview cache

Concrete work:

1. Replace composition-wide invalidation habits where safe.
2. Define cache key parts for:
   - layer id
   - drawing id or source identity
   - frame/time
   - output desc
   - layer content/transform/effect/mask revisions
   - child composition revision for composition layers
3. Distinguish:
   - source dirty
   - post-effect dirty
   - composite dirty
4. Keep live paint bypass only where correctness truly requires it.
   - otherwise reuse unaffected lower stack outputs

Breaking cleanup allowed:

- remove `invalidateLayer()` fake layer API if it still just invalidates compositions
- force call sites to specify real cache tier ownership

Exit criteria:

- at least raster/composition layers can reuse cached source or post-effect results independently from full composition preview
- cache keys are inspectable and tier-specific

### Phase 9: Rebuild Composition Traversal Around Explicit Layer Outputs

Goal:

- final result of this refactor: composition becomes orchestration over explicit layer outputs and small GPU operations

Scope:

- composition stack only
- built on the minimal internal render graph, not a general framework

Concrete work:

1. `CompositionRenderer` becomes:
   - gather active layers
   - request layer outputs
   - apply effects/masks through explicit operations
   - composite into accumulator
2. Child composition rendering should look like reusable layer output generation, not recursive special-case glue.
3. Onion skin uses same output vocabulary, not custom hidden paths.

Exit criteria:

- composition traversal no longer allocates/switches ad hoc scratch state internally
- renderer architecture now matches the layer-centered direction without generic graph overreach

## Migration Priorities

Priority order is strict:

1. descriptors
2. backend GL state authority
3. transient target pooling
4. minimal render graph core
5. layer source resolution split
6. layer renderer contracts
7. pass shrink
8. cache tiers
9. composition cleanup

Do not pull render graph work ahead of descriptors/state/pooling. That creates a graph shell over unstable GL/resource ownership.

Do not pull layer framework work ahead of descriptors/state/pooling/render-plan core. That creates exactly the “new unit befriends legacy GL state code” mess this plan is meant to prevent.

## Concrete Code Areas By Phase

### Primary early-phase files

- [EngineCore/include/rendering/gl/texture_desc.h](/D:/source/animation_app/EngineCore/include/rendering/gl/texture_desc.h:1)
- [EngineCore/include/rendering/gl/framebuffer_desc.h](/D:/source/animation_app/EngineCore/include/rendering/gl/framebuffer_desc.h:1)
- [EngineCore/include/rendering/gl/texture.h](/D:/source/animation_app/EngineCore/include/rendering/gl/texture.h:1)
- [EngineCore/include/rendering/gl/framebuffer.h](/D:/source/animation_app/EngineCore/include/rendering/gl/framebuffer.h:1)
- [EngineCore/include/rendering/gl/gl_render_device.h](/D:/source/animation_app/EngineCore/include/rendering/gl/gl_render_device.h:1)
- [EngineCore/src/rendering/gl/gl_render_device.cpp](/D:/source/animation_app/EngineCore/src/rendering/gl/gl_render_device.cpp:1)
- [EngineCore/include/rendering/render_target_desc.h](/D:/source/animation_app/EngineCore/include/rendering/render_target_desc.h:1)
- [EngineCore/src/rendering/frame_cache.cpp](/D:/source/animation_app/EngineCore/src/rendering/frame_cache.cpp:1)

### Mid-phase files

- [EngineCore/src/rendering/composition_renderer.cpp](/D:/source/animation_app/EngineCore/src/rendering/composition_renderer.cpp:1069)
- [EngineCore/include/rendering/composition_renderer.h](/D:/source/animation_app/EngineCore/include/rendering/composition_renderer.h:1)
- new `EngineCore/include/rendering/render_plan.h` if introduced
- new `EngineCore/src/rendering/render_plan.cpp` if introduced
- [EngineCore/include/rendering/layer_composite_pass.h](/D:/source/animation_app/EngineCore/include/rendering/layer_composite_pass.h:1)
- [EngineCore/include/rendering/effect_pass.h](/D:/source/animation_app/EngineCore/include/rendering/effect_pass.h:1)
- [EngineCore/include/rendering/present_pass.h](/D:/source/animation_app/EngineCore/include/rendering/present_pass.h:1)
- [EngineCore/include/rendering/paint_layer_runtime.h](/D:/source/animation_app/EngineCore/include/rendering/paint_layer_runtime.h:1)
- [EngineCore/include/rendering/raster_layer_runtime.h](/D:/source/animation_app/EngineCore/include/rendering/raster_layer_runtime.h:1)

### Later-phase files

- [EngineCore/include/project/layer.h](/D:/source/animation_app/EngineCore/include/project/layer.h:1)
- [EngineCore/include/project/composition.h](/D:/source/animation_app/EngineCore/include/project/composition.h:1)
- [EngineCore/include/project/project_document.h](/D:/source/animation_app/EngineCore/include/project/project_document.h:1)
- [EngineCore/include/project/renderer_project_session.h](/D:/source/animation_app/EngineCore/include/project/renderer_project_session.h:1)

## Risks To Watch

### Good risks

- temporary compile breaks while collapsing duplicate wrappers
- short-lived API breaks between passes and backend state layer
- deleting fake generic helpers instead of keeping them alive

### Bad risks

- introducing a second GL state helper alongside `gl_pass`
- keeping both pass-owned scratch FBOs and pooled scratch targets
- building a huge frame graph abstraction when only a tiny internal IR is needed
- splitting render-plan internals into dozens of node/resource class files
- adding layer render interfaces before source/pool/backend work exists
- extending `FrameCacheTier` names without implementing real tier behavior
- creating “migration adapters” that survive more than one phase

## Definition Of Success

Success means:

- new GPU resources come from explicit descriptors
- transient targets are pooled
- frame execution is represented by a small inspectable render plan
- GL state mutation is centralized
- layer source resolution is explicit
- raster and composition layers render through contracts
- passes are narrow GPU procedures
- cache tiers are real, not placeholder enum values
- composition renderer orchestrates outputs instead of doing everything itself

Failure means:

- new renderer units still touch random legacy GL state helpers
- render plan grows into generic framework ceremony before it earns that weight
- composition traversal remains the only place that understands source/effect/cache behavior
- resource wrappers still cannot answer recreate/compatibility ownership
- plan stops halfway with “temporary” adapters left as permanent structure

