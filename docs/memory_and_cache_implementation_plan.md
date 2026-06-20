# Memory, Residency, Proxy, and Cache Rewrite Plan

## Goal

Replace the current "keep big paint cels in RAM and opportunistically cache a few render results" model with one clear contract:

- durable raster payload truth lives in a writable backing store;
- runtime keeps only hot tiles, the active edit workspace, and useful preview/effect cache entries resident;
- preview quality is explicit through real proxy tiers;
- cache admission is cost-aware instead of blanket-on or blanket-off;
- no compatibility shims, no dual old/new contracts, no legacy file readers kept alive.

This plan is intentionally cleanup-biased:

- prefer one new contract over staged compatibility;
- prefer deleting old code paths instead of wrapping them;
- bump file format versions when needed and rewrite load/save directly;
- do not preserve old cache formats, old payload layouts, or old preview-cache behavior.

Status note:

- Phase 1 no longer means "introduce some compressed backing store." That branch was completed as the tile-aware payload rewrite in [tile_aware_raster_payload_plan.md](/D:/source/animation_app/docs/tile_aware_raster_payload_plan.md).
- All remaining phases in this plan must treat that tile-aware payload contract as the starting point:
  - top-to-bottom storage row order;
  - tile-native payload manifests and tile records;
  - per-tile `Empty` / `Solid` / `RawShuffled` / `Lz4Shuffled` encodings;
  - byte-shuffled tile payload bytes for real LZ4 gains, not interleaved `RGBARGBA...` dumps.
- The tile-aware branch did not settle the long-term precision split. This plan now locks it: active editing/intermediate math may stay `RGBA16F`, while canonical payload persistence, proxies, and caches target `RGBA8` unless a later product direction change explicitly revisits that.

## Non-Negotiable Rewrite Rules

These rules apply to every phase.

- Do not keep both "full-frame in-memory payload truth" and "backing-store payload truth". Pick backing store and migrate all callers.
- Do not keep both "raw `.rgba` cache files" and the new compressed cache/store format. Replace the old format.
- Do not keep the current project-file reader once the new raster payload format lands. Bump the version and delete the old reader path in the same phase.
- Do not add compat helpers that translate old cache keys, old payload blobs, or old residency semantics at runtime.
- Do not preserve the current rolling preview bypass as a general preview path once keyed proxy-aware preview caching exists. Keep at most one explicit live-edit fast path.
- Do not silently let every system inherit `RGBA16F` just because the active paint workspace needs it. Precision must be chosen per owner.

## Current Findings

Current architecture facts that matter:

- `PaintLayerRuntime` still supports full-frame RGBA16F import/export and full-frame RAM backup in [EngineCore/src/rendering/raster/paint_layer_runtime.cpp](/D:/source/animation_app/EngineCore/src/rendering/raster/paint_layer_runtime.cpp:1778).
- `RasterLayerRuntimeTable` currently tends to materialize both `TiledRasterRuntime` and `PaintLayerRuntime` for a payload in [EngineCore/src/rendering/raster/raster_layer_runtime.cpp](/D:/source/animation_app/EngineCore/src/rendering/raster/raster_layer_runtime.cpp:45).
- `TiledRasterRuntime` already has the right primitive surface for sparse payload ownership: per-tile creation, import/export, and rect copy in [EngineCore/src/rendering/raster/tiled_raster_runtime.cpp](/D:/source/animation_app/EngineCore/src/rendering/raster/tiled_raster_runtime.cpp:147).
- The hot GL cache exists but is narrowly enabled. `FrameCacheConfig` currently enables only post-effect layer entries by default in [EngineCore/include/rendering/composition/frame_cache.h](/D:/source/animation_app/EngineCore/include/rendering/composition/frame_cache.h:68) and [EngineCore/include/rendering/renderer.h](/D:/source/animation_app/EngineCore/include/rendering/renderer.h:199).
- Composition preview mostly bypasses keyed caching through the rolling preview slot in [EngineCore/src/rendering/renderer.cpp](/D:/source/animation_app/EngineCore/src/rendering/renderer.cpp:390).
- Disk effect caching is synchronous, raw RGBA8, and global under `%APPDATA%/AnimationAPP/frame_cache/` in [EngineCore/src/rendering/composition/disk_frame_cache.cpp](/D:/source/animation_app/EngineCore/src/rendering/composition/disk_frame_cache.cpp:25) and [EngineCore/src/assets/asset_resolver.cpp](/D:/source/animation_app/EngineCore/src/assets/asset_resolver.cpp:17).
- Raster payload persistence is already tile-aware and shared across session store and project file through `RasterPayloadStore`; later phases must extend that contract instead of replacing it.
- Project save/load already serializes raster payloads outside the `ProjectDocument` serializer in [EngineCore/src/io/project/project_io.cpp](/D:/source/animation_app/EngineCore/src/io/project/project_io.cpp:483). That remains the right seam for later residency, proxy, and cache work.

## Target Contract

After this plan, the intended contract should be:

### Raster payload truth

- `ProjectDocument.raster_payloads` stays metadata-only: `drawing_id`, dimensions, and later lightweight storage metadata if needed.
- Actual raster pixels live in a `RasterPayloadStore`.
- `RasterPayloadStore` payload truth is already tile-aware:
  - canonical storage unit is one raster tile using the renderer tile contract;
  - storage row order is top-to-bottom;
  - non-trivial stored tile bytes are byte-shuffled channel-major tile payloads, not interleaved pixels;
  - LZ4 works on those shuffled tile payload bytes, not on old full-frame interleaved dumps.
- `RasterPayloadStore` has two concrete roots:
  - project store: durable payload data saved with the project file format;
  - session store: writable temp/app-support payload data for unsaved or dirty sessions.

### Precision contract

- `RGBA16F` is for active edit math and any transient intermediates that truly need high-precision repeated filtering or blending.
- `RGBA8` is the default target for disposable preview/cache/proxy outputs unless a specific stage proves it needs higher precision.
- Canonical full-resolution payload persistence is `RGBA8`.
- Workspace flush from active `RGBA16F` editing into canonical stored tiles is the deliberate quantization boundary.
- Do not reopen this decision in later proxy/cache phases unless the product direction changes materially.

### Runtime ownership

- `TiledRasterRuntime` is the canonical in-process payload owner.
- `PaintLayerRuntime` is not canonical payload truth. It is only an active edit workspace lease.
- `PaintLayerRuntime` may remain `RGBA16F` even if payload-store truth later becomes `RGBA8`.
- Inactive payloads may have:
  - no `PaintLayerRuntime`;
  - a partial `TiledRasterRuntime`;
  - hot proxy tiles;
  - backing-store data only.

### Proxy contract

- Preview fidelity is explicit: full, half, third, quarter.
- `quality_tier` is the cross-render contract for those preview fidelity levels.
- Proxy identity is part of render requests and cache keys, but not every layer kind needs a stored proxy payload.
- Raster payload proxies are one source-specific optimization for raster layers only.
- Adjustment layers, nested compositions, and other non-raster layer kinds participate by rendering and caching at the requested `quality_tier`, not by inventing fake payload-proxy storage.
- Proxy data is derived from full-res raster payload truth and is never independently editable.
- Raster proxy persistence should extend the same raster payload container namespace, not invent a second proxy-only file format.

### Cache contract

- Preview cache stores only entries that proved expensive enough to justify residency.
- Temporal effects, live strokes, and dirty active edit workspaces are not admitted to persistent preview/effect caches.
- Disk-backed cache/store entries are compressed with LZ4.
- Cache namespaces are scoped to the current project/session identity, not global hash-only buckets.
- Preview cache, proxy cache, and effect-result cache should default to `RGBA8` unless a specific cache tier demonstrates visible quality loss that justifies a higher-precision variant.

## Phase 1 — Raster Backing Store Contract

### Objective

Move raster payload truth out of "whatever currently lives in RAM" and into one explicit backing-store contract.

### Scope

- Introduce a native `RasterPayloadStore` owner under `EngineCore/io/project` or an adjacent focused owner.
- Wire up LZ4 from `EngineCore/vendor/lz4/` into the native build in `EngineCore/CMakeLists.txt`.
- Add one small native compression wrapper around the vendored LZ4 API so payload/store code uses one canonical encode/decode entrypoint instead of calling vendor functions ad hoc from multiple systems.
- Define one on-disk payload format for raster payload data:
  - chunked or tiled;
  - LZ4-compressed;
  - addressable by `drawing_id`;
  - suitable for both full-res payload data and later proxy data.
- Rewrite project file save/load:
  - bump `kProjectFileVersion`;
  - replace current raw full-frame raster chunk layout in [project_io.cpp](/D:/source/animation_app/EngineCore/src/io/project/project_io.cpp:483);
  - do not keep the old reader;
  - do not keep dual raw/compressed chunk writers.
- Add session backing store under app support, for example:
  - `%APPDATA%/AnimationAPP/sessions/<session-id>/payloads/...`
- New session contract:
  - creating a project creates a writable session store immediately;
  - loading a project extracts payloads into the writable session store immediately;
  - save writes from session/store truth into the project file;
  - unsaved work does not require the user to choose a project path first.
- Keep `ProjectDocument` serializer focused on metadata. Do not embed raw pixel payloads inside ordinary serializer objects.

### Required Code Changes

- Add the vendored LZ4 sources/headers to the EngineCore build and verify they are reachable from production code.
- Add focused tests for the new local LZ4 wrapper:
  - compress -> decompress round-trip;
  - empty payload;
  - corrupted payload failure;
  - size/header validation failure.
- Rewrite `save_project_runtime_payloads`, `load_project_runtime_payloads`, and `import_project_runtime_payloads` in [project_runtime_payload_io.cpp](/D:/source/animation_app/EngineCore/src/io/project/project_runtime_payload_io.cpp:64) around the new store contract.
- Add session-store lifecycle ownership to `RendererProjectSession`.
- Add temp-store cleanup policy when a session closes.
- Add project/session identity fingerprinting that later cache systems can reuse.

### Exit Criteria

- There is exactly one raster payload persistence contract in native code.
- LZ4 is wired from `EngineCore/vendor/lz4/` into the build and used through one local wrapper, not through scattered direct vendor calls.
- New projects always have a writable session payload store before first manual save.
- Save/load use only the new file format version.
- Old project-file reader/writer path is deleted, not kept behind `if (version == old)`.
- Tests cover:
  - create -> paint payload exists in session store;
  - save -> close -> load -> payload round-trips;
  - multiple payloads with sparse/empty content;
  - corrupted payload chunk failure.

## Phase 2 — Residency Rewrite And Workspace Leasing

### Objective

Stop allocating full edit workspaces for payloads that are not actively being edited.

### Scope

- Rewrite `RasterLayerRuntimeState` ownership:
  - canonical resident payload owner: `TiledRasterRuntime`;
  - optional active `PaintLayerRuntime` lease;
  - residency metadata: dirty, loaded tile count, proxy status, last-use tick, pending flush state.
- Treat the session/project backing store as tile-addressable cold truth:
  - dirty workspace flushes write changed tiles, not full payload rewrites;
  - hydrate paths should prefer tile lists / tile rects / manifests instead of eager whole-payload restore;
  - do not reintroduce a second "compressed full-frame backup" concept now that the tile-aware payload contract exists.
- Rewrite `RasterLayerRuntimeTable::ensureDrawingRuntime` and `ensurePayloadRuntime` in [raster_layer_runtime.cpp](/D:/source/animation_app/EngineCore/src/rendering/raster/raster_layer_runtime.cpp:45):
  - `ensurePayloadRuntime` must not allocate a `PaintLayerRuntime`;
  - only active edit acquisition allocates a workspace.
- Add explicit API shape:
  - `acquireEditWorkspace(...)`
  - `flushEditWorkspace(...)`
  - `releaseEditWorkspace(...)`
- On edit end or active-layer switch:
  - flush dirty workspace rects into `TiledRasterRuntime`;
  - write dirty tiles into session backing store;
  - release the workspace unless still actively needed.
- Remove "backup whole frame into RAM" as normal residency policy.

### Required Code Changes

- Rewrite `PaintLayerRuntime` contract comments and callers so it is no longer treated as durable payload truth.
- Delete or narrow the full-frame backup assumptions in [paint_layer_runtime.cpp](/D:/source/animation_app/EngineCore/src/rendering/raster/paint_layer_runtime.cpp:1938) once tile/session-backed recovery exists.
- Update brush/edit routing so active painting explicitly acquires the workspace lease.

### Exit Criteria

- Non-active paint cels do not keep a live `PaintLayerRuntime`.
- Opening a large project no longer allocates full-frame edit workspaces for every referenced payload.
- Switching active cels flushes dirty tiles and releases the old workspace.
- Runtime hydration and writeback are expressed in tile-native terms, not hidden full-frame session backups.
- Memory snapshots show payload RAM scaling with active/hot residency, not total project payload count.
- Old "full-frame payload truth lives in `PaintLayerRuntime`" code path is deleted.

## Phase 2A — Precision Split And Quantization Boundary

### Objective

Implement the fixed bit-depth contract before proxies and caches build on the wrong storage assumption.

### Scope

- Audit every owner that currently assumes `RGBA16F`:
  - active `PaintLayerRuntime`;
  - full-resolution payload persistence;
  - `TiledRasterRuntime` cold/hot resident tiles;
  - proxy payloads;
  - preview cache;
  - effect-result store.
- Keep `RGBA16F` where repeated edit/filter math genuinely benefits:
  - active paint workspace;
  - transient blur/smudge/liquify or other high-precision intermediates.
- Default disposable derived outputs to `RGBA8`:
  - proxies;
  - preview cache entries;
  - effect-result store entries;
  - any viewport-oriented persisted preview payloads.
- Canonical full-resolution payload persistence is `RGBA8`.
- Rewrite the tile-aware payload store contract here around `RGBA8` tile truth rather than carrying mixed precision assumptions into later phases.
- Treat workspace flush from active `RGBA16F` editing into stored `RGBA8` tiles as the one intentional quantization boundary.

### Required Code Changes

- Add one explicit native precision enum/metadata contract where needed instead of hard-wiring "everything is 16F" by convention.
- Update raster payload/container comments so they describe the chosen canonical stored pixel format, not a temporary implementation detail.
- Rewrite the tile payload codec and tests in one pass around `RGBA8` canonical storage and bump the file format version again rather than keeping dual precision readers.
- Add focused visual/behavior tests for the chosen boundary:
  - repeated workspace flush/reload behaves consistently across the deliberate `16F` -> `RGBA8` boundary;
  - proxies and caches preserve expected SDR preview quality in `RGBA8`;
  - blur/smudge/liquify still use high-precision intermediates where intended.

### Exit Criteria

- There is one explicit precision contract for:
  - active workspace;
  - canonical payload persistence;
  - proxies;
  - preview cache;
  - effect-result store.
- No later phase depends on an implicit "16F everywhere" assumption.
- Canonical payload truth is `RGBA8`.
- Quantization happens at one deliberate boundary only: active workspace flush into stored payload tiles.

## Phase 3 — Proxy Pyramid

### Objective

Make preview quality explicit across the whole composition renderer, and implement raster payload proxies only where raster sources actually benefit.

### Scope

- Add explicit proxy levels:
  - full;
  - half;
  - third;
  - quarter.
- Add viewport proxy-selection UI in Flutter before the current sampling-mode selector (`Pixelated` / `Filtered`) in [lib/features/viewport/presentation/viewport_panel.dart](/D:/source/animation_app/lib/features/viewport/presentation/viewport_panel.dart:211).
- Keep proxy selection and sampling selection as separate controls:
  - proxy level chooses render resolution contract;
  - sampling mode chooses how that resolved image is presented.
- Make `quality_tier` the real cross-render contract:
  - composition render requests carry it explicitly;
  - nested composition renders inherit it explicitly;
  - raster, media, composition, and adjustment layer renderers all receive it explicitly;
  - thumbnail and scaled-preview paths resolve against it explicitly.
- Add raster proxy storage to `RasterPayloadStore` using the same tile-aware compressed payload contract as full-res raster data:
  - same container namespace;
  - same top-to-bottom row order;
  - same tile-native addressing;
  - same byte-shuffled + LZ4-aware encoding discipline, using `RGBA8`.
- Add raster proxy residency to runtime:
  - proxy tile sets or full proxy images;
  - dirty propagation from full-res payload changes.
- Build raster proxies from dirty full-res tiles only.
- Keep non-raster layer kinds out of payload-proxy storage:
  - adjustment layers do not get proxy payloads;
  - nested compositions do not get proxy payloads;
  - media layers do not get shoehorned into raster payload proxies.
- For non-raster layer kinds, the phase-3 requirement is quality-aware rendering, not proxy-payload persistence:
  - adjustment/effect stages render against the requested preview fidelity;
  - nested compositions render at the requested preview fidelity;
  - media sources later may add their own source-side scaling/caching, but not through `RasterPayloadStore`.
- Add viewport/render request quality-tier selection based on visible scale and preview mode.
- Add thumbnail and media-panel consumers to prefer raster quarter/third proxies where the source is a raster payload instead of asking full-res paths to downscale every time.

### Required Code Changes

- `FrameCacheKey.quality_tier` in [frame_cache.h](/D:/source/animation_app/EngineCore/include/rendering/composition/frame_cache.h:17) must stop being passive metadata and become the real preview-fidelity key across the renderer.
- Composition render requests and nested composition requests must carry selected preview fidelity explicitly.
- `RasterLayerSourceResolver` and raster thumbnail/presentation paths must resolve raster proxy payloads directly when the requested `quality_tier` allows it.
- Composition-layer, media-layer, mask, and adjustment/effect paths must honor `quality_tier` directly even when they do not use raster proxy payloads.
- Raster proxy payload sections must reuse the existing raster payload container extension seam rather than adding a parallel proxy blob format.
- Raster proxy payload implementation should use `RGBA8`.

### Exit Criteria

- Viewport preview can render at full, half, third, and quarter fidelity across mixed layer stacks without inventing ad hoc scale paths.
- Preview fidelity selection is deterministic and part of render/cache keys.
- Dirty raster edits invalidate and rebuild only affected raster proxy regions.
- Thumbnail and raster scaled-preview paths stop depending on full-res raster payload data for every request.
- Non-raster layers participate through the same `quality_tier` render contract rather than through disconnected proxy-specific code paths.
- Old "responsive preview but still conceptually full-res only" behavior is removed.

## Phase 4 — Preview Cache Rewrite

### Objective

Replace the current fragmented preview behavior with one quality-tier-aware composition preview cache contract.

### Scope

- Enable real composition preview caching.
- Remove the current default behavior where preview mostly bypasses keyed composition cache through the rolling slot in [renderer.cpp](/D:/source/animation_app/EngineCore/src/rendering/renderer.cpp:390).
- Keep one explicit exception only:
  - active live-edit direct presentation path for stroke responsiveness.
- Extend frame-cache accounting:
  - render cost EWMA;
  - reuse count;
  - bytes;
  - last use;
  - proxy level;
  - cache tier.
- Admission policy:
  - cache only when expected reuse justifies cost and size;
  - do not admit live-edit outputs;
  - do not admit temporal-effect chains as stable preview entries.
- Unify preview cache key shape:
  - composition id;
  - frame index;
  - proxy level;
  - output dimensions;
  - structural/content/effect revisions.
- Any disk-backed preview payloads introduced later must not regress to raw interleaved frame dumps; they should reuse the established LZ4-aware storage conventions where persistence is needed.
- Preview cache entries should default to `RGBA8`; do not promote them to high precision unless a measured artifact forces it.
- Treat composition preview cache as the primary reuse mechanism for non-raster preview work:
  - nested composition results;
  - adjustment-layer/effect-heavy preview results;
  - mixed-layer preview frames that do not map to any durable raster payload proxy.
- Do not try to force adjustment layers or nested compositions into payload-proxy storage just to satisfy preview reuse. Their reusable unit is the rendered frame/result at a given `quality_tier`.

### Required Code Changes

- Rewrite `FrameCacheConfig` and default policy in [frame_cache.h](/D:/source/animation_app/EngineCore/include/rendering/composition/frame_cache.h:68) and [renderer.h](/D:/source/animation_app/EngineCore/include/rendering/renderer.h:199).
- Rewrite preview render flow in `Renderer::renderActiveCompositionFrame` in [renderer.cpp](/D:/source/animation_app/EngineCore/src/rendering/renderer.cpp:367).
- Ensure composition renderer, nested-composition renderer, layer post-processing, and cache-key builders all agree on the same `quality_tier` contract.
- Remove any cache behavior that exists only because composition preview entries were disabled by default.

### Exit Criteria

- Composition preview caching is enabled and used under the new policy.
- Composition preview cache is the canonical reuse path for non-raster preview work, rather than a collection of layer-kind-specific ad hoc caches.
- Live stroke rendering has exactly one explicit fast path and does not silently redefine the whole preview pipeline.
- Cache hits/misses/admission decisions are measurable in diagnostics.
- Preview cache no longer stores entries blindly by tier enablement alone.
- Old rolling-slot general preview path is deleted or reduced to the live-edit exception only.

## Phase 5 — Effect Result Store Rewrite

### Objective

Replace the current raw, synchronous, global disk frame cache with a compressed, namespaced, async result store.

### Scope

- Delete `DiskFrameCache` raw `.rgba` contract in [disk_frame_cache.cpp](/D:/source/animation_app/EngineCore/src/rendering/composition/disk_frame_cache.cpp:25).
- Replace it with a new effect-result store:
  - LZ4-compressed;
  - project/session namespaced;
  - async read/write worker;
  - explicit result metadata including proxy/fidelity and render revisions.
- If effect-result storage persists raster-like image payloads, prefer the same preconditioned byte layout discipline as raster payload storage rather than compressing interleaved `RGBA` blindly.
- Effect-result storage should default to `RGBA8`; high precision needs a stage-specific justification, not a blanket carry-over from paint workspace math.
- Keep effect-result storage scoped to stable cacheable stages only.
- No global hash-only cross-project cache directory.
- Reads/writes must not block the interactive render path on file IO.
- Effect-result storage is not a replacement for composition preview cache and is not a payload-proxy system.
- Its role is stage/result reuse for stable expensive processing, keyed by the same preview fidelity contract when preview quality affects the result.

### Required Code Changes

- Rewrite `LayerPostProcessor` cache path in [layer_post_processor.cpp](/D:/source/animation_app/EngineCore/src/rendering/composition/layer_post_processor.cpp:457).
- Reuse the same compression/job infrastructure as raster payload backing store where practical.
- Include `quality_tier` in effect-result identity anywhere preview fidelity changes the produced result.
- Delete old raw `.rgba` cache files and root helpers.

### Exit Criteria

- No raw `.rgba` frame-cache files are produced anymore.
- Effect-result persistence is project/session scoped, not global hash-only.
- Interactive render path no longer performs synchronous cache file IO on the hot path.
- Temporal chains and live-edited raster sources are excluded by contract, not by accidental caller behavior.
- Effect-result reuse is clearly separated from raster payload proxies and from composition preview cache responsibility.
- Old `DiskFrameCache` implementation is deleted.

## Phase 6 — Cleanup, Budget Enforcement, And Dead-Code Removal

### Objective

Finish the rewrite by deleting obsolete contracts and locking the new one.

### Scope

- Remove dead flags and config that only existed for the old design:
  - old preview-cache disable booleans;
  - old raw disk-cache constants;
  - old full-frame backup assumptions;
  - old helper comments implying RAM-owned payload truth.
- Remove stale wording that still describes payload persistence as generic compressed blobs or interleaved full-frame dumps; the surviving contract should describe tile-aware shuffled payload storage consistently.
- Remove stale wording that still implies `RGBA16F` is required for payload store, proxies, or caches when it is only required for active editing/intermediate math.
- Add hard memory budgets:
  - active workspace budget;
  - full-res tile residency budget;
  - proxy residency budget;
  - preview cache budget;
  - effect-result store budget.
- Add diagnostics surfaces for:
  - resident full-res tiles;
  - resident proxy tiles;
  - active workspaces;
  - cache hit/miss/admission;
  - backing-store bytes read/written;
  - compression ratio.
- Rebuild docs to reflect the new contract and delete stale wording in repo guidance/comments where touched.

### Exit Criteria

- There is no remaining code path that treats `PaintLayerRuntime` as durable payload truth.
- There is no remaining code path that writes old raw frame-cache files.
- There is no remaining project-file compat branch for the replaced raster payload format.
- Diagnostics can explain where memory is going: workspaces, full-res tiles, proxies, preview cache, effect cache.
- The codebase has one raster persistence contract, one residency contract, and one preview-cache contract.

## Recommended Execution Order

Execution status:

- Phase 1 is complete through the tile-aware payload rewrite in [tile_aware_raster_payload_plan.md](/D:/source/animation_app/docs/tile_aware_raster_payload_plan.md).
- Continuing work should start from Phase 2 of this plan.

Overall phase order remains:

1. Phase 1 — backing store contract
2. Phase 2 — residency rewrite
3. Phase 2A — precision split
4. Phase 3 — proxies
5. Phase 4 — preview cache rewrite
6. Phase 5 — effect-result store rewrite
7. Phase 6 — cleanup

Reason:

- backing store first gives streaming a real truth source;
- residency rewrite converts RAM behavior to match that truth;
- precision split must happen before proxies/caches, otherwise they inherit accidental high-precision costs;
- proxies become cheap once sparse payload ownership exists;
- preview cache policy only makes sense once preview quality is explicit;
- effect-result store rewrite can then reuse the same compression/job foundations.

## Explicitly Deferred

Keep these out unless a later phase proves they are required:

- no generic cache framework;
- no broad bridge redesign;
- no user-facing save-first requirement for painting;
- no attempt to preserve old project files;
- no temporary wrapper APIs that keep both old and new payload contracts alive.
