# Undo/Redo System Cleanup Refactor

## Context

The undo/redo system has accumulated two layers of duplication that have no value:

**Dart side** — small but pure ceremony:

1. `lib/features/timeline/application/history/timeline_native_undo_token_history.dart` is a **3-line re-export shim** that only re-exports `releaseNativeUndoTokenBestEffort` from `editor_shell/application/native_undo_token_history.dart`. It exists so timeline code can avoid an `editor_shell` import. No logic, no types, no state.
2. `_releaseNativeUndoTokenBestEffort` defined privately in `lib/features/editor_shell/application/editor_project_session_controller.dart:406` is a verbatim duplicate of the public `releaseNativeUndoTokenBestEffort`, only differing in taking a `Ref` instead of an `EngineService`.
3. The `lib/features/timeline/application/history/` directory is otherwise empty — it exists purely to host the shim.

**Native side** — the big one. `RendererProjectSession` runs **two parallel undo histories** with zero shared state:

| Aspect | System A (brush stroke) | System B (document/structural) |
|---|---|---|
| Storage | `m_brushStrokeHistory` (`unordered_map<u64, BrushStrokeHistoryEntry>`) | `m_nativeUndoEntries` (`unordered_map<u64, NativeUndoEntry>`) |
| Pending slot | `m_pendingBrushStrokeUndoToken` (single-slot) | none |
| Counters | `m_nextBrushStrokeHistoryId/Generation` | `m_nextNativeUndoEntryId/Generation` |
| Token magic | `"BSHT"` (0x54534842) | `"UNDO"` (0x4f444e55) |
| Token size | 24 B | 28 B |
| Codec | `encode_undo_token` / `decode_undo_token` | `encode_undo_token_with_kind` / `decode_undo_token_with_kind` |
| Captures | per-tile before/after `Framebuffer`s | full `ProjectDocument` clone + optional pixel payloads |
| Producer | `captureCommittedBrushStrokeUndo` | `captureStructuralTimelineUndoToken` / `capturePixelRuntimeUndoToken` |
| Consumer | `undoBrushStroke` / `redoBrushStroke` | `applyNativeUndoToken` |
| Release | `releaseBrushStrokeUndoSnapshot` | `releaseNativeUndoToken` |
| Clear site | `clearBrushStrokeHistory()` (project.cpp:880, io_payloads.cpp:251) | `clearNativeUndoStore()` (project.cpp:881, io_payloads.cpp:252) |
| Non-mutating sub-commands | `CONSUME_BRUSH_STROKE_UNDO`, `RELEASE_BRUSH_STROKE_UNDO` | `RELEASE_NATIVE_UNDO_TOKEN` |

17 distinct C ABI `EngineCommandType` enum entries exist for undo (`deleteLayerForUndo`, `restoreUndoSnapshot`, `consumeBrushStrokeUndo`, `undoBrushStroke`, `releaseNativeUndoToken`, `captureStructuralUndoToken`, etc. — enum values 24–34, 39–43, 53 in `EngineCore/include/engine_api.h`). All routed through the same `EngineCommandHandler::handle` switch.

The two systems target different data (per-tile framebuffer diff vs full document clone) and serve different code paths, so the **data** cannot merge. But the **infrastructure** is duplicated: id+gen counters, map storage, release lifecycle, command classification, clear hooks, token codec. The data is the only legitimate difference; everything else is ceremony.

This refactor: delete the Dart shim/duplicate, and collapse the native infrastructure into one store. Per-AGENTS.md early-stage bias, this is a clean-slate pass, not a compatibility-preservation pass.

## Recommended Approach

### Part 1 — Dart cleanup (low risk, immediate)

**1a. Delete the timeline re-export shim and its directory.**

- Delete `lib/features/timeline/application/history/timeline_native_undo_token_history.dart`.
- Delete the test `test/features/timeline/application/history/timeline_native_undo_token_history_test.dart` (it only tests the re-exported symbol).
- Remove the `history/` directory under both `lib/features/timeline/application/` and `test/features/timeline/application/`.
- Update imports at the four consumers to point at the editor_shell file directly:
  - `lib/features/timeline/application/timeline_panel_controller.dart:8`
  - `lib/features/timeline/application/timeline_panel_layer_actions.dart` (lines 168, 200, 376, 393 via controller parts)
  - `lib/features/timeline/application/raster_cels/timeline_panel_raster_cel_actions.dart` (lines 405, 522, 602)

**1b. Delete the private duplicate in `editor_project_session_controller.dart`.**

- Remove `_releaseNativeUndoTokenBestEffort` (line 406).
- Update the four callsites (lines 101, 130, 307, 319) to use the public `releaseNativeUndoTokenBestEffort` from `native_undo_token_history.dart`. The caller already has access to the `Ref`; switch the calls to use the public helper (it accepts an `EngineService`, which is reachable via `ref.read(engineServiceProvider.notifier)`).
- Add the public `native_undo_token_history.dart` import to `editor_project_session_controller.dart`.

**No Dart API changes.** Only file removal, import rewiring, and one private fn deletion.

### Part 2 — Native infrastructure unification (high leverage, focused)

The data shapes (`BrushStrokeHistoryEntry` vs `NativeUndoEntry`) stay separate — they capture genuinely different things. Everything else collapses.

**2a. Single undo store in `RendererProjectSession`.**

In `EngineCore/include/project/renderer_project_session.h`:
- Replace `m_brushStrokeHistory` + `m_nativeUndoEntries` with one `m_undoEntries: unordered_map<uint64_t, RendererUndoEntry>`.
- Keep `m_pendingBrushStrokeUndoToken` (rename to `m_lastBrushStrokeToken` for clarity) as a brush-stroke-specific cache — see §2c.
- Replace the two id+gen counter pairs with one `m_nextUndoEntryId` + `m_nextUndoEntryGeneration`.
- Define `RendererUndoEntry`:
  ```cpp
  struct RendererUndoEntry {
      std::uint64_t id = 0u;
      std::uint64_t generation = 0u;
      NativeUndoEntryKind kind = NativeUndoEntryKind::StructuralTimeline;  // extended with BrushStroke = 3
      std::optional<BrushStrokeHistoryEntry> stroke;       // populated for kind == BrushStroke
      std::optional<NativeUndoEntry> document;             // populated for kind == StructuralTimeline / PixelRuntime
  };
  ```
- Extend `NativeUndoEntryKind` with `BrushStroke = 3u`.
- Keep the existing `BrushStrokeHistoryEntry` and `NativeUndoEntry` structs as-is (the captured data shapes stay separate).

**2b. Single token codec in `undo_transport.h`.**

- Delete `encode_undo_token` / `decode_undo_token` (24-byte, no kind).
- Keep only `encode_undo_token_with_kind` / `decode_undo_token_with_kind` (28-byte, with kind).
- All tokens now carry `kind`. The brush stroke producer writes `kind = BrushStroke`; the document producer writes `kind = StructuralTimeline` or `PixelRuntime`.
- Bump `kUndoTokenWithKindSize` callers in `renderer_project_session_brush_history.cpp` and `renderer_project_session_commands.cpp` to use the unified encoder. Drop the `kUndoTokenSize` constant.

**2c. Keep the pending-slot pattern, scoped to brush strokes.**

Verified semantics by reading `consumeBrushStrokeUndoSnapshot` (`renderer_project_session_brush_history.cpp:113-122`): consume *moves the cached token out of the pending slot* but **the entry stays in the map** keyed by id. Flutter receives the token, records it on its undo stack, and later replays it via `undo`/`redo`/`release`, all of which decode the token back to the id and look up the entry by id. The pending slot exists because Flutter does not know the id after a stroke commit — native pushes the token into the slot so Flutter can `consume` it. Document undo entries are returned synchronously to the producer command (e.g. `deleteLayerForUndo` returns the token in its response payload), so they do not need a pending slot.

Conclusion: the pending slot is a **brush-stroke-specific optimization**, not a duplicate to collapse. Keep it as `m_lastBrushStrokeToken: vector<uint8_t>` next to the unified map.

- Remove `release_pending_brush_stroke_entry`'s use of magic/version constants (now handled by `decode_undo_token_with_kind` with `kind = BrushStroke`).
- `consumeBrushStrokeUndoSnapshot` continues to move the token out of `m_lastBrushStrokeToken`; the entry remains in `m_undoEntries` until release.
- `captureCommittedBrushStrokeUndo` continues to evict the prior pending entry from `m_undoEntries` (no behavior change — Flutter never consumed/released it).

**2d. Collapse release paths.**

- One public `releaseUndoEntry(token_payload)` on `RendererProjectSession`. The two `EngineInstance` pass-throughs (`releaseNativeUndoToken`, `releaseBrushStrokeUndoSnapshot`) decode the token's kind and dispatch into the same release method. Their public signatures stay so `EngineCommandHandler` call sites don't change.
- `applyProjectDocumentForUndo` stays as a public helper (still the deep-restore path used by `applyNativeUndoToken` and by `duplicateDrawingForUndo`'s rollback).
- `shutdown()` calls one `m_undoEntries.clear()` instead of two maps (still clears `m_lastBrushStrokeToken` separately).
- `renderer_project_session_project.cpp:880-881` and `renderer_project_session_io_payloads.cpp:251-252` collapse to one `clearUndoStore()` call (still resets `m_lastBrushStrokeToken`).

**2e. EngineInstance pass-throughs collapse.**

- One `bool applyUndoEntry(token_payload, restore_before_state)` and one `bool releaseUndoEntry(token_payload)` on `RendererProjectSession`. The two `EngineInstance` pass-throughs (`applyNativeUndoToken`, `releaseNativeUndoToken`) become thin shims that decode the token's kind and dispatch into the same apply/release methods.
- Stroke-specific `EngineInstance` pass-throughs (`undoBrushStroke`, `redoBrushStroke`, `consumeBrushStrokeUndoSnapshot`, `releaseBrushStrokeUndoSnapshot`) keep their signatures; internally they decode the kind and route to the same `applyUndoEntry` / `releaseUndoEntry` paths. Their public contracts are unchanged so `EngineCommandHandler` call sites don't change.
- `captureCommittedBrushStrokeUndo` stays as an internal-only helper (already internal).

**2f. EngineCommandHandler dispatch stays the same on the wire.**

The 17 C ABI command numbers stay (`ENGINE_COMMAND_UNDO_BRUSH_STROKE = 32`, `ENGINE_COMMAND_RELEASE_NATIVE_UNDO_TOKEN = 43`, etc.). Flutter-visible command surface does not change. The dispatcher's switch cases remain identical — each case calls into the appropriate `EngineInstance` pass-through, which now routes through the unified store internally. (Internal cleanup, not a public API change.)

**2g. `IsDocumentMutatingCommand` stays the same.**

The classification of `CONSUME_BRUSH_STROKE_UNDO`, `RELEASE_BRUSH_STROKE_UNDO`, `RELEASE_NATIVE_UNDO_TOKEN` as non-mutating still applies — these are now all the same `releaseUndoEntry` family underneath.

**2h. Flutter `EngineService` stays the same.**

`lib/shared/engine/engine_service.dart` method signatures are unchanged. The Dart `EngineService` still has separate `releaseNativeUndoToken` / `releaseBrushStrokeUndo` / `undoBrushStroke` / `redoBrushStroke` methods — they continue to call distinct C ABI commands. No Flutter-visible API change.

### Part 3 — Tests (update, don't preserve)

- `EngineCore/tests/engine_command_test.cpp`:
  - `BrushStrokeUndoCommandsUseOpaquePayloads` (line 860) — assert token is 28 bytes (was 24). Update magic check to `BSHT` is no longer valid; assert the new `kind = BrushStroke` field.
  - `UndoSnapshotCommandsRestoreLayerAndFrameState` (line 2066) — no expected behavior change; only assert doc/round-trip behavior. Update token-size asserts if any.
- `EngineCore/tests/gl_integration_test.cpp`:
  - `BrushStrokeUndoRedoRestoresTiledPixels` (line 9876) — no behavior change; pixel round-trip must still hold. Update token-size asserts.
- `EngineCore/tests/engine_status_test.cpp`:
  - Command enum value pins (lines 35–37) — no change (enum values stay).
- `test/features/editor_shell/application/editor_history_controller_test.dart` — unaffected (Dart controller API unchanged).
- Delete `test/features/timeline/application/history/timeline_native_undo_token_history_test.dart` along with the shim.

Add one new test in `engine_command_test.cpp` (or extend an existing one): assert that `releaseUndoEntry` for a brush-stroke token removes it from the unified store and that a follow-up `applyUndoEntry` with the same token returns failure. This pins the unified-lifecycle contract.

## Critical Files

**Dart (delete + retarget imports):**
- `lib/features/timeline/application/history/timeline_native_undo_token_history.dart` — delete
- `test/features/timeline/application/history/timeline_native_undo_token_history_test.dart` — delete
- `lib/features/timeline/application/timeline_panel_controller.dart` — retarget import (line 8)
- `lib/features/editor_shell/application/editor_project_session_controller.dart` — delete private fn, retarget 4 callsites (lines 101, 130, 307, 319, 406)
- `lib/features/timeline/application/timeline_panel_layer_actions.dart`, `raster_cels/timeline_panel_raster_cel_actions.dart` — verify no direct shim imports (likely only via controller part)

**Native headers (unify types):**
- `EngineCore/include/project/renderer_project_session.h` — single map, single counters, `RendererUndoEntry` struct
- `EngineCore/include/common/undo_transport.h` — keep only kind-tagged codec
- `EngineCore/include/engine/engine_instance.h` — keep stroke shims + unified apply/release
- `EngineCore/include/engine_api.h` — no change (enum values stable)

**Native sources (collapse logic):**
- `EngineCore/src/project/renderer_project_session_brush_history.cpp` — adopt unified store, drop `kBrushStrokeUndoTokenMagic`/`kBrushStrokeUndoTokenVersion` constants; keep `m_lastBrushStrokeToken` cache and the prior-entry eviction; use unified `decode_undo_token_with_kind` with `kind = BrushStroke`
- `EngineCore/src/project/renderer_project_session_commands.cpp` — adopt unified store, drop `kNativeUndoTokenMagic`/`kNativeUndoTokenVersion` constants (use enum `NativeUndoEntryKind::StructuralTimeline`/`PixelRuntime` discriminator)
- `EngineCore/src/project/renderer_project_session.cpp` — single `m_undoEntries.clear()` in `shutdown()` (still clears `m_lastBrushStrokeToken`)
- `EngineCore/src/project/renderer_project_session_project.cpp` — single `clearUndoStore()` (lines 880-881 collapse to one call, still resets `m_lastBrushStrokeToken`)
- `EngineCore/src/project/renderer_project_session_io_payloads.cpp` — single `clearUndoStore()` (lines 251-252 collapse, still resets `m_lastBrushStrokeToken`)
- `EngineCore/src/engine/engine_instance.cpp` — collapse release/apply pass-throughs; brush-stroke shims stay (decode kind, route to unified path)
- `EngineCore/src/engine/engine_command_handler.cpp` — no change to dispatch table; `IsDocumentMutatingCommand` unchanged

**Tests (update + delete):**
- `EngineCore/tests/engine_command_test.cpp` — update token-size asserts
- `EngineCore/tests/gl_integration_test.cpp` — update token-size asserts
- `EngineCore/tests/engine_status_test.cpp` — no change
- `test/features/timeline/application/history/timeline_native_undo_token_history_test.dart` — delete

## Verification

1. **Build native:**
   ```bash
   cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"
   cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests engine_render_contract_tests engine_gl_low_level_tests"
   ```

2. **Run native tests:**
   ```bash
   cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"
   ```
   Pay particular attention to:
   - `engine_command_test.cpp` `UndoSnapshotCommandsRestoreLayerAndFrameState`
   - `engine_command_test.cpp` `BrushStrokeUndoCommandsUseOpaquePayloads`
   - `gl_integration_test.cpp` `BrushStrokeUndoRedoRestoresTiledPixels`

3. **Build Flutter:**
   ```bash
   flutter analyze
   dart run build_runner build --delete-conflicting-outputs
   flutter test -r compact
   ```
   Pay particular attention to:
   - `test/features/editor_shell/application/editor_history_controller_test.dart`
   - `test/features/timeline/application/timeline_panel_controller_test.dart`

4. **Integrated build:**
   ```bash
   flutter build windows --debug
   ```
   Confirms the bridge still works end-to-end.

5. **Manual smoke test in the integrated app:**
   - Create a project, create a layer, paint a stroke, undo, redo — brush stroke undo/redo must restore exact pixels.
   - Create + delete a composition, undo, redo — structural undo must restore layer table.
   - Delete a layer, undo, redo — layer undo must restore layer.
   - Create a blank frame, undo, redo — frame undo must restore.
   - Open a project from disk — undo store must start empty (verify by undoing immediately after load, which must report "nothing to undo").

6. **Grep verification at the end:**
   ```bash
   rg -n 'm_brushStrokeHistory|m_nativeUndoEntries|m_nextBrushStrokeHistory|m_nextNativeUndoEntry|kBrushStrokeUndoTokenMagic|kNativeUndoTokenMagic|kUndoTokenSize\b|encode_undo_token\b|decode_undo_token\b|_releaseNativeUndoTokenBestEffort|timeline_native_undo_token_history' lib EngineCore
   ```
   Should return zero matches. (`m_pendingBrushStrokeUndoToken` is intentionally renamed to `m_lastBrushStrokeToken`; either name is acceptable as long as only one of them exists.)
