# Subplan 04: Gaussian Blur Effect Stack And FX UI

## Scope

Implement the first real non-destructive GPU effect: Gaussian Blur. Add effect stack commands, effect properties panel, and FX tab library entry.

## Current Anchors

- `EffectStack` exists on `Layer`.
- `EffectPass` supports only color multiply.
- `CompositionRenderer` already has ping-pong effect-chain execution.
- Right FX panel is a scaffold; right properties panel is brush/tool focused.
- Property address scaffolding includes `LayerEffectParameter`.

## Proposed Additions And Why

- `EffectType::kGaussianBlur`: direct enum value. Needed to serialize/render the new effect.
- `GaussianBlurParams` fields on `Effect` or typed parameter interpretation using existing floats. Since no schema mirrors are allowed, prefer extending `Effect` only when params intentionally differ from existing four floats.
- `EffectId` only if needed for stable keyframe/property addressing after reorder. If added, it solves keyframe identity across effect stack reorder/remove.
- `EffectPass::applyGaussianBlurHorizontal/Vertical` or `applyGaussianBlur`: direct pass methods. Needed because blur is separable two-pass and has shader-specific uniforms.
- `engine_add_layer_effect`, `engine_remove_layer_effect`, `engine_set_layer_effect_enabled`, `engine_set_layer_effect_params`: explicit commands. Needed for UI and future keyframes.
- Dart `EffectSummary`: UI summary for selected layer effect stack. Needed for FX/properties panels.

Do not add `IEffect`, `EffectFactory`, or a generic render graph. Two concrete effect types are not enough to justify polymorphic dispatch.

## Effect Identity And Handoffs

Default decision: add stable effect ids in Phase 1 if remove or reorder ships in this track. Keyframes must not address an effect only by stack index because index changes when effects are removed or reordered.

Effect summaries should expose:

- Effect id, type, display name, enabled state, order index.
- Bounded parameter values used by UI: radius, sigma/strength, quality/iterations if implemented.
- Effect revision and layer render revision contributors.
- Property addresses for keyframable parameters, using effect id plus parameter slot/component.

Track 05 uses effect id/type/parameter revision in post-effect cache keys. Track 08 uses the property addresses published here and must preserve behavior when the effect stack order changes.

## Phase 1: Native Effect Commands And IDs

- Apply the identity decision above: add stable effect ids before durable UI work if remove/reorder is included.
- Add native commands for add/remove/reorder/enable/set params on active or selected layer.
- Revisions: effect stack revision plus layer render/content revision and composition render revision.
- Add tests for stack mutation, serialization, revision changes, and cache invalidation.

Exit:

- Native layer effect stack can be edited without Flutter.

## Phase 2: Gaussian Blur GL Pass

- Add separable Gaussian blur shader(s): horizontal and vertical offsets.
- Use existing fullscreen triangle and effect ping-pong targets.
- Set explicit GL state via `gl_pass`.
- Radius/sigma/quality controls must be bounded. Start with small kernel or multi-pass approximation, not unbounded loops.
- Add WGL effect test with a bright pixel/edge proving blur spreads energy and respects disabled state.

Exit:

- Gaussian Blur renders in composition effect chain and saves/loads.

## Phase 3: FX Tab Library

- Replace FX scaffold with dense library list.
- Start with one item: Gaussian Blur.
- Drag/drop can be deferred; include click/add-to-selected-layer first.
- Disable add when no suitable layer selected.

Exit:

- User can add Gaussian Blur from FX tab.

## Phase 4: Effect Properties UI

- Add selected-layer effect stack view in properties/right panel or FX panel.
- Controls: enabled toggle, radius, sigma/strength, iterations/quality if implemented, remove.
- Keep slider drag drafts local/debounced; commit native state on release/submit.
- Use `.select(...)` in rows so one parameter edit does not rebuild full right sidebar.

Exit:

- User can edit Gaussian Blur and viewport updates.

## Phase 5: Cache And Keyframe Hooks

- Ensure effect params and effect id/revision are in frame cache keys.
- Publish effect parameter property addresses for keyframe subplan.
- Do not implement full keyframes here.

Exit:

- Effect edits invalidate preview; property addresses are stable enough for subplan 08.

## Validation

- Native effect stack tests.
- WGL Gaussian Blur pass test.
- Flutter FX/properties tests.
- Integrated smoke: add Gaussian Blur to paint or raster source layer, save, load, verify effect remains.
