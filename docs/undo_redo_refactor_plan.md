# Optimize Undo/Redo Around Compact Native Tokens

[Progress tracker](undo_redo_refactor_progress.md)

## Execution Protocol
- Before starting each phase, set that phase to `In Progress` in the tracker and run the phase-specific gate checks.
- Execute the phase tasks, then mark completion only after tests/verification are recorded.
- After finishing, move phase status to `Done`, add evidence links, and capture remaining risks before moving to next phase.

## Summary
Keep the Flutter history stack, but stop storing full native project pixel snapshots in Dart. Engine commands will return small opaque undo tokens; native owns the actual undo entry until Dart disposes the history command. Common timeline/document edits become cheap synchronous operations with no GPU readback. Pixel-heavy edits use native dirty-region or pinned-runtime entries, with readback only when unavoidable and never for structural cel edits.

## Key Changes
- Add a renderer-owned `NativeUndoStore` in EngineCore.
  - Entries are addressed by `{id, generation, kind}` and serialized to Dart as a small opaque `Uint8List`.
  - Dart never parses tokens; it only passes them to undo/redo/release commands.
  - Entries are released when history items are dropped, redo stacks are cleared, project closes, or engine disposes.

- Replace full-project snapshot use in interactive commands.
  - Blank cel, hold, clear exposure, exposure range, batch exposure edits: store before/after exposure spans and affected payload descriptors only; no pixel export.
  - Duplicate drawing: create/pin the duplicated payload runtime in native undo store so redo restores the exact duplicate without rereading source pixels later.
  - Layer property/visibility/range/rename/label/move: store before/after scalar/document state only.
  - Delete layer/composition: store the deleted document subtree plus pinned payload runtime references; no full-project pixel dump.

- Keep Flutter history ownership.
  - Existing methods like `createBlankFrameForUndo` can keep returning `Uint8List`, but the payload becomes a compact native undo token.
  - Replace frame-specific `undoFrameCreation` / `redoFrameCreation` internals with generic token apply paths while keeping typed Dart methods initially.
  - Add a general release path for native undo tokens and call it from all history command `dispose` hooks.

- Reduce readback for pixel edits.
  - Brush stroke undo keeps the existing tokenized model, but audit it to ensure it stores dirty regions/tiles only.
  - Import/image/pixel replacement commands should capture affected drawing regions, not whole project state.
  - Prefer GPU-side copies or pinned tiled runtime data for immediate undo; add delayed CPU materialization only for pixel entries that truly need CPU backing.

## Implementation Plan

### Phase 1 — Instrument and prove the bottleneck
  - Add debug timing/byte counters around undo capture, pixel export, token payload size, and MethodChannel response size.
  - Confirm structural cel commands report zero pixel exports/readbacks.
  - [ ] Before starting, verify current baseline metrics and open a tracker entry.
  - [ ] After finishing, record baseline/target deltas in tracker.

### Phase 2 — Native token store and structural timeline undo
  - Implement `NativeUndoStore` inside `Renderer`.
  - Convert `createBlankFrameForUndo`, hold/clear/range/batch exposure commands to token entries.
  - Undo/redo applies the before/after exposure state, payload descriptors, active frame/layer state, invalidates affected composition caches, and requests a frame.
  - [ ] Before starting, confirm Phase 1 is marked `Done` and clear in tracker.
  - [ ] After finishing, list changed command paths and test results in tracker.

### Phase 3 — Replace remaining full snapshots
  - Convert delete layer/composition undo to subtree-plus-pinned-payload tokens.
  - Convert layer scalar/property commands to compact before/after tokens.
  - Remove full-project snapshot capture from interactive undo paths; keep restore snapshot only for temporary fallback/tests until all callers are migrated.
  - [ ] Before starting, verify no remaining full-project captures remain in untouched command paths.
  - [ ] After finishing, log fallback removals and regression checks in tracker.

### Phase 4 — Pixel-heavy undo
  - Convert duplicate/import/pixel replacement to dirty-region or pinned-runtime undo entries.
  - Retire legacy full-snapshot fallback decode/restore paths after all remaining callers are migrated.
  - Add async/delayed readback only behind pixel undo entry materialization; structural commands must never wait on it.
  - Ensure undo/redo can either apply immediately from native-held GPU/runtime data or fail visibly if an entry was invalidated by project close/context loss.
  - [ ] Before starting, confirm Phases 1–3 are marked `Done`.
  - [ ] After finishing, confirm pixel paths have no full-project capture, legacy snapshot fallback paths are removed, and attach perf evidence in tracker.

## Test Plan
- Native unit tests:
  - Blank cel undo/redo restores exposure spans and payload descriptors without pixel payloads.
  - Duplicate drawing redo restores the original duplicated pixels even if the source drawing changed later.
  - Delete layer/composition undo restores document structure and payload references.
  - Token release removes native undo entries and double-release is safe.

- GL tests:
  - Pixel undo entries restore only affected dirty regions.
  - Brush stroke/import undo does not read back unrelated drawings.
  - Structural timeline commands perform no `export_raster_runtime_srgb_rgba8`.

- Flutter tests:
  - Timeline create blank/undo/redo still updates timeline and frame library.
  - Dropping history entries calls native token release.
  - Clearing redo stack releases obsolete native tokens.
  - History busy state and UI behavior stay unchanged.

- Performance acceptance:
  - Creating a blank cel returns a tiny token, not a full snapshot pair.
  - Blank cel creation performs zero GPU readbacks.
  - Platform thread is not blocked by full-project serialization for structural commands.
  - MethodChannel response size for blank cel is token-sized, not project/pixel-sized.

## Assumptions
- Undo history remains session-local and is cleared on project load/dispose.
- Dart remains the owner of history UI/stack state.
- Native owns undo entry storage and lifetime for opaque tokens.
- Full-project pixel snapshots are not acceptable in interactive undo paths except as a temporary migration fallback.
