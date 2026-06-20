# Tile-Aware Raster Payload Plan

## Goal

Bring raster payload persistence to one final contract:

- payload truth stored as tile-aware data, not full-frame raw dumps;
- payload bytes preconditioned for real LZ4 gains before compression;
- session store and project file use same payload contract;
- runtime can write and hydrate tiles without mandatory full-frame round-trips;
- no compatibility readers, no dual blob formats, no temporary shim API.

This plan is payload-storage focused. It complements `docs/memory_and_cache_implementation_plan.md`, but narrows in on the raster payload format, store API, and tile-native runtime flow needed before later residency and cache work can be efficient.

## Non-Negotiable Rules

- Do not ship an intermediate "better full-frame blob" and then replace it with a tile blob later. Phase 1 must define final blob shape.
- Do not keep the current interleaved full-frame payload reader after the new tile-aware format lands. Bump the project version and delete the old path in the same phase.
- Do not keep storage semantics tied to raw GL row order. Persistence format must use one explicit storage row order, independent from framebuffer conventions.
- Do not add format translation shims inside runtime hot paths. Runtime should target final store contract directly.
- Do not keep both "whole payload rewrite only" and "tile patch writeback" APIs once tile mutation path lands. Move callers to one canonical tile-aware write path.

## Current Findings

Current payload persistence shape:

- `LinearRgba16Image` stores interleaved `RGBA`, 4 half-float words per pixel, in raw GL row order (bottom-to-top) in `EngineCore/include/common/linear_rgba_image.h`.
- `RasterPayloadStore` currently compresses a direct byte dump of that interleaved half-float buffer with `LZ4_compress_default` in `EngineCore/src/io/project/raster_payload_store.cpp`.
- Project file save/load writes and reads the same compressed full-frame blob in `EngineCore/src/io/project/project_io.cpp`.
- Session-store sync now exists, but it still exports full payload images and rewrites full payload files for each mutation path.
- `TiledRasterRuntime` already gives the right runtime primitive: tile creation, tile restore/import, tile rect export/copy, and dirty tile history.

Compression implication:

- interleaved `RGBA16F` is not ideal for LZ4;
- raw GL row order is renderer-facing, not storage-facing;
- sparse paint payloads want tile-level empty/solid elision much more than giant full-frame dumps;
- final contract should precondition bytes for LZ4 and let sparse tiles disappear entirely.

## Target Contract

### Canonical storage row order

- On-disk payload rows are top-to-bottom.
- Runtime GL/export helpers may stay bottom-to-top internally, but persistence code converts at the storage boundary.

### Canonical storage unit

- Storage unit is one raster tile, using the same tile grid contract as `TiledRasterRuntime`.
- Payload file stores:
  - payload header;
  - tile grid metadata;
  - tile records keyed by tile coordinate;
  - optional later sections for proxies using the same container contract.

### Canonical tile byte layout

For non-trivial tiles, uncompressed tile bytes are not interleaved pixels. Use byte-shuffled channel planes:

1. all `R` low bytes
2. all `R` high bytes
3. all `G` low bytes
4. all `G` high bytes
5. all `B` low bytes
6. all `B` high bytes
7. all `A` low bytes
8. all `A` high bytes

Reason:

- better byte locality than `RGBARGBA...`;
- repeated half-float exponent/high-byte patterns compress better;
- alpha-heavy and sparse paint data benefits immediately;
- still cheap to encode/decode.

### Tile encodings

Each tile record must use one explicit encoding kind:

- `Empty`: tile is all zero
- `Solid`: tile is one repeated `RGBA16F` pixel
- `RawShuffled`: shuffled tile bytes stored uncompressed
- `Lz4Shuffled`: shuffled tile bytes compressed with LZ4

Writer rule:

- choose smallest valid representation per tile;
- do not force LZ4 when `RawShuffled` is smaller;
- do not write empty tiles at all unless header/index requires explicit presence semantics.

### Store ownership

- `RasterPayloadStore` remains canonical persistence owner.
- `ProjectDocument.raster_payloads` remains metadata-only.
- Session store and project file share tile encoding rules.
- Store API grows around tile reads/writes and payload manifests, not full-frame-only blobs.

## Phase 1 - Final Tile Blob Contract

### Objective

Land final payload container and tile codec shape once, with no later format replacement.

### Scope

- Define `RasterPayloadBlobV2` as final tile-aware payload file contract.
- Bump project format version and delete old full-frame blob reader/writer path immediately.
- Keep current LZ4 vendor wiring and wrapper, but move payload compression to tile-level shuffled bytes.
- Make persistence row order explicit: top-to-bottom on disk.
- Use final tile encoding kinds now: `Empty`, `Solid`, `RawShuffled`, `Lz4Shuffled`.

### Required Code Changes

- Replace current `encode_raster_payload_blob` / `decode_raster_payload_blob` logic with tile-aware codec helpers.
- Add a small byte-shuffle helper focused on `RGBA16F` tile packing.
- Add explicit payload header fields:
  - blob magic;
  - blob version;
  - payload width/height;
  - tile width/height;
  - tile grid width/height;
  - tile record count.
- Add explicit tile record fields:
  - tile x/y;
  - encoding kind;
  - encoded byte count;
  - optional solid pixel payload.
- Keep blob owner small. Do not introduce a generic container framework.

### Exit Criteria

- There is one tile-aware payload blob contract in native code.
- Old interleaved full-frame project reader path is deleted.
- Storage row order is top-to-bottom by contract, not implicit GL order.
- Tests cover:
  - shuffled tile round-trip;
  - empty tile encoding;
  - solid tile encoding;
  - raw-vs-LZ4 tile selection;
  - corrupted header/tile record failure.

## Phase 2 - Store And Project IO Rewrite

### Objective

Move session store and project file persistence to the final tile-aware contract without waiting for runtime streaming optimizations.

### Scope

- Rewrite `RasterPayloadStore` around payload manifests plus tile records.
- Rewrite project save/load to use only the new payload contract.
- Keep external owner shape simple:
  - save/load/project/session still go through `RasterPayloadStore`;
  - internal implementation becomes tile-aware.
- Temporary inefficiency is acceptable here:
  - full payload export may still be used to build tile files;
  - but persisted format must already be final.

### Required Code Changes

- Extend `RasterPayloadStore` API with focused tile-aware operations:
  - `writePayload(...)`
  - `readPayload(...)`
  - `writePayloadTiles(...)`
  - `readPayloadTiles(...)`
  - `deletePayload(...)`
  - lightweight payload manifest read
- Rewrite `save_project_runtime_payloads`, `load_project_runtime_payloads`, and `import_project_runtime_payloads` around the new store contract.
- Keep `RendererProjectSession` session-store lifecycle and identity ownership; do not move that policy elsewhere.
- Ensure save prefers store truth, not ad hoc re-derived serializer blobs.

### Exit Criteria

- Session store and project file use same tile-aware payload contract.
- No legacy full-frame blob path remains in project IO.
- New projects and loaded projects still get writable session stores immediately.
- Tests cover:
  - save -> close -> load round-trip through tile-aware payloads;
  - multi-payload round-trip with sparse empty tiles;
  - session store payload existence before manual save;
  - corrupted tile payload chunk failure.

## Phase 3 - Tile-Native Mutation And Dirty Writeback

### Objective

Stop rewriting whole payload files when only a few tiles changed.

### Scope

- Move mutation paths to exact dirty-tile writeback.
- Session-store sync should write changed tiles plus manifest updates, not re-export full payload images.
- Final write path owner should stay in `RendererProjectSession` plus `RasterPayloadStore`, not spread across brush/timeline/import code.

### Required Code Changes

- Add tile export/import helpers that match `TiledRasterRuntime` ownership:
  - export one tile;
  - export tile list;
  - export dirty tile set since revision;
  - import one tile;
  - import tile list.
- Rewrite `RendererProjectSession::syncRuntimePayloadToSessionStore(...)` to operate on tile sets, not full-frame images.
- Update live mutation owners:
  - brush commit;
  - brush undo/redo;
  - blank frame creation;
  - duplicate drawing;
  - still import;
  - sequence import;
  - payload deletion / unused payload cleanup.
- For bounded workspaces:
  - flush workspace rect into canonical tiled runtime first;
  - derive dirty tile set from canonical runtime;
  - persist only touched tiles.

### Exit Criteria

- Paint mutations no longer require full payload export for persistence.
- Session payload writes scale with touched tiles, not payload dimensions.
- Dirty tile set is canonical source for persistence updates.
- Full-frame session rewrite helper path is deleted.

## Phase 4 - Partial Hydrate And Runtime Residency Alignment

### Objective

Make tile-aware persistence actually useful for memory and streaming, not just for file size.

### Scope

- `ensurePayloadRuntime(...)` and related runtime ownership must support partial tile hydrate.
- Runtime should not need to materialize every tile up front when only a subset is needed.
- Align storage contract with upcoming workspace leasing and residency rewrite in the memory/cache plan.

### Required Code Changes

- Add store reads for:
  - payload manifest only;
  - one tile;
  - tile rect / tile list.
- Add runtime hydrate APIs:
  - ensure tile present;
  - ensure tile rect present;
  - hydrate active workspace neighborhood;
  - optional payload-wide hydrate only when explicitly requested.
- Rewrite payload import path so project load does not have to eagerly expand every tile into every runtime unless caller requests it.
- Keep `TiledRasterRuntime` canonical; do not re-introduce full-frame RAM truth.

### Exit Criteria

- Payload load can hydrate subsets of tiles.
- Large sparse payloads no longer require eager full-frame restore into runtime.
- Runtime residency logic can point to backing-store tiles as cold truth.
- Old eager full-payload hydrate-by-default path is deleted or reduced to one explicit fallback.

## Phase 5 - Cleanup, Diagnostics, And Downstream Consumers

### Objective

Finish tile-aware payload migration and leave one stable contract for later proxy/cache work.

### Scope

- Remove remaining helpers/comments that imply full-frame persistence truth.
- Add diagnostics around tile persistence behavior.
- Lock payload store contract so proxies and later caches can reuse it cleanly.

### Required Code Changes

- Add diagnostics:
  - payload tile count;
  - empty tile count;
  - solid tile count;
  - raw tile count;
  - LZ4 tile count;
  - bytes before shuffle;
  - bytes after preconditioning;
  - bytes after compression;
  - dirty tiles written per edit.
- Rebuild comments/docs where touched so they describe tile-aware truth, not interleaved full-frame dumps.
- Add one explicit extension seam for future proxy payload sections inside same container namespace.
- Do not implement proxies here unless this phase proves some metadata seam is missing.

### Exit Criteria

- No remaining persistence code treats raster payload files as full-frame interleaved dumps.
- No remaining project file path reads old payload blob shape.
- Diagnostics can explain compression wins and write amplification.
- Later proxy work can extend same payload container without another format rewrite.

## Recommended Execution Order

1. Phase 1 - final tile blob contract
2. Phase 2 - store and project IO rewrite
3. Phase 3 - tile-native mutation and dirty writeback
4. Phase 4 - partial hydrate and runtime residency alignment
5. Phase 5 - cleanup and diagnostics

Reason:

- phase 1 lands final storage contract once;
- phase 2 moves all persistence owners to that contract;
- phase 3 removes full payload rewrite cost from edits;
- phase 4 turns tile-aware persistence into actual streaming/memory leverage;
- phase 5 locks the contract before proxy/cache reuse.

## Explicitly Deferred

- no temporary planar full-frame blob format;
- no compatibility reader for old interleaved payload blobs;
- no generic compression framework;
- no proxy implementation in this plan unless needed for container seams;
- no separate "session payload format" and "project payload format";
- no runtime compat layer that can read both old and new tile encodings forever.
