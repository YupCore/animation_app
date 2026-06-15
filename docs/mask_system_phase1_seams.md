# Mask System — Phase 1 Seam Map

Phase 1 is contract lock and seam marking. No behavior change. The master plan lives at `docs/mask_system_implementation_plan.md`. This file is the quick read for agents about to touch the right files.

## Contract In One Page

- **Target layer owns an ordered mask stack** (`Layer.masks: List<LayerMaskSlot>`).
- **First supported source kind: Raster.** Composition/Media/Vector slots come later, no second mask schema.
- **Mask apply = layer boundary, not blend mode.** Resolved at the per-layer stage that sits between source rendering and parent composition composite. Reuses existing framebuffer + shader infrastructure.
- **No dedicated `MaskLayer` kind.** A layer used as a mask source is a raster layer that the composition renderer treats as a mask source for the requested frame instead of compositing it as visible content.
- **Snapshot + bridge + UI** read this same contract through existing channels (`EngineLayerSummary`, `EngineCompositionTimeline`, typed `EngineService` methods). No ad hoc channel calls.

If a change seems to encode masks as a parent-composite blend mode, a separate mask document, or a `MaskLayer` kind — stop. Wrong contract.

## Owners And Insertion Points

| Layer | Owner file | Phase that adds behavior here | Notes |
|-------|-----------|------------------------------|-------|
| Native model + persistence | `EngineCore/include/project/layer.h` | Phase 2 (single slot) / Phase 8 (stack) | New `LayerMaskSlot` struct, serialized with `Layer`. No separate mask document. |
| Document helpers + validation | `EngineCore/src/project/project_document.cpp` | Phase 2 / Phase 8 | Add/remove/validate; prevent self-reference; one source ↔ one target in early phases. |
| Snapshot export (read path) | `EngineCore/src/project/renderer_project_session_snapshot.cpp` | Phase 3 / Phase 8 | `getCompositionLayers` + `getCompositionTimeline` are the only read paths. No widget-to-channel calls. |
| Bridge ABI + `EngineService` | `EngineCore/include/engine_api.h`, `EngineCore/src/engine_api.cpp`, `windows/runner/engine_plugin.cpp`, `lib/shared/engine/engine_service.dart` | Phase 4 / Phase 8 | Typed mutation methods. No generic bridge router. |
| Undo/redo | Existing controller flow under `lib/features/timeline/application/` | Phase 5 | Integrates with current action patterns. No duplicate state. |
| Mask-apply render pass | `EngineCore/include/rendering/composition/layer_post_processor.h` (preferred owner) + `EngineCore/src/rendering/composition/layer_post_processor.cpp` | Phase 6 (single) / Phase 9 (stack) | One focused pass adjacent to `LayerPostProcessor`, not logic smeared across `CompositionRenderer`. |
| Frame cache invalidation | `EngineCore/src/rendering/composition/frame_cache_key_builders.cpp` | Phase 6 / Phase 9 | Add mask source revisions + mask order to key. |
| Flutter read model | `lib/shared/engine/engine_layer_snapshot.dart` (and timeline snapshot files) | Phase 3 / Phase 8 | Mirror native summary additions. |
| Flutter UI | `lib/features/timeline/application/timeline_panel_controller.dart` (actions) + `lib/features/timeline/presentation/track_names_panel.dart` (rows) | Phase 7 (single) / Phase 10 (stack) | Mask UI lives in timeline, not right-panel tool properties. |
| Brush "masking" | `lib/features/right_panel/presentation/brush_sections/masking_section.dart`, `lib/shared/engine/brush_settings/brush_masking.dart` | NOT in scope | This is brush-tip masking, not a layer mask. Do not conflate. |

## Seams Already Marked In Code

A future agent should find a `// MASK SYSTEM SEAM` comment at each owner site that points back to this file. The comment block is intentionally tiny and never carries behavior. If a seam comment is missing, the owner file drifted from this map — fix the file or update the map, do not invent a new owner.

## Render Flow Anchor (Phase 6+)

The current per-layer path runs through `CompositionRenderer::renderCompositionToTarget` → `RasterLayerRenderer::renderLayer` → `LayerPostProcessor::process`. The mask-apply stage slots in **after** `LayerPostProcessor::process` returns the final post-process framebuffer and **before** `m_compositor.compositeTexture` is called. The new stage is owned by `LayerPostProcessor` (or a sibling) — not by `CompositionRenderer`. This keeps parent-composite blend modes, frame-cache ownership, and recursion semantics unchanged.

## Non-Goals (Repeated For Discipline)

- No "mask = special blend mode" feature.
- No separate mask project format parallel to layer serialization.
- No dedicated `MaskLayer` kind.
- No generic bridge command router.
- No vector mask in raster-first phases.
- No after-Effects parity on day one.

## Validation Matrix (For Later Phases)

- Flutter: `flutter analyze` + targeted `test/features/timeline` and `test/shared/engine` runs.
- Native: `cmake --preset x64-debug-tests` + `engine_core_tests`, `engine_render_contract_tests`, `engine_gl_low_level_tests`, then `ctest`.
