# Native GL Boundary Refactor Plan

## Purpose

This plan narrows low-level OpenGL mechanics behind reusable `rendering/gl`
primitives without flattening real renderer ownership.

Target outcome:

- passes, presentation, and composition code keep semantic render intent
- `rendering/gl` owns repeated low-level mechanics such as readback, blit,
  uniform plumbing, and shared fullscreen-pass execution
- `Renderer`, `CompositionRenderer`, and layer renderers stay focused on
  orchestration, not GL command trivia

This is **not** a plan to force every `gl*` call into `rendering/gl`.

## Current Findings

Outside `rendering/gl`, current raw `gl*` call density is concentrated in a few
mechanical categories:

- uniform lookup and upload: `193` tokens
- framebuffer bind and readback mechanics: `47`+ tokens across bind, pack
  alignment, readback, and blit
- render-state setup duplication: overwrite/blend/viewport/FBO status checks

Hotspot areas:

- `rendering/raster`: `132`
- `rendering/passes`: `47`
- `rendering/composition`: `44`
- `rendering/presentation`: `28`
- `rendering/overlays`: `26`
- `render_debug.cpp`: `43`

Important read of those numbers:

- the count is real
- the architectural problem is smaller than the count
- most debt is repeated GL mechanics, not wrong subsystem ownership

## Architectural Read

Current ownership is partly correct already:

- `CompositionRenderer` mostly orchestrates layer renderers and compositor
- `RasterLayerRenderer` and `CompositionLayerRenderer` already own layer-level
  render decisions
- `RendererPresentation` already owns output/readback policy
- `PresentPass`, `EffectPass`, `LayerCompositePass`, and
  `AlphaBoundsGpuReducer` are legitimate semantic pass owners

The real leak is this:

- semantic owners still perform too much low-level GL setup directly
- identical readback and copy patterns are duplicated
- shader uniform caching and upload are open-coded in each pass
- fullscreen-pass execution is repeated at each call site

## Hard Rules

1. Do not chase "zero raw `gl*` calls outside `rendering/gl`" as the primary metric.
2. Do not build an RHI, render device, render graph, manager tree, or virtual abstraction layer.
3. Keep semantic pass ownership in the existing subsystem where the behavior belongs.
4. Only move repeated low-level mechanics into `rendering/gl`.
5. Leave direct GL in debug/context/bootstrap owners where GL is the actual responsibility.
6. Prefer a few dense primitives over many tiny wrapper files.

## Keep Direct GL Here

These should remain legitimate direct GL owners unless a concrete problem appears:

- `EngineCore/src/rendering/gl/*`
- `EngineCore/src/rendering/render_debug.cpp`
- `EngineCore/src/rendering/renderer_context.cpp`
- performance-critical brush/raster code when the abstraction would only rename
  obvious draw logic

## Target Boundary

Use this mental model:

```text
passes and renderers choose what to render
rendering/gl chooses how repeated GL mechanics are executed
```

Concretely:

- pass code may still choose blend mode, source textures, output target, and
  uniforms
- `rendering/gl` should own reusable mechanics for:
  - framebuffer readback
  - framebuffer blit/copy
  - shared fullscreen pass execution
  - shader uniform lookup and typed upload helpers

## Phase 0: Baseline And Guardrails

Goal:

- lock the intended boundary before code motion starts

Scope:

- adopt this plan as the active GL-boundary refactor plan
- keep `docs/legacy_docs/native_renderer_refactor_plan.md` as the broader
  renderer-ownership plan
- use raw `gl*` grep counts only as a trend metric, not a finish condition

Files to inspect before each phase:

- `EngineCore/include/rendering/gl/*.h`
- `EngineCore/src/rendering/gl/*.cpp`
- `EngineCore/src/rendering/passes/*.cpp`
- `EngineCore/src/rendering/presentation/*.cpp`
- `EngineCore/src/rendering/composition/layer_composite_pass.cpp`
- `EngineCore/src/rendering/raster/raster_paint_pass.cpp`

Exit criteria:

- no phase introduces an RHI-style owner
- no phase moves semantic render policy into `rendering/gl`

## Phase 1: Extract Framebuffer Readback And Copy Primitives

Goal:

- remove duplicated framebuffer bind/readback/blit mechanics

Add:

- `EngineCore/include/rendering/gl/framebuffer_readback.h`
- `EngineCore/src/rendering/gl/framebuffer_readback.cpp`
- `EngineCore/include/rendering/gl/framebuffer_ops.h`
- `EngineCore/src/rendering/gl/framebuffer_ops.cpp`

Suggested responsibilities:

- `FramebufferReadback::readRgba8TopToBottom(...)`
- `FramebufferReadback::readFloatRgbaRect(...)`
- `FramebufferReadback::readFloatRgbaPixel(...)`
- `FramebufferOps::copyColor(...)`
- `FramebufferOps::blitColor(...)`

Initial migrations:

- `EngineCore/src/rendering/presentation/renderer_presentation.cpp`
- `EngineCore/src/rendering/presentation/thumbnail_renderer.cpp`
- `EngineCore/src/rendering/passes/alpha_bounds_gpu_reducer.cpp`
- `EngineCore/src/rendering/composition/composition_compositor.cpp`
- `EngineCore/include/rendering/render_target_utils.h`

Rules:

- keep row-order policy explicit in the API name
- keep `ReadbackBuffer` as a CPU scratch utility unless the new helper makes it
  obsolete cleanly
- do not hide source/destination ownership or dimensions

Exit criteria:

- no duplicated `glBindFramebuffer + glPixelStorei + glReadPixels` sequences in
  presentation code
- no raw `glBlitFramebuffer` left in composition/presentation helpers
- `render_target_utils.h` no longer emits raw GL directly

## Phase 2: Add Real Shader Uniform Primitives

Goal:

- stop open-coding uniform lookup and raw uniform uploads in every pass

Extend `Shader`:

- cached uniform lookup by name
- required uniform fetch with logging
- typed setters by cached location
- optional helper for fixed sampler unit binding after link

Suggested API direction:

```cpp
GLint requireUniform(const char* name, const char* context);
void setInt(GLint location, int value) const;
void setFloat(GLint location, float value) const;
void setVec2(GLint location, float x, float y) const;
void setVec3(GLint location, float x, float y, float z) const;
void setVec4(GLint location, float x, float y, float z, float w) const;
void setMat4(GLint location, const float* matrix) const;
```

First migrations:

- `EngineCore/src/rendering/passes/present_pass.cpp`
- `EngineCore/src/rendering/passes/effect_pass.cpp`
- `EngineCore/src/rendering/composition/layer_composite_pass.cpp`
- `EngineCore/src/rendering/presentation/thumbnail_renderer.cpp`
- `EngineCore/src/rendering/passes/alpha_bounds_gpu_reducer.cpp`

Second-wave migrations:

- `EngineCore/src/rendering/raster/brush_program_set.cpp`
- `EngineCore/src/rendering/raster/raster_paint_pass.cpp`
- `EngineCore/src/rendering/overlays/brush_tip_preview_pass.cpp`

Rules:

- keep semantic uniform structs like `CompositeUniformLocations`
- move lookup and setter mechanics, not domain naming, into `Shader`
- do not replace explicit pass-local uniform fields with string lookups every frame

Exit criteria:

- raw `glGetUniformLocation` disappears from pass and presentation code
- most raw `glUniform*` outside `rendering/gl` are either gone or isolated to
  hot-path raster code pending Phase 4

## Phase 3: Add Shared Fullscreen Pass Execution Helpers

Goal:

- remove repeated target bind, overwrite-state setup, texture bind, and triangle
  draw boilerplate

Add:

- `EngineCore/include/rendering/gl/fullscreen_pass.h`
- `EngineCore/src/rendering/gl/fullscreen_pass.cpp`

Suggested responsibilities:

- bind target framebuffer and viewport
- apply overwrite or requested blend state
- bind one or more textures to fixed units
- execute fullscreen triangle draw

First users:

- `PresentPass`
- `EffectPass`
- `ThumbnailRenderer`
- `AlphaBoundsGpuReducer`
- `BrushTipPreviewPass`

Possible API shape:

```cpp
struct FullscreenPassTextureBinding { GLuint unit; GLenum target; GLuint texture_id; };
bool run_fullscreen_pass(
    const Framebuffer& target,
    const FullscreenPassTextureBinding* bindings,
    std::size_t binding_count,
    BlendMode blend_mode,
    const std::function<void()>& set_uniforms_and_use_shader);
```

Exact signature can differ. Constraint matters more than shape:

- helper owns repeated GL mechanics
- pass still owns shader choice, uniform values, and render semantics

Exit criteria:

- repeated `bindFramebuffer + setOverwriteState + bindTexture2D + draw` blocks
  are collapsed in pass/presentation code
- helper remains small and mechanical, not a mini render graph

## Phase 4: Normalize Presentation-Side GL Ownership

Goal:

- make presentation code own presentation policy only

Scope:

- fold viewport output-FBO recreation and readback through the new GL helpers
- keep `RendererPresentation` responsible for:
  - output size and output FBO lifetime
  - sampling mode
  - transparency background policy
  - present-to-output and present-to-screen sequencing
  - readback contract to Flutter

Files:

- `EngineCore/src/rendering/presentation/renderer_presentation.cpp`
- `EngineCore/src/rendering/presentation/thumbnail_renderer.cpp`
- `EngineCore/include/rendering/presentation/renderer_presentation.h`
- `EngineCore/include/rendering/presentation/thumbnail_renderer.h`

Non-goals:

- do not merge thumbnail rendering into viewport presentation
- do not move thumbnail crop/alpha-bounds policy into `rendering/gl`

Exit criteria:

- presentation files no longer contain low-level readback mechanics
- thumbnail renderer uses shared GL primitives but still owns thumbnail policy

## Phase 5: Shrink Pass-Level GL Boilerplate

Goal:

- keep semantic passes, but strip low-level mechanics from them

Primary targets:

- `EngineCore/src/rendering/passes/present_pass.cpp`
- `EngineCore/src/rendering/passes/effect_pass.cpp`
- `EngineCore/src/rendering/passes/alpha_bounds_gpu_reducer.cpp`
- `EngineCore/src/rendering/composition/layer_composite_pass.cpp`

What should remain in pass code:

- shader source selection
- pass-local uniform fields and semantic names
- blend mode choice
- source/target validity checks
- pass-specific math like destination rects and scissor computation

What should move out:

- sampler binding ceremony
- repeated fullscreen draw ceremony
- direct raw uniform upload mechanics where `Shader` can own them
- repeated FBO status or readback mechanics where shared helpers already exist

Exit criteria:

- pass files read like render intent, not GL ceremony
- `LayerCompositePass` stays a composition primitive, not a generic GL junk drawer

## Phase 6: Raster Hot-Path Cleanup Without Fake Abstraction

Goal:

- reduce low-level GL sprawl in raster code without hiding brush-domain logic

Primary targets:

- `EngineCore/src/rendering/raster/brush_program_set.cpp`
- `EngineCore/src/rendering/raster/raster_paint_pass.cpp`
- `EngineCore/src/rendering/raster/paint_layer_runtime.cpp`

Approach:

- reuse Phase 2 uniform primitives
- reuse Phase 1 blit/readback primitives
- add only tiny missing GL helpers for real repeated state transitions
- keep brush-material selection, projection math, and composite intent in raster

Do not do this:

- do not invent a generic draw-command layer
- do not move brush-domain render logic into `rendering/gl`
- do not hide hot-path state changes behind callback-heavy wrappers

Exit criteria:

- raw uniform churn drops sharply
- raster code still exposes brush behavior clearly
- any remaining direct GL in raster has a performance or clarity reason

## Recommended Implementation Order

Use this order. It gives fast payoff with low risk:

1. Phase 1: framebuffer readback and copy
2. Phase 2: shader uniform primitives
3. Phase 3: fullscreen pass helper
4. Phase 4: presentation cleanup
5. Phase 5: pass cleanup
6. Phase 6: raster cleanup

Why this order:

- readback and blit duplication is isolated and easy to prove correct
- uniform primitives eliminate the biggest token count first
- fullscreen pass helpers then collapse repeated bind/draw ceremony cleanly
- raster comes last because it is the hottest and most coupled path

## Success Metrics

Use these as directional checks:

- `glGetUniformLocation` outside `rendering/gl`: trend toward zero
- raw `glReadPixels` outside `rendering/gl`: trend toward zero
- raw `glBlitFramebuffer` outside `rendering/gl`: trend toward zero
- raw `glBindFramebuffer` in presentation/passes: substantial drop
- pass files become shorter without losing semantic clarity

## Validation Per Phase

After each phase:

1. build native debug + tests
2. run targeted rendering tests if present
3. smoke-check viewport presentation
4. smoke-check thumbnail generation
5. smoke-check layer compositing and raster painting if touched

Native command pattern:

```cmd
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests"
```

## Explicit Non-Goals

- no `RenderDevice`
- no `GpuContextService`
- no manager/factory/registry layer
- no moving semantic passes into `rendering/gl`