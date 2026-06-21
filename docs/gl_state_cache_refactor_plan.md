# GL State Cache Refactor Plan

## Goal

Move production rendering from defensive `glGet*`-based RAII state restoration
to a render-thread-owned sticky GL state cache.

The target contract is:

- render passes explicitly declare the state they need;
- production hot paths do not query GL state;
- repeated binds are skipped by a CPU-side shadow state cache;
- RAII helpers remain available for boundaries, tests, debug probes, and legacy
  migration seams;
- GL object create/delete/recreate paths keep the cache from restoring stale
  object names;
- raw GL state mutation outside `EngineCore/src/gpu/` becomes rare and easy to
  audit.

This is not a rendering rewrite. The first version should be a small state owner
and a mechanical migration of the existing pass calls.

## Tracker Notes

- Phase 0 guardrail contract: keep query-restoring RAII helpers for boundaries,
  tests, debug probes, and temporary migration seams; move production pass state
  setup toward `GpuStateCache` sticky setters as phases migrate real draw paths.
- The raw GL state report is intentionally reporting-only until Phase 8 turns
  the allowlist into an enforced check.

## Current Problem

The recent RAII cleanup fixed a real correctness class: leaked framebuffer,
buffer, program, blend, and scissor state could contaminate later paths. The
cost is that several scoped helpers snapshot state with `glGetIntegerv` or
similar queries. That is acceptable at API boundaries, but it is not a good
long-term model for interactive frame submission.

Hot or semi-hot call sites currently using scoped state include:

- `EngineCore/src/rendering/raster/raster_paint_pass.cpp`
  - `ScopedBlendState`
  - `ScopedScissor`
  - mesh instance uploads guarded by `ScopedBufferBinding`
- `EngineCore/src/rendering/composition/layer_composite_pass.cpp`
  - per-layer `ScopedBlendState`
  - clipped draws through `ScopedScissor`
- `EngineCore/src/rendering/composition/layer_mask_pass.cpp`
  - `ScopedBlendState`
  - `ScopedCommonDrawState`
- `EngineCore/src/rendering/effects/effect_executor.cpp`
  - per-operation `ScopedBlendState`
- `EngineCore/src/gpu/readback_pbo_ring.cpp`
  - PBO state guards around render-thread readback setup
- `EngineCore/src/gpu/gl_helpers.cpp`
  - CPU readback/upload boundary helpers

The important distinction:

- RAII with `glGet*` is fine for boundary helpers and tests.
- RAII with `glGet*` inside repeated draw/pass execution should be replaced.
- State caching is not a license to restore previous state blindly. If a cached
  previous program/FBO/buffer was deleted or recreated, restoring that stale GL
  name is itself a state bug.

## Target Architecture

Add one render-thread state owner in `EngineCore/src/gpu/`:

```cpp
class GpuStateCache {
public:
    void invalidate();

    void bindReadFramebuffer(GLuint framebuffer);
    void bindDrawFramebuffer(GLuint framebuffer, int width, int height);
    void bindFramebuffer(GLuint framebuffer, int width, int height);
    void bindDefaultFramebuffer(int width, int height, GLenum bind_mode);
    void setViewport(int x, int y, int width, int height);

    void useProgram(GLuint program);
    void bindVertexArray(GLuint vertex_array);
    void bindArrayBuffer(GLuint buffer);
    // GL_ELEMENT_ARRAY_BUFFER is VAO state, not process-global state. Track it
    // per VAO or keep EBO ownership inside Mesh; do not model it as one global
    // sticky binding.
    void bindElementArrayBufferForCurrentVertexArray(GLuint buffer);
    void bindPixelPackBuffer(GLuint buffer);
    void bindPixelUnpackBuffer(GLuint buffer);
    void bindUniformBuffer(GLuint buffer);
    void bindUniformBufferBase(GLuint index, GLuint buffer);

    void bindTexture2D(GLuint unit, GLuint texture);
    void bindTextureArray(GLuint unit, GLuint texture);
    void setPackState(PixelPackState state);
    void setUnpackState(PixelUnpackState state);

    void setBlend(BlendState state);
    void setScissor(std::optional<ScissorRect> rect);
    void setCommonDrawState(CommonDrawState state);
    void setDrawBuffers(std::span<const GLenum> attachments);
};
```

The implementation should:

- compare requested state against cached state before issuing GL calls;
- never call `glGet*` in normal setters;
- expose `invalidate()` for foreign or unknown GL mutation;
- expose targeted invalidation when a known GL object is destroyed or recreated;
- track enough state to make pass execution explicit without restoring previous
  state;
- handle object-name reuse safely after delete/recreate;
- support OpenGL 3.3 baseline.

Add a light render context:

```cpp
struct RenderContext {
    GpuStateCache* state = nullptr;
};
```

Use this as the migration seam. Do not create a renderer-wide service locator.
Pass `RenderContext&` only to code that submits GL work.

## Non-Negotiable GL Semantics

These are the traps the migration must not paper over:

- **Program lifetime:** deleting a current program must unbind it or invalidate
  the cached current program. Scoped helpers and the state cache must never
  restore a deleted program name.
- **Framebuffer lifetime:** deleting or recreating an FBO must invalidate cached
  read/draw framebuffer bindings for that object name.
- **Texture lifetime:** deleting or recreating a texture must invalidate cached
  texture bindings on every tracked unit/target that referenced it.
- **Buffer lifetime:** deleting or reallocating buffers must invalidate cached
  bindings where the binding affects later behavior. Instance-buffer growth must
  force VAO attribute rebasing when offsets change.
- **VAO/EBO ownership:** element-array-buffer binding and vertex attrib layout
  are VAO state. `GpuStateCache` may cache the current VAO, but `Mesh` remains
  responsible for its attribute layout and EBO binding contract.
- **Pixel store:** `GL_PACK_*` and `GL_UNPACK_*` state is global and correctness
  sensitive for readbacks/uploads. It is not just a performance detail.
- **Draw buffers:** MRT passes must establish `glDrawBuffers` explicitly or
  through the cache. This matters for filter scratch and any future multi-target
  pass.
- **External GL:** ImGui, host default-surface handoff, RenderDoc/debug hooks,
  and any direct raw GL block must invalidate the cache before engine rendering
  resumes unless it goes through cache-aware helpers.

## Rules

### Production Pass Rules

- A pass sets every state it depends on through `GpuStateCache`.
- A pass does not restore previous state.
- A pass may leave its state sticky for the next pass.
- A pass must not call `glGetIntegerv`, `glGetBooleanv`, `glIsEnabled`, or
  similar state queries in normal execution.
- A pass should not call raw `glBind*`, `glUseProgram`, `glViewport`, or
  `glActiveTexture` directly once migrated.
- A pass that uses MRT sets draw buffers explicitly.
- A pass that depends on pixel-store state either uses a cache-tracked pixel
  store setter or remains classified as a boundary helper.

### Boundary Rules

RAII helpers remain valid for:

- CPU readback and upload helper APIs;
- tests;
- debug texture probes;
- setup code that runs outside normal frame loops;
- temporary migration wrappers;
- external toolkit boundaries such as ImGui or default-surface handoff.

Every unknown external GL boundary must call `GpuStateCache::invalidate()`
before returning to cached rendering.

Resource owners that delete or recreate GL names should not call full
`invalidate()` by default. Prefer targeted invalidation hooks so normal resource
churn does not throw away the whole cache:

- `onProgramDeleted(GLuint)`;
- `onFramebufferDeleted(GLuint)`;
- `onTextureDeleted(GLuint)`;
- `onBufferDeleted(GLuint)`;
- `onVertexArrayDeleted(GLuint)`.

### Debug Validation Rules

Debug validation may query GL state, but only behind an env var, for example:

- `ANIMATIONAPP_RENDER_DEBUG_VALIDATE_STATE=1`

Validation should run at pass/frame boundaries, not inside every draw.

## Phase 0 - Baseline And Guardrails

### Objective

Make the current state mutation surface visible before changing behavior.

### Work

- Add a short note to this document's tracker section
  stating the intended split:
  - RAII for boundaries;
  - `GpuStateCache` for production passes.
- Add a python script check under `tools/` that reports raw
  GL state calls outside approved files:
  - `glBindFramebuffer`
  - `glBindBuffer`
  - `glUseProgram`
  - `glViewport`
  - `glActiveTexture`
  - `glGetIntegerv`
  - `glGetBooleanv`
  - `glIsEnabled`
  - `glDrawBuffers`
- Keep the check reporting-only at first.
- Add a second report for GL object deletion/recreation sites that will need
  targeted cache invalidation hooks:
  - `glDeleteProgram`
  - `glDeleteFramebuffers`
  - `glDeleteTextures`
  - `glDeleteBuffers`
  - `glDeleteVertexArrays`

### Acceptance

- Report lists current direct state mutation sites.
- No behavior changes.

## Phase 1 - Introduce GpuStateCache

### Objective

Add the state cache without migrating major passes yet.

### Work

- Add:
  - `EngineCore/include/gpu/gpu_state_cache.h`
  - `EngineCore/src/gpu/gpu_state_cache.cpp`
- Track at minimum:
  - read framebuffer;
  - draw framebuffer;
  - viewport;
  - current program;
  - VAO;
  - array buffer;
  - current VAO and per-VAO element array buffer where needed;
  - pixel pack buffer;
  - pixel unpack buffer;
  - pack alignment and row length;
  - unpack alignment and row length;
  - uniform buffer;
  - uniform-buffer indexed bindings used by the engine;
  - active texture unit;
  - bound 2D textures by unit;
  - bound texture arrays by unit;
  - draw-buffer attachments for the currently bound draw FBO;
  - blend enabled/equation/factors;
  - scissor enabled/box;
  - depth/cull/sRGB/dither/color mask/depth mask common draw state.
- Add `invalidate()` and `resetToKnownDefaults()`.
- Add targeted object invalidation hooks for deleted/recreated GL names.
- Add GL low-level tests that call setters repeatedly and assert final pixels or
  observable state.
- Add lifecycle tests for:
  - deleting the current program;
  - deleting a bound FBO;
  - deleting a texture currently cached on a unit;
  - growing an instance buffer and rebasing VAO attributes.
- Add debug-only state validation methods, but do not call them by default.

### Acceptance

- `engine_gl_low_level_tests` covers repeated setter no-op behavior.
- No migrated pass depends on cache yet.
- No new `glGet*` in production setters.
- Cache does not restore stale program/FBO/texture/buffer names after deletion.

## Phase 2 - Thread State Through Renderer Entrypoints

### Objective

Give render code access to the cache without changing pass semantics yet.

### Work

- Let `Renderer` own one `GpuStateCache`.
- Create a `RenderContext` per frame/pump call:
  - `RenderContext{&m_gpuStateCache}`.
- Invalidate the cache at known external boundaries:
  - after GL context creation/recreation;
  - after handing off to or from default-surface presentation;
  - around ImGui/debug overlay integration if it mutates GL state;
  - after any legacy helper that intentionally restores unknown state through
    direct GL calls.
- Wire GL resource wrappers to targeted invalidation hooks where the renderer
  cache is available:
  - `Shader`;
  - `Framebuffer`;
  - `Texture`;
  - `Mesh` buffers/VAOs.
- Add cache-backed variants in `GlHelpers` without removing existing helpers:
  - `bindFramebuffer(RenderContext&, ...)`
  - `bindTexture2D(RenderContext&, ...)`
  - `bindTextureArray(RenderContext&, ...)`
  - `runFullscreenPass(RenderContext&, ...)`

### Acceptance

- Existing pass callers still compile.
- A small migrated test path can use `RenderContext`.
- Cache invalidation points are explicit and documented in code comments.
- GL resource deletion/recreation cannot leave stale cached state behind.

## Phase 3 - Migrate Low-Risk Non-Hot Helpers

### Objective

Prove the cache API on simple render paths before touching paint and
composition hot paths.

### Work

- Migrate one or two low-risk passes first:
  - `PresentPass`;
  - `ThumbnailRenderer`;
  - simple media conversion passes such as `rgba_to_linear_pass.cpp` and
    `nv12_to_rgba_pass.cpp`.
- Replace direct shader/program/texture/FBO calls with cache-backed calls.
- For fullscreen helpers, cache:
  - target framebuffer;
  - viewport;
  - program;
  - texture units;
  - draw buffers;
  - blend/scissor/common draw state.
- Keep existing RAII helpers in boundary readback/upload APIs.
- Add tests that render the migrated paths twice with different prior state and
  verify the second render is not contaminated.

### Acceptance

- Migrated paths pass existing render contract tests.
- No `glGet*` in migrated pass execution.
- Debug validation can be enabled around migrated passes without reporting
  mismatch.

## Phase 4 - Migrate Composition And Effects

### Objective

Remove query-based RAII from repeated composition/effect pass execution.

### Work

- Migrate `LayerCompositePass`:
  - replace `ScopedBlendState` with `state.setBlend(...)`;
  - replace `ScopedScissor` with explicit `state.setScissor(...)` and clear it
    before unclipped draws;
  - replace shader use and texture binds with cache-backed calls.
- Migrate `LayerMaskPass`:
  - replace `ScopedCommonDrawState`;
  - replace blend/scissor/program/texture state.
- Migrate `EffectExecutor`:
  - bind output, blend, program, and sample textures through the cache;
  - keep effect operation order unchanged;
  - do not introduce global sorting across effect operations.
- Migrate MRT state for any pass writing multiple color attachments.
- Add a pass-boundary debug validator call behind env var for these migrated
  passes.

### Acceptance

- Existing layer/effect render tests pass.
- No normal execution `glGet*` remains in these migrated pass files.
- Per-layer composite benchmarks show no regression and preferably reduced CPU
  submission variance.

## Phase 5 - Migrate Raster Paint Hot Path

### Objective

Move interactive paint submission away from scoped state queries.

### Work

- Migrate `RasterPaintPass`:
  - brush instance rendering;
  - soft-mask segments;
  - scratch clear;
  - composite-to-canvas;
  - canvas sample composition;
  - filter scratch apply.
- Keep or extend `BrushDrawCache`, but make it use the global state cache for
  program/texture/UBO/VAO state instead of ad hoc assumptions.
- Convert mesh instance updates to accept `RenderContext&` or `GpuStateCache&`
  for hot-path uploads:
  - avoid `ScopedBufferBinding(GL_ARRAY_BUFFER, ...)` in paint stamp uploads;
  - leave the existing scoped overload for setup and non-migrated callers.
- Keep VAO layout ownership in `Mesh`:
  - initial instance buffers must have nonzero storage when a layout is active;
  - buffer growth must force attribute pointer rebase;
  - element array buffer must be treated as VAO-owned state.
- Be explicit about blend ownership:
  - additive coverage;
  - overwrite filter result;
  - max soft mask;
  - straight-alpha/premul writeback cases.
- Keep debug-only state checks behind env vars.

### Acceptance

- Focused brush tests pass:
  - brush tip preview preset switch;
  - smudge/blur/liquify sequential stamps;
  - bounded workspace paint;
  - source sampling across tile boundary.
- Paint benchmarks show no CPU submission regression.
- No `glGet*` in normal paint pass execution.

## Phase 6 - Migrate PBO And Upload/Readback Setup

### Objective

Keep readback/upload boundaries safe while avoiding unnecessary render-thread
state queries where the caller already has a cache.

### Work

- Add optional cache-backed entrypoints for:
  - `ReadbackPboRing::readFramebuffer`;
  - effect-store PBO readback;
  - presentation PBO readback;
  - media upload cache.
- Keep scoped boundary overloads for tests and standalone helper calls.
- Make PBO code set:
  - pack buffer;
  - read/draw FBO;
  - pack alignment/row length;
  through the cache where possible.
- Upload paths must similarly set unpack buffer and unpack alignment/row length.
- Pixel-store state may keep scoped boundary overloads, but migrated PBO/upload
  paths should not leave pack/unpack state implicit.

### Acceptance

- PBO ring low-level tests pass.
- Presentation pump tests pass or fail only for known unrelated assumptions.
- Readback setup does not introduce new GL state leaks.

## Phase 7 - Local State Sorting And Material Keys

### Objective

Use the cache foundation to reduce avoidable state changes without changing
render semantics.

### Work

- Do not sort composition layers or effect operations globally. Their order is
  semantic.
- Add local batching only where order is either already batched or provably
  independent:
  - brush stamps by shader variant/material/tip/mask/source-sampling mode;
  - overlay primitives by shader/material;
  - media uploads by format/path where safe.
- Introduce explicit small material/state keys for paint:
  - shader variant;
  - blend mode;
  - brush tip texture/array;
  - mask texture/array;
  - source sampling mode;
  - target/scratch flavor.
- Reuse `BrushDrawCache` as the first owner. Do not create a generic render
  graph.

### Acceptance

- Output is bitwise or visually unchanged for existing tests.
- Reduced program/texture/blend switches are visible in debug counters.
- No pass-order changes for composition/effects.

## Phase 8 - Enforce The Contract

### Objective

Make accidental state regressions harder to introduce.

### Work

- Turn the raw-state-call grep into a test or CI check with an allowlist.
- Approved raw GL state mutation files should be mostly:
  - `EngineCore/src/gpu/*`;
  - GL resource creation/destruction files;
  - tests;
  - explicitly documented platform/default-framebuffer handoff code.
- Add debug counters:
  - program binds;
  - framebuffer binds;
  - texture binds;
  - blend changes;
  - scissor changes;
  - skipped redundant binds.
- Add a render-debug log mode that prints per-frame state-cache counters.
- Remove query-based RAII from migrated hot paths.
- Keep boundary RAII helpers, but document them as boundary-only.

### Acceptance

- New direct GL state calls outside the allowlist fail the check.
- State-cache counters are available behind an env var.
- `docs/native_core.md` references this plan or summarizes the final contract.
- Deleted/recreated GL objects are covered by targeted invalidation tests.

## Testing Strategy

Use the narrowest useful tests per phase.

### Low-Level GL

- `engine_gl_low_level_tests`
- Especially:
  - state guard/cache tests;
  - object lifetime/cache invalidation tests;
  - readback helper contracts;
  - PBO ring tests;
  - pass state contracts.

### Render Contracts

- `engine_render_contract_tests`
- Focus filters during migration:
  - brush preset switch and brush preview;
  - smudge/blur/liquify sequential stamps;
  - bounded paint workspace;
  - layer composite pass;
  - mask pass;
  - effect executor;
  - presentation pump.

### Benchmarks

Track before/after:

- paint stroke CPU submission;
- many-layer composition render;
- effect stack render;
- presentation pump with PBO readback;
- media upload path.

The main metrics are:

- CPU submit time;
- variance/p99 spikes;
- GL call count where available;
- GPU correctness, not just frame time.

## Final Contract

When this refactor is complete:

- production rendering uses `GpuStateCache`;
- render passes are explicit and sticky-state based;
- state sorting exists only in local, semantically safe places;
- RAII helpers are retained for boundaries and tests;
- no production hot path depends on `glGet*` to discover state;
- state bugs are caught by debug validation and raw-call allowlist checks.
- object lifetime bugs cannot restore stale deleted GL names.
