# Subplan 08: Keyframe Editor

## Scope

Add keyframe data model, timeline/keyframe UI, evaluation, and editing for layer transform/opacity and Gaussian Blur parameters. This is the largest feature after cache work.

## Current Anchors

- `PropertyAddress` scaffolding exists with domains for layer transform, opacity, effect parameter, mask parameter, and paint payload content.
- Timeline active frame and layer/effect selection should exist after earlier subplans.
- Effect IDs should be added in the Gaussian Blur subplan if remove/reorder ships there, so parameter identity stays stable across stack changes.

## Proposed Additions And Why

- `Keyframe` struct: frame, value components, interpolation, easing handles if implemented. Needed durable animation data.
- `PropertyAnimationTrack` or direct vector on composition/layer/effect: owns keyframes for one property address. Needed to keep per-property keyframes contiguous and easy to evaluate.
- `AnimationEvaluation` helper functions: evaluate property value at frame. Needed because rendering and UI both need deterministic interpolation.
- `engine_set_keyframe`, `engine_delete_keyframe`, `engine_move_keyframe`, `engine_set_keyframe_interpolation`: explicit commands. Needed for editor operations.
- `KeyframeSummary` Dart value: UI lane markers and selected keyframe fields. Needed for timeline editor.

No generic node graph, no expression system, no undo framework in this subplan.

## Property Identity And Evaluation Contract

Keyframes must attach to stable property identity:

- Layer transform/opacity: layer id plus property/component.
- Gaussian Blur params: layer id plus stable effect id plus parameter/component.
- Future mask/paint properties: use existing `PropertyAddress` domains only when the owning feature exposes stable ids and revision rules.

Evaluation order:

1. Load static project/layer/effect values.
2. Evaluate keyframed properties for active frame.
3. Apply evaluated layer transform/opacity before source/effect/composite state is built.
4. Apply evaluated effect params before effect cache key lookup and effect pass execution.
5. Include animation track revision and active frame in relevant cache keys.

UI contract: editing a keyed value updates that keyframe; editing an unkeyed value changes the static property unless visible auto-key mode is enabled. This prevents hidden keyframe creation.

## Phase 1: Data Model

- Add keyframe storage to the actual owning structs, not a serialization mirror.
- Start with scalar/vector float properties: position x/y, scale x/y, rotation, opacity, Gaussian Blur radius/sigma.
- Property address must include enough identity for effect params, probably effect id plus param slot/component.
- Add serialize functions in-place.

Exit:

- Project IO round-trips keyframes and property addresses.

## Phase 2: Evaluation

- Add pure C++ evaluation functions for linear and hold interpolation first.
- Add ease in/out/in-out if the editor UI will expose them in this phase.
- Apply evaluated values during composition render source resolve before build composite state/effect params.
- Revisions/cache keys must include animation track revision and active frame.

Exit:

- Scrubbing active frame changes layer transform/opacity/effect params from keyframes.

## Phase 3: Native Commands And Summary

- Add keyframe mutation commands.
- Add query summary for selected layer/property lanes.
- Validate invalid property addresses, duplicate frames, frame bounds, and component counts.
- Mutations update affected layer/effect/composition revisions.

Exit:

- Native tests can create/move/delete/evaluate keyframes through commands.

## Phase 4: Timeline Keyframe UI

- Add keyframe lanes under selected layer or expanded layer row.
- Show diamonds at frames, selected keyframe, add/remove buttons, and frame/value editing.
- Keep drag drafts local; commit on drop.
- Avoid broad rebuilds: lane widgets watch selected layer/keyframe subset.

Exit:

- User can add/move/delete keyframes in timeline.

## Phase 5: Properties Integration

- Add keyframe toggles/buttons next to transform, opacity, and Gaussian Blur controls.
- Editing a property at a keyed frame updates the keyframe value; editing at an unkeyed frame either changes static value or creates keyframe via explicit toggle.
- Do not auto-key silently unless an auto-key mode is added and visible.

Exit:

- Properties and timeline stay in sync.

## Phase 6: Easing/Graph Minimum

- Add interpolation choice: hold, linear, ease in, ease out, ease in-out.
- A full curve editor can be deferred, but data model should not block it.
- If curve handles are added, test monotonic/frame order behavior.

Exit:

- Basic motion does not look robotic and saved projects preserve easing.

## Validation

- Native pure evaluation tests.
- Native command/project IO tests.
- Flutter timeline keyframe widget tests.
- WGL/integration: animated opacity/blur changes across frames and cache invalidates correctly.
