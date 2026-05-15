# Phase 04: Composition, Effects, And Cache Pipeline

Goal: make layer traversal, effect execution, onion skin, and cache use DAG-ready without building a full generic render graph.

Before starting, read the master plan, `docs/native_core_streamline_progress.md`, and `docs/native_core_streamline_audit.md`. Do not start if the audit does not exist.

## Scope

- Split non-GL layer/time resolve from GL composition submission.
- Add a small layer render source result that can currently hold paint layer framebuffers and later image/video/text/shape/vector sources.
- Make render source identity include the resolved payload/frame identity for paint layers, not only the layer id. Onion-skin and future exposure timelines depend on this.
- Shape the frame evaluation flow as source resolve, mask hook, effect chain, adjustment-layer hook, composite.
- Move effect ping-pong logic out of `CompositionRenderer::applyLayerEffectStack` into a direct effect chain executor.
- Define cache tiers in code comments or data names before implementing more storage: layer source, post-effect layer, composition preview, export.
- Do not broaden cache keys until the runtime payload identity from Phase 03 and Phase 05 is available. Whole-composition cache can stay coarse during this phase if exact payload/effect/mask revision owners are not ready.
- Keep only the current composition cache implemented unless a test needs another tier.
- Keep pass entrypoints typed. Do not introduce `IRenderPass`; revisit only after masks, several effects, and a non-raster source exist.
- Add adjustment layer traversal seams, but do not implement behavior beyond clearly skipping/deferred handling if needed.

## Candidate Files

- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/project/effect.h`
- `EngineCore/include/rendering/effect_pass.h`
- `EngineCore/src/rendering/effect_pass.cpp`
- `EngineCore/include/rendering/frame_cache.h`
- `EngineCore/src/rendering/frame_cache.cpp`

## Defer

- Full render graph.
- Virtual effect hierarchy.
- Multiple cache tiers without clear invalidation tests.
- Real adjustment layer semantics.
- Tiled cache storage.

## Tests

- `composition_renderer_test.cpp`
- `effect_stack_test.cpp`
- `frame_cache_test.cpp`
- WGL layer composite, effect, cache hit/invalidation, onion skin tests.

## Exit Criteria

- Composition render flow reads as resolve source, apply effects, composite, overlay onion skin.
- Effect chain code can accept a second effect without duplicating ping-pong boilerplate.
- Cache key/invalidation language is ready for layer/effect tiers.
- Render source data can describe non-paint sources later without changing layer traversal.
- Render source data can distinguish canonical layer payloads from exposed frame payloads.
- Media source render results and paint edit payloads remain separate inputs to the render plan.
