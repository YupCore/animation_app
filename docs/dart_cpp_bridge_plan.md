# Dart / C++ Bridge Plan

This plan is for turning the current bridge from "it works if nobody looks at it too hard" into a reusable, fast communication layer.

## Current Verdict

The bridge has the right broad ownership idea, but the actual implementation is still early scaffolding:

- Pointer input crosses as a Dart map per event, through `MethodChannel`, then becomes a heap-allocated `std::function` task. That is garbage for a brush engine hot path.
- Pixels cross through `glReadPixels`, a scratch flip buffer, a back buffer, a presentation buffer, then Flutter texture callback ownership. Correct enough for early Windows, not acceptable as the long-term viewport path.
- Brush settings use MessagePack, but native immediately turns it into `nlohmann::json`. That is not a lean binary bridge; it is a binary wrapper around dynamic JSON churn.
- `EngineResponse` calls binary bytes `json_payload`, and `engine_post_command` takes `const char* json_command`. Names this wrong should not survive. They lie to every future maintainer.
- `Renderer::handleCommand` owns command serialization, preset listing, and bridge payload parsing. Renderer is already too fat; this makes it fatter for no good reason.
- Dart maps viewport pointer positions to canvas space, then native maps the received coordinates from viewport space to canvas space again. This only behaves because current engine output size happens to match canvas size. That is a hidden coordinate contract bug waiting to become expensive.
- Save/load and engine commands mostly report "success" shape instead of detailed native failure. A creative tool cannot build reliable project IO on vague status codes and swallowed exceptions.

## Target Shape

Use separate lanes. One bridge abstraction for everything would be fake architecture and slow architecture.

```text
Flutter editor state/controllers
  -> EngineService / narrow bridge clients
  -> lane A: lifecycle + slow semantic commands
  -> lane B: low-rate state patches
  -> lane C: high-rate pointer/input batches
  -> lane D: native-owned viewport presentation
  -> Windows host glue / future platform host glue
  -> EngineCore C ABI
  -> renderer, canvas, brush, assets
```

### Lane A: Slow Commands

Keep boring commands explicit:

- `init`
- `shutdown`
- `resizeOutput`
- `saveProject`
- `loadProject`
- `listBrushPresets`
- `loadBrushPreset`

MethodChannel is fine here until it is proven painful. These calls are low volume, awaitable, and need human-readable errors.

### Lane B: State Patches

Do not build an arbitrary cross-language "virtual map". That would become a second dynamic runtime with worse debugging.

Use schema-backed patches:

- Domain id: brush, layer, timeline, effect, project settings.
- Object id: optional for repeated objects such as layers or keyframes.
- Revision: monotonically increasing per domain/object.
- Ops: field id plus typed value.
- Ack: applied revision or explicit failure.

Changed fields only cross the bridge. Full snapshots remain only for initialization, recovery, preset load, and tests.

### Lane C: Input Fast Lane

Pointer input must be compact, ordered, and close to native:

- Down/up/cancel are reliable.
- Move events may be coalesced when backlog grows.
- Batches preserve stroke lifecycle ordering.
- Payload is binary and typed, not a map.
- Native receives pointer id, phase, kind, canvas/output coordinate space, buttons, pressure, tilt, modifiers, timestamp.

First implementation can still travel through the Windows plugin. The important part is to stop shipping a Dart map per move.

### Lane D: Presentation

Pixels must stay native-owned.

CPU presentation is the chosen baseline for now:

- Render FBO stays native.
- Dart never receives pixel buffers.
- Flutter only receives texture handles / texture ids.
- Current Windows host already uses a render-thread back buffer and a presentation buffer, so Flutter is served a stable CPU buffer while the render thread prepares the next frame.
- This is still CPU readback, not zero-copy GPU presentation: `glReadPixels` fills CPU memory, rows are flipped/copied, then presentation memory is copied for Flutter.
- Keep this CPU path as production architecture unless hard measurements prove it cannot meet editor needs.
- Do not move to native child surfaces or GPU texture sharing by default. That creates platform, clipping, overlay, resize, focus, sync, and lifetime problems that are not worth buying before the CPU path is exhausted.
- Optimize the CPU path aggressively first: async PBO readback, bounded buffers, fewer CPU copies, and no unnecessary row-flip churn.

## Binary Patch Format

Use a small custom binary format for Lane B and Lane C. MessagePack does not buy enough here. It still gives dynamic maps, string keys, decoder behavior, and C++ JSON conversion unless everyone stays disciplined. Everyone will not.

Baseline packet:

```text
BridgePacketHeader
  u32 magic        // 'AABR'
  u16 version      // starts at 1
  u16 kind         // patch, input_batch, response
  u32 sequence
  u32 payload_size
```

Patch payload:

```text
StatePatch
  u16 domain
  u16 flags
  u64 object_id
  u64 base_revision
  u64 next_revision
  u16 op_count

PatchOp repeated op_count
  u16 field_id
  u8  value_type
  u8  flags
  value bytes, aligned to 4
```

Do not add compression here. If tiny brush patches need compression, the design already failed.

## Field IDs

Start manual. Generate only when two or more domains make manual sync annoying.

Example brush field ids:

```text
1    brush.name
2    brush.blend_mode
3    brush.type
10   brush.size.base_value
11   brush.size.source
12   brush.size.min_factor
13   brush.size.curve
20   brush.opacity.base_value
21   brush.opacity.source
40   brush.color.rgba_f32
50   brush.spacing.base_value
80   brush.masking.enabled
120  brush.airbrush.enabled
121  brush.airbrush.rate
```

Nested structs should not be blindly resent. A slider changing `brush.size.base_value` should not serialize the whole `BrushSettings` object like it does now.

## Dirty Commit Model

Dart controllers should separate draft, commit, and native sync:

- Local UI draft: drag/text/hover state stays local.
- Editor commit: Riverpod state changes once the editor state actually changes.
- Native patch: bridge sends only fields changed by that commit.
- Live preview: optional throttled/coalesced patch stream, marked preview, never confused with saved project state.

Brush settings need a small dirty journal:

```text
old BrushSettings
new BrushSettings
  -> BrushSettingsDiff
  -> PatchBuilder(domain: brush)
  -> sendPatch()
  -> ack revision
```

Do not compare maps. Compare typed fields. Map comparison here is just cowardice with extra allocations.

## Native Apply Model

Native should apply patch ops to CPU state and mark exact dirty areas:

- Color changed: update brush color state and relevant UBO dirty bit.
- Size base changed: update brush parameter only.
- Brush tip URI changed: queue asset load, not immediate render-thread file IO.
- Mask settings changed: mark brush material/mask resources dirty.
- Preset loaded: full snapshot or native preset command, then Dart reloads/receives snapshot.

Do not rebuild the whole brush runtime for one scalar unless the scalar genuinely invalidates the whole runtime.

## Phase 0: Baseline And Terms

Goal: stop designing over vague words.

Tasks:

- Write down coordinate spaces: Flutter viewport local, canvas/document pixels, engine output pixels, device pixels.
- Rename planned semantics before coding: `resizeOutput` versus future `resizeDocument`.
- Add bridge metric hooks: pointer events per second, input queue depth, bytes per state command, render readback milliseconds, buffer copy bytes per frame.
- Add one debug log category for bridge transport.

Exit criteria:

- Current behavior still works.
- Metrics can prove whether future changes improve anything.
- Coordinate-space contract is documented and tested.

## Phase 1: Clean Existing Bridge Without Changing Transport

Goal: remove lies and hidden failure from current code before optimizing it.

Tasks:

- Rename ABI fields: `json_payload` -> `payload`, `json_command` -> `payload`.
- Add `EngineStatus` enum and use it consistently.
- Make `engine_resize`, `engine_save`, `engine_load`, and command calls return status.
- Add `engine_last_error` or explicit error buffers for failure details.
- Add `size` or `version` fields to ABI structs that will evolve, especially pointer events.
- Fix coordinate contract: either Dart sends canvas coordinates and native stops remapping, or Dart sends output coordinates plus transform. Pick one. Do not keep both.
- Move command payload parsing out of `Renderer` if the extracted code deletes bridge/serialization responsibility from the renderer. Keep it focused; no new command-bus religion.

Exit criteria:

- Existing tests pass.
- Save/load do not update Dart state on native failure.
- Pointer coordinate tests cover zoom/pan and non-1920x1080 output.
- Renderer no longer needs to know live bridge serialization details.

## Phase 2: Brush Patch Lane

Goal: stop resending full `BrushSettings` blobs.

Tasks:

- Add `BrushFieldId` constants in Dart and C++.
- Add `BrushSettingsDiff` in Dart using typed comparisons.
- Add `PatchBuilder` for brush only.
- Add `engine_apply_state_patch` C ABI entrypoint.
- Add native brush patch decoder and typed apply functions.
- Keep `brushSettingsGet` full snapshot for initialization and recovery.
- Keep preset loading as slow semantic command.
- Remove Dart MessagePack from live brush apply path.

Exit criteria:

- Changing one slider sends one field op.
- Changing color sends one color op.
- Preset load still works.
- Full brush settings MessagePack is no longer the normal live update path.

## Phase 3: Input Fast Lane

Goal: pointer traffic stops being map spam.

Tasks:

- Add binary `EnginePointerEventV1` with pointer id, phase, kind, buttons, pressure, tilt, timestamp, coordinate space.
- Add Dart-side input batcher:
  - flush at frame/timer boundary,
  - flush immediately on down/up/cancel,
  - coalesce move events for same pointer when backlog exists.
- Add native input queue with fixed-capacity ring or deque policy.
- Drop only move events, never down/up/cancel.
- Add counters for dropped/coalesced moves.

Exit criteria:

- Brush stroke lifecycle remains correct under fast pointer movement.
- Queue depth is bounded.
- MethodChannel map path is gone for pointer moves.

## Phase 4: CPU Presentation Optimization

Goal: maximize the current CPU texture path before considering platform-specific GPU sharing.

Tasks:

- Measure current `glReadPixels` plus scratch flip plus `back_buf_` to `pres_buf_` copy cost at 1080p, 1440p, and 4K.
- Keep the existing host-side two-buffer setup for now:
  - `back_buf_`: render thread writes completed readback frame.
  - `pres_buf_`: Flutter raster thread reads stable presentation frame.
- Implement asynchronous PBO readback in the renderer/host path:
  - submit `glReadPixels` into a pixel pack buffer,
  - consume/map the previous completed PBO one frame later,
  - never block the render thread waiting for the just-submitted readback unless shutdown/resize requires it.
- Keep PBO count small and explicit. Start with two PBOs; move to three only if measurements show two is still stalling.
- Fix vertical orientation without per-frame CPU row-flip churn:
  - prefer rendering/flipping in a shader/pass so readback memory is already display-oriented, or
  - render the final presentation FBO with inverted UVs, or
  - only keep CPU row flipping as fallback while proving the GPU-side flip path.
- Avoid per-frame vector allocation or resize on the hot path. Resize buffers only on viewport resize.
- Keep resize presentation rule: old frame remains valid until new resized frame is ready.
- Do not prototype Windows GPU texture sharing in this phase. That is a separate benchmark branch only after the optimized CPU path has real numbers.

Exit criteria:

- Flutter still displays a native texture.
- CPU path has before/after timings for readback, map/copy, and total presentation cost.
- Hot path has bounded buffers and no avoidable per-frame allocation.
- Display orientation is correct without routine CPU row flipping, unless measurement proves the fallback is cheaper.
- Downstream Flutter behavior stays boring: `Texture` remains a normal widget that can be panned, zoomed, clipped, and overlaid by Flutter.

## Phase 5: Slow Command Discipline

Goal: slow commands stay clean instead of becoming a generic command sewer.

Tasks:

- Replace generic `engineCommand(type, payload)` public Dart API with typed bridge clients where practical.
- Keep MethodChannel maps only at host boundary, parsed immediately.
- Add explicit request/response types for project IO and preset operations.
- Add async operation ids only when native work becomes genuinely long-running or cancellable.
- Add bridge tests for invalid args, native status failures, and malformed responses.

Exit criteria:

- UI/application code does not know transport packet shapes.
- Host glue does not pass unvalidated maps deeper.
- Native failures carry enough detail to show a useful editor error.

## Phase 6: More State Domains, Only After Brush Works

Goal: reuse patch logic without inventing a fake universal runtime.

Add domains in this order:

1. Layer scalar state: visibility, opacity, blend mode, selection.
2. Timeline/keyframe scalar state.
3. Effects parameters.
4. Project/document settings.

Rules:

- Every domain gets a field id table and tests.
- Full snapshot exists for recovery.
- Patch apply is typed.
- Code generation is allowed only when manual field tables become proven duplication.

## Phase 7: Delete Old Bridge Trash

Goal: remove transitional junk instead of leaving two architectures.

Tasks:

- Remove `msgpack_codec` from Dart if no live Dart path uses it.
- Keep native MessagePack only for brush preset/project storage if it remains useful there.
- Delete generic command comments claiming MessagePack is the engine communication strategy.
- Delete dead full-settings apply path once patch path is stable.
- Rename files/classes that still imply JSON when they carry binary.

Exit criteria:

- Live state bridge is patch-based.
- Slow command bridge is semantic and typed.
- Input bridge is batched/binary.
- Presentation path is native-owned.
- MessagePack, if still present, is storage format only, not bridge dogma.

## Non-Negotiables

- No random widget calls platform channels.
- No `Map<String, dynamic>` as the native command model.
- No string keys in hot-path bridge payloads.
- No C++ JSON parsing for interactive state changes.
- No Dart ownership of viewport pixels.
- No generic command bus unless it deletes real duplicated dispatch code.
- No silent `catch (...)` that turns native failure into mystery status.
- No coordinate-space guessing. Every packet says what space it uses.

## Validation

After Phase 1:

```bash
flutter analyze
flutter test -r compact test/shared/engine test/features/viewport
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"
```

After Phase 3:

- Add synthetic pointer flood test.
- Assert down/up/cancel are never dropped.
- Assert move coalescing is visible in counters.

After Phase 4:

- Capture frame timing before/after.
- Verify resize does not return null texture frames just because resize is in progress.
- Verify 1080p and 4K viewport paths do not allocate every frame beyond bounded buffers.
- Verify PBO path does not block on the just-submitted frame during normal rendering.
- Verify flipped display output matches the old CPU row-flip output.

## Immediate Next Work

Start with Phase 1. Do not jump straight to a shiny binary protocol while names still lie, statuses are vague, and coordinate spaces are broken. That would just make the mess faster and harder to debug.
