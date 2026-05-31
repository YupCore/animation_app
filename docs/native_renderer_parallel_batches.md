# Native Renderer Parallel Batches

This document maps the renderer refactor plan into execution batches that can be delegated to subagents safely.

Primary companion docs:

- [docs/native_renderer_refactor_plan.md](/D:/source/animation_app/docs/native_renderer_refactor_plan.md)
- [docs/native_renderer_refactor_tracker.md](/D:/source/animation_app/docs/native_renderer_refactor_tracker.md)
- [docs/native_renderer_parallel_batches_tracker.md](/D:/source/animation_app/docs/native_renderer_parallel_batches_tracker.md)

## Rules

### Global rules

1. Batches parallelize mostly **within one architectural phase**, not across unrelated future phases.
2. Main thread owns the shared contract first when a batch depends on one.
3. Subagents should migrate call sites or file slices, not invent new architecture independently.
4. No subagent should revert another agent's edits.
5. Keep low ceremony. Do not create taxonomy sprawl just because work is parallel.

### Main-thread-first rule

Main thread must define these before parallel implementation starts:

- descriptor vocabulary
- backend GL device/state API
- render target pool API
- minimal render plan API
- layer render contract
- cache key schema

If that contract is not already landed, do not fan out implementation workers yet.

## Batch Index

- Batch A: Phase 1 descriptor normalization
- Batch B: Phase 2 GL state authority migration
- Batch C: Phase 3 render target/readback pooling
- Batch D: Phase 4 minimal render graph core
- Batch E1: Phase 5 source resolve split
- Batch E2: Phase 6 layer render contracts
- Batch E3: Phase 7 pass shrink
- Batch F: Phase 8 real cache tiers
- Batch G: Phase 9 composition cleanup

## Batch A: Descriptor Normalization

Plan phase:

- Phase 1

Parallelism:

- high

Main thread owns first:

- final descriptor naming
- what stays as wrapper vs desc-only value type

Goal:

- normalize resource descriptors and recreate ownership without touching render semantics

### Agent A1

Ownership:

- texture/framebuffer descriptor cleanup

Primary files:

- `EngineCore/include/rendering/gl/texture_desc.h`
- `EngineCore/include/rendering/gl/framebuffer_desc.h`
- `EngineCore/include/rendering/gl/texture.h`
- `EngineCore/src/rendering/gl/texture.cpp`
- `EngineCore/include/rendering/gl/framebuffer.h`
- `EngineCore/src/rendering/gl/framebuffer.cpp`

Expected outcome:

- descriptor fields normalized
- recreate contract honest
- no hidden ad hoc format assumptions left in wrapper API

### Agent A2

Ownership:

- buffer/mesh/UBO descriptor cleanup

Primary files:

- `EngineCore/include/rendering/gl/uniform_buffer.h`
- `EngineCore/src/rendering/gl/uniform_buffer.cpp`
- `EngineCore/include/rendering/gl/typed_uniform_buffer.h`
- `EngineCore/include/rendering/gl/mesh.h`
- `EngineCore/src/rendering/gl/mesh.cpp`

Expected outcome:

- explicit buffer-desc vocabulary
- stop burying quasi-descriptor data in private one-off structs where possible

### Agent A3

Ownership:

- odd-wrapper normalization

Primary files:

- `EngineCore/include/rendering/gl/texture_array.h`
- `EngineCore/src/rendering/gl/texture_array.cpp`
- `EngineCore/include/rendering/gl/two_attachment_framebuffer.h`
- `EngineCore/src/rendering/gl/two_attachment_framebuffer.cpp`
- `EngineCore/include/rendering/gl/shader.h`
- `EngineCore/src/rendering/gl/shader.cpp`

Expected outcome:

- odd resource wrappers align with same descriptor/recreate story

Merge order:

1. A1
2. A2
3. A3

Why:

- texture/framebuffer desc shapes influence the rest

## Batch B: GL State Authority Migration

Plan phase:

- Phase 2

Parallelism:

- medium

Main thread owns first:

- backend API surface
- whether `gl_pass` is absorbed or deleted

Goal:

- move simple pass-state authority into one backend layer

### Agent B0

Ownership:

- main thread only

Primary files:

- `EngineCore/include/rendering/gl/pass_state.h`
- `EngineCore/src/rendering/gl/pass_state.cpp`
- any new backend state file if introduced

Expected outcome:

- stable GL device/state contract for others to call

### Agent B1

Ownership:

- composite/effect migration

Primary files:

- `EngineCore/include/rendering/layer_composite_pass.h`
- `EngineCore/src/rendering/layer_composite_pass.cpp`
- `EngineCore/include/rendering/effect_pass.h`
- `EngineCore/src/rendering/effect_pass.cpp`

Expected outcome:

- no local random state mutation
- use backend contract

### Agent B2

Ownership:

- present/presentation migration

Primary files:

- `EngineCore/include/rendering/present_pass.h`
- `EngineCore/src/rendering/present_pass.cpp`
- `EngineCore/include/rendering/renderer_presentation.h`
- `EngineCore/src/rendering/renderer_presentation.cpp`

Expected outcome:

- output bind/readback state follows backend ownership

### Agent B3

Ownership:

- overlay-preview migration

Primary files:

- `EngineCore/include/rendering/brush_tip_preview_pass.h`
- `EngineCore/src/rendering/brush_tip_preview_pass.cpp`
- `EngineCore/include/rendering/viewport_overlay.h`
- `EngineCore/src/rendering/viewport_overlay.cpp`

Expected outcome:

- overlay path stops owning ad hoc GL state patterns

Merge order:

1. B0
2. B1, B2, B3 in any order after B0 lands

## Batch C: Render Target And Readback Pooling

Plan phase:

- Phase 3

Parallelism:

- high

Main thread owns first:

- pool API
- compatibility rules for desc-based reuse
- readback helper contract if shared

Goal:

- centralize transient targets and normalize readback

### Agent C0

Ownership:

- main thread only

Primary files:

- `EngineCore/include/rendering/render_target_desc.h`
- new pool files if introduced

Expected outcome:

- stable pool API

### Agent C1

Ownership:

- composition scratch integration

Primary files:

- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/src/rendering/frame_cache.cpp`

Expected outcome:

- scratch/effect/intermediate targets no longer ad hoc members where pool should own them

### Agent C2

Ownership:

- present/thumbnail readback normalization

Primary files:

- `EngineCore/src/rendering/renderer_presentation.cpp`
- `EngineCore/include/rendering/thumbnail_renderer.h`
- `EngineCore/src/rendering/thumbnail_renderer.cpp`
- `EngineCore/include/rendering/readback_buffer.h`
- `EngineCore/src/rendering/readback_buffer.cpp`

Expected outcome:

- readback path shared and consistent

### Agent C3

Ownership:

- reduction/runtime readback cleanup

Primary files:

- `EngineCore/include/rendering/alpha_bounds_gpu_reducer.h`
- `EngineCore/src/rendering/alpha_bounds_gpu_reducer.cpp`
- `EngineCore/include/rendering/tiled_raster_runtime.h`
- `EngineCore/src/rendering/tiled_raster_runtime.cpp`

Expected outcome:

- reduction/runtime readback and temp-target behavior match shared pool/readback direction

Merge order:

1. C0
2. C1
3. C2 and C3

## Batch D: Minimal Render Graph Core

Plan phase:

- Phase 4

Parallelism:

- low

Main thread owns:

- almost all architecture

Goal:

- add internal `RenderPlan` / `RenderNode` IR with explicit resource reads/writes

### Agent D0

Ownership:

- main thread only for implementation

Primary files:

- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/rendering/render_plan.h` if introduced
- `EngineCore/src/rendering/render_plan.cpp` if introduced

Expected outcome:

- tiny IR
- tiny executor
- inspectable node order

### Optional explorer D1

Ownership:

- read-only mapping of current composition steps into candidate nodes

Use only if needed:

- no edits

### Optional explorer D2

Ownership:

- propose debug dump/output shape

Use only if needed:

- no edits

Merge order:

1. D0 only

## Batch E1: Source Resolve Split

Plan phase:

- Phase 5

Parallelism:

- medium

Main thread owns first:

- source-result types
- how render plan references source outputs

Goal:

- split source acquisition from composition traversal

### Agent E1-A

Ownership:

- raster/live/tiled source resolve

Primary files:

- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/rendering/raster_layer_runtime.h`
- `EngineCore/src/rendering/raster_layer_runtime.cpp`
- `EngineCore/include/rendering/paint_layer_runtime.h`
- `EngineCore/src/rendering/paint_layer_runtime.cpp`

### Agent E1-B

Ownership:

- composition/precomp source resolve

Primary files:

- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/project/layer.h`
- `EngineCore/include/project/composition.h`

### Agent E1-C

Ownership:

- tiled source cache naming/cleanup

Primary files:

- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/rendering/tiled_raster_runtime.h`
- `EngineCore/src/rendering/tiled_raster_runtime.cpp`

Merge order:

1. E1-A
2. E1-B
3. E1-C

## Batch E2: Layer Render Contracts

Plan phase:

- Phase 6

Parallelism:

- medium-high

Main thread owns first:

- contract shape
- naming
- file layout

Goal:

- explicit raster/composition layer render contracts

### Agent E2-A

Ownership:

- raster layer renderer

Primary files:

- prefer existing composition-renderer-related files first
- add new focused files only if needed

### Agent E2-B

Ownership:

- composition/precomp layer renderer

Primary files:

- prefer existing composition-renderer-related files first
- add new focused files only if needed

### Agent E2-C

Ownership:

- dispatch integration in `CompositionRenderer`

Primary files:

- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`

Merge order:

1. contract by main thread
2. E2-A and E2-B
3. E2-C

## Batch E3: Pass Shrink

Plan phase:

- Phase 7

Parallelism:

- medium-high

Main thread owns first:

- operation parameter shape

Goal:

- reduce passes to GPU procedures

### Agent E3-A

Ownership:

- composite pass shrink

Primary files:

- `EngineCore/include/rendering/layer_composite_pass.h`
- `EngineCore/src/rendering/layer_composite_pass.cpp`

### Agent E3-B

Ownership:

- effect/present pass shrink

Primary files:

- `EngineCore/include/rendering/effect_pass.h`
- `EngineCore/src/rendering/effect_pass.cpp`
- `EngineCore/include/rendering/present_pass.h`
- `EngineCore/src/rendering/present_pass.cpp`

### Agent E3-C

Ownership:

- thumbnail/reduction op cleanup if still needed

Primary files:

- `EngineCore/include/rendering/thumbnail_renderer.h`
- `EngineCore/src/rendering/thumbnail_renderer.cpp`
- `EngineCore/include/rendering/alpha_bounds_gpu_reducer.h`
- `EngineCore/src/rendering/alpha_bounds_gpu_reducer.cpp`

Merge order:

1. E3-A and E3-B
2. E3-C

## Batch F: Real Cache Tiers

Plan phase:

- Phase 8

Parallelism:

- medium

Main thread owns first:

- cache key schema
- invalidation semantics

Goal:

- real layer-source and post-effect cache tiers

### Agent F0

Ownership:

- main thread only

Primary files:

- `EngineCore/include/rendering/frame_cache.h`
- `EngineCore/src/rendering/frame_cache.cpp`

### Agent F1

Ownership:

- layer-source tier

Primary files:

- `EngineCore/include/rendering/frame_cache.h`
- `EngineCore/src/rendering/composition_renderer.cpp`

### Agent F2

Ownership:

- post-effect tier

Primary files:

- `EngineCore/include/rendering/frame_cache.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/src/rendering/effect_pass.cpp`

### Agent F3

Ownership:

- invalidation plumbing

Primary files:

- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/src/project/renderer_project_session_project.cpp`
- `EngineCore/src/project/project_document.cpp`

Merge order:

1. F0
2. F1 and F2
3. F3

## Batch G: Composition Cleanup

Plan phase:

- Phase 9

Parallelism:

- low

Main thread owns:

- final orchestration

Goal:

- final composition traversal over explicit layer outputs and minimal render plan

### Agent G0

Ownership:

- main thread only for core orchestration

Primary files:

- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`

### Optional Agent G1

Ownership:

- onion skin cleanup

Primary files:

- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/src/rendering/layer_composite_pass.cpp`

### Optional Agent G2

Ownership:

- preview/export intent integration

Primary files:

- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/src/rendering/renderer.cpp`
- export-related files when they exist

Merge order:

1. G0
2. optional G1/G2

## Fastest Safe Execution Order

Recommended order:

1. Batch A
2. Batch B
3. Batch C
4. Batch D
5. Batch E1
6. Batch E2
7. Batch E3
8. Batch F
9. Batch G

## Unsafe Combinations

Do not run these at the same time:

- Batch D with Batch E2
- Batch D with Batch F
- Batch B before backend contract exists
- Batch C before pool contract exists
- Batch F before cache key schema exists
- Batch G in parallel with unfinished D/E/F architecture work

## Command Intent

When user says:

- "execute Batch A"
  - start descriptor normalization fan-out
- "execute Batch B"
  - first define backend GL state API, then fan out pass migrations
- "execute Batch C"
  - first define pool/readback contracts, then fan out integrations
- "execute Batch D"
  - main thread should mostly implement directly, using explorers only if needed
- "execute Batch E1"
  - split source resolve using the render plan already in place
- "execute Batch E2"
  - define layer contract, then fan out raster/composition implementations
- "execute Batch E3"
  - shrink passes into low-ceremony GPU procedures
- "execute Batch F"
  - define cache schema first, then fan out layer-source/post-effect/invalidation work
- "execute Batch G"
  - final composition cleanup, mostly central

## Notes For Future Agents

- If a batch needs a new file, keep count low.
- Prefer extending existing files over adding noun-taxonomy files.
- If one batch starts inventing framework language, stop and collapse it.
- If a subagent's slice depends on a contract not yet landed, pause that subagent and finish the contract centrally first.
