# Native Renderer Refactor Tracker

Status key:

- `todo`
- `active`
- `done`
- `blocked`

## Phase 0: Plan Freeze

Status: `done`

Goals:

- save concrete repo-level plan
- save tracker
- align future work order around descriptors first

Artifacts:

- [docs/native_renderer_refactor_plan.md](/D:/source/animation_app/docs/native_renderer_refactor_plan.md)
- [docs/native_renderer_refactor_tracker.md](/D:/source/animation_app/docs/native_renderer_refactor_tracker.md)

## Phase 1: GL Resource Descriptor Normalization

Status: `done`

Scope:

- normalize `TextureDesc`, `FramebufferDesc`
- add missing descriptor coverage for buffers, multi-attachment targets, samplers if needed
- make recreate rules explicit per wrapper

Must finish before:

- any real layer renderer refactor
- any new pass family

Primary files:

- `EngineCore/include/rendering/gl/texture_desc.h`
- `EngineCore/include/rendering/gl/framebuffer_desc.h`
- `EngineCore/include/rendering/gl/texture.h`
- `EngineCore/include/rendering/gl/framebuffer.h`
- `EngineCore/include/rendering/gl/texture.h`
- `EngineCore/include/rendering/gl/uniform_buffer.h`
- `EngineCore/include/rendering/gl/mesh.h`

Exit check:

- every long-lived renderer resource has descriptor ownership
- recreate behavior is honest, not implied

## Phase 2: GL State Authority

Status: `done`

Scope:

- introduce backend state authority
- collapse `gl_pass` or absorb it
- stop pass-local raw state toggles in simple passes

Primary files:

- `EngineCore/include/rendering/gl/gl_render_device.h`
- `EngineCore/src/rendering/gl/gl_render_device.cpp`
- `EngineCore/src/rendering/layer_composite_pass.cpp`
- `EngineCore/src/rendering/effect_pass.cpp`
- `EngineCore/src/rendering/present_pass.cpp`
- `EngineCore/src/rendering/brush_tip_preview_pass.cpp`

Exit check:

- new pass code does not call raw `glEnable/glDisable/glBindTexture/glScissor` directly

Follow-on hotspots:

- `RasterPaintPass`
- `ThumbnailRenderer`
- `CompositionRenderer`
- `PaintLayerRuntime`

Closure notes:

- `GlRenderDevice` absorbed the old pass-state helper role
- legacy `Framebuffer::bind` / `bindDefault` / `clear` entrypoints are removed
- remaining GL-heavy workflows no longer represent split public state authority, so they move forward as later-phase cleanup instead of blocking Phase 2 closure

## Phase 3: Render Target And Readback Pools

Status: `todo`

Scope:

- transient render target pool
- readback helper normalization
- remove pass-owned ad hoc scratch allocation where possible

Primary files:

- `EngineCore/include/rendering/render_target_desc.h`
- `EngineCore/src/rendering/frame_cache.cpp`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/src/rendering/renderer_presentation.cpp`
- `EngineCore/src/rendering/thumbnail_renderer.cpp`
- `EngineCore/src/rendering/alpha_bounds_gpu_reducer.cpp`

Exit check:

- intermediate targets acquired by descriptor
- readback path no longer duplicated in many forms

## Phase 4: Minimal Render Graph Core

Status: `todo`

Scope:

- add small internal `RenderPlan` / `RenderNode` IR
- explicit resource reads/writes
- tiny executor only
- no public DSL, no framework sprawl

Primary files:

- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/rendering/render_plan.h` if introduced
- `EngineCore/src/rendering/render_plan.cpp` if introduced

Exit check:

- frame execution can be expressed as explicit nodes over explicit resources
- plan remains low-ceremony and understandable in one pass

## Phase 5: Layer Source Resolve Split

Status: `todo`

Scope:

- separate raster source resolve
- separate precomp source resolve
- preserve current raster/composition kinds only

Primary files:

- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/include/rendering/raster_layer_runtime.h`
- `EngineCore/include/rendering/paint_layer_runtime.h`

Exit check:

- composition traversal asks for sources through explicit small helpers/types

## Phase 6: Layer Render Contracts

Status: `todo`

Scope:

- raster layer renderer
- composition layer renderer
- minimal render contracts only

Primary files:

- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- avoid `layers/*` folder unless file size/responsibility truly requires it
- prefer a small number of focused files

Exit check:

- raster/composition layer rendering goes through explicit per-kind contracts

## Phase 7: Pass Shrink

Status: `todo`

Scope:

- reduce pass classes to GPU procedures
- remove traversal/allocation policy from passes

Primary files:

- `EngineCore/include/rendering/layer_composite_pass.h`
- `EngineCore/include/rendering/effect_pass.h`
- `EngineCore/include/rendering/present_pass.h`
- matching `src/rendering/*.cpp`

Exit check:

- pass classes read like operations, not controllers

## Phase 8: Real Cache Tiers

Status: `todo`

Scope:

- implement real layer-source cache tier
- implement real post-effect cache tier
- keep composition preview tier

Primary files:

- `EngineCore/include/rendering/frame_cache.h`
- `EngineCore/src/rendering/frame_cache.cpp`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/src/rendering/renderer.cpp`

Exit check:

- layer invalidation is no longer composition-wide by default

## Phase 9: Composition Cleanup

Status: `todo`

Scope:

- explicit layer outputs
- composition as orchestrator
- no generic frame graph

Primary files:

- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- layer render system files created in earlier phases

Exit check:

- composition renderer orchestrates layer outputs, effects, and compositing through explicit contracts

## Cross-Phase Guardrails

- Do not add compatibility shims that survive multiple phases.
- Do not add new direct `gl*` calls outside backend/resource code.
- Do not start masks/adjustment architecture before raster/composition layers are clean.
- Do build only the minimal internal render graph in Phase 4.
- Do not turn that render graph into a generic framework, DSL, or node-class taxonomy.
- Prefer a few focused files over a forest of tiny type files.
- If a phase reveals duplicate legacy helpers, delete them instead of aliasing them.

## Notes For Future Agents

- If starting implementation, update phase status before edits.
- If a phase reveals missing prerequisite work, add it above the dependent phase instead of smuggling it in.
- If a change introduces a second ownership path for the same GL state or target lifetime, stop and collapse it before continuing.
