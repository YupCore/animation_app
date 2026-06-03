# EngineCore Frame Cache + FFmpeg Analysis

Scope inspected: `EngineCore/src/rendering/composition/{frame_cache,disk_frame_cache,layer_post_processor,composition_renderer,composition_layer_renderer,composition_layer_source_resolver,frame_cache_invalidator}.{cpp,h}`, `EngineCore/src/rendering/{raster,media}/*_renderer.{cpp,h}`, `EngineCore/src/rendering/renderer*.cpp`, `EngineCore/src/io/{media_decoder,media_decode_session,media_probe,image_sequence_source,project_io,project_runtime_payload_io}.cpp`, `EngineCore/src/assets/asset_resolver.{cpp,h}`, plus the consumer side in `EngineCore/src/project/renderer_project_session_*.cpp`.

## 0. First, the architecture reality check

There is **one** in-RAM frame cache (`FrameCache`, FBOs in `m_entries[max_entries]`) and **one** disk cache (`DiskFrameCache`, raw RGBA8 + 64-byte header per file under `%APPDATA%\AnimationAPP\frame_cache/`). The disk cache is wired only into `LayerPostProcessor` for the `PostEffectLayer` tier. The RAM cache is wired from three places: `CompositionRenderer` (composition-preview), `RasterLayerRenderer` (layer source), `CompositionLayerRenderer` (child-comp), `MediaLayerRenderer` (media source), and `LayerPostProcessor` (post-effect). FFmpeg lives in two places: `MediaDecoder` (one-shot image read/write) and `MediaDecodeSession` (stateful video decode) — both leak resources in different ways.

Now the issues.

---

## A. `FrameCache` (RAM) — bugs, smells, churn

### A1. `LayerSource` cache lookups are pure dead code under default config
**Where:** `renderer.h:176` — `FrameCacheConfig m_frameCacheConfig{8u, 64u}`; `frame_cache.h:74-77` — `allow_layer_source_entries` defaults to `false`; `frame_cache.cpp:166-168` — `find` returns `nullptr` for any tier that is not allowed; `raster_layer_renderer.cpp:181-200`, `composition_layer_renderer.cpp:171-191`, `media_layer_renderer.cpp:144-164` all do the same `find → acquireWriteTarget → copyFramebufferColor → markFilled` dance unconditionally when `request.cache != nullptr`.

**What this means:** every layer render in a 50-layer project does 3 failed `find` + 3 failed `acquireWriteTarget` calls, then falls into the no-cache path. The branches are not cheap (they hash the key, walk `m_entries`). Hot-path dead code in three files.

**Fix:** either flip the default to `true` (and tune `max_megapixels_per_entry`) or gate the entire cache block on `cache && cache->tierAllowed(FrameCacheTier::LayerSource)`. Add a `bool FrameCache::tierAllowed(FrameCacheTier) const` helper that the call sites check once.

### A2. `find`/`markFilled`/`acquireWriteTarget` return raw `Framebuffer*` into a movable pool — the pointer is invalidated by any `acquireWriteTarget` on the same or another entry
**Where:** `frame_cache.cpp:323` returns `&selected->target`. `Texture` docs at `texture.h:56-63` claim pointer stability for the `Texture` object across `recreate()`/`create()`/`destroy()` — but **`Framebuffer::destroy()`** on the parent invalidates the inner `Texture&` only if you look up via `getColorTexture()` after the destroy. The `Framebuffer` itself, however, is a value member of `FrameCacheEntry` so its address is stable **as long as the entry's `target` is not assigned-from a moved-into value or destroyed in a way that ends the `Framebuffer`'s life.** The `ensureTarget` path (`frame_cache.cpp:302`) calls `entry.target.destroy()` then `entry.target.create(...)` — that doesn't move the `Framebuffer`; it stays at the same address. So the *address* is stable.

**The real risk:** `acquireWriteTarget` can return a pointer to an entry that gets *selected again* on the very next call. The caller writes into `entry.target` (via `GlHelpers::copyFramebufferColor` in the layer renderers) while another frame on a different key may pick the same entry via the LRU branch and call `entry.target.destroy()` + `entry.target.create(...)`. **Two writers, one FBO.** No mutex.

**Fix:** the cache currently assumes single-threaded use. Document that. Or, simpler, treat `acquireWriteTarget` as a "checkout" — only allow one outstanding writer per entry and have the caller call a `releaseWriteTarget(key)` before the next acquire. Or: **delete the layer-source cache path** (see A1) and only allow `PostEffectLayer` + `CompositionPreview` to go through the cache, because those have a strict "find → use → discard" lifetime.

### A3. Key match in `acquireWriteTarget` ignores the `valid` flag
**Where:** `frame_cache.cpp:223-228`:
```cpp
for (FrameCacheEntry& entry : m_entries) {
    if (entry.key == key) { selected = &entry; break; }
}
```
If the matching entry is currently an **in-flight reservation** (`valid=false`, `last_use_tick == m_current_tick`), we still grab it. The "in-flight reservation" guard only protects the *unmatched* path on line 235. **Concurrent reservation of the same key races.**

**Fix:** add `&& !entry.valid` (or check `last_use_tick != m_current_tick`).

### A4. `invalidateComposition`/`invalidateLayer`/`invalidateAll` keep the GL resources
**Where:** `frame_cache.cpp:351-398`. Setting `valid = false` keeps the FBO alive in the slot. After a project-level `invalidateAll()` (called by `loadProjectFromFile`, `io_payloads.cpp:135`, `project.cpp:437`, etc.) every slot still holds its old FBO. **GPU memory leak across project reloads.** Next project allocates 8 fresh FBOs on top.

**Fix:** `invalidateAll` should also call `release_entry_storage` on every entry. The pool stays populated, but the FBO is destroyed. `invalidateComposition`/`invalidateLayer` can keep the cheaper `valid=false` since they only narrow the scope, but `invalidateAll` (which is the "wipe everything" case) should release.

### A5. `FrameCache` is not context-loss aware
**Where:** `renderer_context.cpp:80` calls `m_frameCache.shutdown()` on `onContextLost` (Android path only). On desktop (`#else` branch line 67-71), `onContextLost` returns early without calling `shutdown()`. The FBOs inside `m_entries` keep their old GL handles. **After a desktop context loss, the cache returns pointers to dead textures.** The contract is that the caller must restart the renderer (`renderer_context.cpp:90-94`), but the cache `valid` flags are still true, so any code that peeked into it pre-loss would crash on GL access.

**Fix:** make `onContextLost` (desktop) call `m_frameCache.shutdown()` and reset `m_frameCacheConfig` so `onContextRestored` can re-init. Also mark every entry `valid=false` even when we don't release (so a peeker that survives context loss at least misses, rather than dangles).

### A6. `acquireWriteTarget` over-walks `m_entries`
**Where:** `frame_cache.cpp:223-300`. Up to four O(N) passes per acquire: (1) match by key, (2) pick free invalid, (3) LRU selection of valid, (4) reclaim loop over budget. With 8 entries this is 32 walks in the worst case per layer per frame. For a 50-layer project at 60 fps that is 60·50·32 = 96 000 cheap operations per second — fine numerically, but it makes the contract harder to reason about.

**Fix:** keep two index structures: `m_entries` (FBO + size) and `m_free_indices` (stack of slot indices with `valid=false` and not reserved). One LRU helper. One reclaim loop.

### A7. `evicted_bytes` is double-counted in one branch
**Where:** `frame_cache.cpp:313-316` increments `evictions`/`evicted_bytes` for the *selected* entry, but `release_entry_storage` (line 80-83) also increments for entries that get reclaimed for budget. In the path where `selected_replaces_existing_valid == true` and the budget loop ran, the selected entry is NOT in the budget loop, so there's no double count there. **But** when `cleanupForBudget` runs again later (e.g. on store), the previously-evicted entries are not in the cache anymore, so no double count. OK — false alarm. Skipping.

### A8. `m_current_tick` rollover is racy with the LRU comparison
**Where:** `frame_cache.cpp:400-413`. On rollover, all `last_use_tick` are reset to 0, then `m_current_tick` becomes 1. Any cache hit/eviction between rollover and the next `beginFrameTick` will set `last_use_tick = 1`, but the in-flight reservation check `last_use_tick == m_current_tick` becomes trivially true for the rest of the tick. Minor.

**Fix:** the rollover should be `m_current_tick = 1` and not touch the entries' ticks — let the natural eviction sort itself out over the next N frames.

### A9. The cache "FrameCacheConfig{8u, 64u}" rejects everything >8K
**Where:** `renderer.h:176`. With 64-MP budget per entry, a 4K-UHD (3840×2160 ≈ 8.3 MP) layer just barely fits. A 4K *composition* (33 MP) is rejected. The default config is tuned for an SD-era workload.

**Fix:** parameterize via `EngineInitParams` (or a separate `EngineCacheConfig`) so tests and headless builds can override, and the production default can match the project (4K+ is table-stakes for a 2026 motion app).

### A10. Stats counters in `acquireWriteTarget` are misleading
**Where:** `frame_cache.cpp:313-318` and `:294-299`. The `evictions` counter is incremented for "this slot is being reused" and for "this slot was reclaimed to make room", but `stores` is only incremented in `markFilled`. So the diff `hits - stores` is a meaningful hit-rate only if every store succeeds and every acquisition is followed by a `markFilled` — which is not enforced. **Stats are advisory only and that's fine, but call it out in the doc comment.**

---

## B. `DiskFrameCache` (disk) — bugs, smells, churn, leaks

### B1. Disk cache is silently per-process-uncoordinated
**Where:** `disk_frame_cache.cpp:158-247` (`store`), `disk_frame_cache.cpp:86-156` (`loadInto`). No per-file locking, no advisory file lock. **Two renderer instances in the same process (e.g. main + headless thumbnail) WILL trample each other** on the same key.

**Fix:** at minimum, document the single-writer contract. Or: serialize via a `std::mutex` member on the cache, since `LayerPostProcessor` is one owner today and it never goes off-thread, this is cheap insurance.

### B2. `store` calls `cleanupForBudget` twice
**Where:** `disk_frame_cache.cpp:203` (before write) and `:245` (after write). Each call does a full `fs::directory_iterator` walk over the cache root. **2× the disk I/O per store, no actual benefit** — the second call has `incoming_bytes = 0` and a `keep_path` for the just-written file, so it can only remove *other* files that were added in between (impossible — same process, single owner) or have shrunk (impossible). **The second call is dead work.**

**Fix:** delete the post-write `cleanupForBudget` call.

### B3. `cleanupForBudget` is O(N²) in the worst case
**Where:** `disk_frame_cache.cpp:321-357`. Outer `for` over entries, inner `fs::remove` (a syscall). Each call to `scanEntries` is also O(N). For 10K cached entries and a single 4K store, that's 10K stats to scan then up to 10K `remove` calls.

**Fix:** maintain an in-memory `m_index` (`std::unordered_map<std::string, CacheFileEntry>` or sorted vector) populated lazily on first scan and kept in sync on `store`/`remove`. Or: pre-shard the cache by `hashHex[0..1]/hashHex[2..3]/hashHex.rgba` (256² = 65 536 dirs) — Windows folder enumeration gets cheap, and LRU eviction is per-shard.

### B4. Disk cache files are not sharded
**Where:** `disk_frame_cache.cpp:267-272` — `makeDisposableCachePath` joins `root + hashHex + ".rgba"`. Single flat directory. **Windows NTFS, ReFS, and SMB all slow down past a few thousand files in one dir.** `m_byte_scratch` upload also has to walk all of them.

**Fix:** shard by `hashHex[0..1]/` or use the first byte as a subdir. One line in `makeDisposableCachePath`.

### B5. `store` allocates a `file_bytes` vector that is `header + payload` then `memcpy`s both buffers in
**Where:** `disk_frame_cache.cpp:229-235`. We have `m_byte_scratch` (top-to-bottom RGBA) and we have `&header` on the stack. We copy both into a *third* buffer. **Triple-buffer pattern in CPU memory**: `m_byte_scratch` (readback landing), `file_bytes` (the assembly), and the fstream internal buffer.

**Fix:** write header + payload directly to the ofstream with two `out.write()` calls. The header is POD and 64 bytes; no need to assemble.

### B6. `loadInto` keeps `m_byte_scratch` alive even after `uploadTopToBottomRgba8` returns
**Where:** `disk_frame_cache.cpp:133-152`. The scratch is a member, so it persists. After the call, the `target` texture is on-GPU, but `m_byte_scratch` still holds the bytes. **For a 4K frame, that's 32 MB of CPU RAM held per cache instance until the next load or `shutdown`.**

**Fix:** `m_byte_scratch.clear()` and `m_upload_byte_scratch.clear()` at the end of `loadInto`. They're only needed during the call.

### B7. `uploadTopToBottomRgba8` row-flip in C++ for the GL_UNSIGNED_BYTE path
**Where:** `disk_frame_cache.cpp:420-435`. We do `height` row copies of `width*4` bytes each in C++ to flip top-to-bottom → bottom-to-top, then `texture->update(...)`. For 4K: 2160 copies of 15360 bytes ≈ 32 MB memcpy. **This is on the render thread.**

**Fix:** write the file with rows already in GL order, or skip the flip and use a row-stride flag in the file. A direct `glTexSubImage2D` with `UNPACK_ROW_LENGTH` + reading the file in GL-friendly order is what every GL-based loader does. Even better: write the file bottom-to-top (the same order glReadPixels produces) and read it back as-is with no flip.

### B8. The GL_FLOAT branch in `uploadTopToBottomRgba8` is per-pixel C++ arithmetic
**Where:** `disk_frame_cache.cpp:438-464`. Nested loop, divide by 255 per channel per pixel. For a 4K float target: 8.3M divides. **On the render thread.** The same conversion can be a one-liner shader if you `glReadPixels` into a half-float or 8-bit intermediate and let the driver convert.

**Fix:** if you must support `GL_FLOAT` targets, normalize in a `glPixelTransferf` path or write a tiny `RGBA8 → RGBA32F` blit shader. If you don't need `GL_FLOAT` targets (and most disk cache uses are `PostEffectLayer` into a straight RGBA8 framebuffer), **delete the entire `GL_FLOAT` branch** and fail fast. Today's callers all ask for `GL_RGBA8`.

### B9. `loadInto` does not check that the on-disk pixel format is the same as the in-memory one
**Where:** `disk_frame_cache.cpp:108-118`. The header says `RGBA8` and `color_space = Linear`. We trust it and `texture->update(...)` directly. **If the caller passes a `GL_RGBA16F` target, we just uploaded 8-bit ints to a float texture with no conversion, silently producing wrong pixels.**

**Fix:** add `desc.type == GL_UNSIGNED_BYTE` check (and reject otherwise) at the top of `uploadTopToBottomRgba8`, or convert properly. Right now we have a partial check at line 420, but `loadInto` doesn't pre-validate `target.getColorTexture()->getDesc().type`.

### B10. `header.payload_bytes` is fully redundant
**Where:** `disk_frame_cache.cpp:46, 124-126, 227`. We write the field, then read it back, then check `expected_payload == pixel_bytes(w, h)`. We could just compute and not store the field, or store `width × height` and avoid the second check. **8 bytes per file × 10 000 files = 80 KB. Not a leak, just pointless.**

### B11. `cleanupForBudget` over-removes when `keep_path` is empty
**Where:** `disk_frame_cache.cpp:321-357` — `auto over_budget = [&]() { return total_bytes - keep_bytes + incoming_bytes > m_config.max_bytes; };` When `incoming_bytes == 0` and `keep_path` is empty (the `trimToBudget` path), the function still walks and removes. Fine. But the call from `trimToBudget` is also called from `LayerPostProcessor::shutdown` — **wait, it's not.** The disk cache shutdown path is `m_disk_cache.shutdown();` (line 47 of `layer_post_processor.cpp`), which only clears scratch buffers, NOT the cache files. **Files persist past process exit and across runs, which is intended, but `trimToBudget` is never called automatically.** Stale files from old layer IDs are kept until budget pressure forces them out.

**Fix:** call `trimToBudget` on layer-creation/deletion, or on first store of a session.

### B12. Invalidate path is RAM-only — disk entries stay
**Where:** `frame_cache_invalidator.cpp:23-99` and all the callers in `renderer_project_session_*.cpp`. We invalidate the RAM cache (correct), but the disk cache files remain, taking disk space. **Disk leak across invalidations.** Eventually `cleanupForBudget` reclaims them, but only when a new store triggers it.

**Fix:** `FrameCacheInvalidator` should hold a reference to the `DiskFrameCache` and call `trimToBudget` (or a new `invalidateComposition(composition_id)` that scans and removes matching files) on every composition invalidation. Or: on `invalidateAll`, run `m_disk_cache.cleanupForBudget(0, "")` to honor the budget.

### B13. The `last_use_tick` semantics on disk and RAM are different
**Where:** `disk_frame_cache.cpp:154` — `fs::last_write_time` is updated on every `loadInto`. RAM cache uses `last_use_tick = m_current_tick` on every `find` hit. **Disk cache LRU is dominated by reads, RAM cache LRU is dominated by hits.** If a file is hot, it never gets evicted from disk; if an FBO is hot, it never gets evicted from RAM. **Inconsistent policy.**

**Fix:** pick one LRU definition. RAM LRU is fine. Disk should be "least recently *stored*" or "least recently *loaded*", but be consistent across the two tiers.

### B14. Cache file mtime resolution is filesystem-dependent
**Where:** `disk_frame_cache.cpp:63-67`. We use nanosecond timestamps from `fs::file_time_type` for the LRU order. **NTFS has 100-ns resolution, FAT32 has 2-second resolution, ReFS is 100 ns.** On FAT32, all 10K cache files might have the same `last_write_ns`, and the tiebreak is `path < path` — basically a random subset. Not a bug per se, but the LRU order becomes meaningless on low-resolution filesystems.

**Fix:** maintain a separate `mtime` index in the cache file (or in a sidecar `index.json`) for ordering.

### B15. `cleanupForBudget` deletes *while* the new file is being written
**Where:** `disk_frame_cache.cpp:203` runs cleanup with `incoming_bytes = entry_bytes` and `keep_path = path` (the new file's eventual path), but at this point **the new file does not exist yet.** So `keep_path` doesn't match anything, and the budget loop is computing on a phantom entry. The math is correct (the loop accounts for `incoming_bytes` and `keep_bytes`), but the `keep_path` semantics are confusing. **No actual bug, just a read-it-twice moment.**

### B16. `scanEntries` on every store + every `trimToBudget`
**Where:** `disk_frame_cache.cpp:274-319`. `fs::directory_iterator` is the only way to enumerate, and we do it on the render thread. **No in-memory index.** For a busy project this is the dominant cost of `store`.

**Fix:** load the index once on first use, mutate on `store`/`remove`, persist on `shutdown`.

### B17. Write path uses a `.tmp` + rename, but a crashed write leaves the `.tmp` behind
**Where:** `disk_frame_cache.cpp:359-389`. `fs::rename` overwrites on POSIX, fails on Windows if the target exists. We do `fs::remove(path); rename(tmp, path);` — but if the process crashes between remove and rename, **the cache file is gone.** Not a bug, just a durability loss for a cache.

**Fix:** acceptable for a cache. Document it.

### B18. `DiskFrameCache::shutdown` doesn't remove files
**Where:** `disk_frame_cache.cpp:253-258`. Cache is persistent across runs. **No way to clear it from the engine.** Users have to delete `%APPDATA%\AnimationAPP\frame_cache/` by hand. Add a `clearAll()` method.

---

## C. `LayerPostProcessor` — bugs, smells, redundant work

### C1. `executeEffectStage` always stores to disk cache, even when the effect chain is a no-op
**Where:** `layer_post_processor.cpp:212-214`:
```cpp
if (request.cache && request.cache_key) {
    m_disk_cache.store(*request.cache_key, *stage_output);
}
```
There's no guard for "did the effect chain actually do anything". If the effect is enabled but `executeEffectChain` returns the same source framebuffer, we still call `store` — which does a full GL readback + file write. **Hot-path disk I/O for layers whose effect is identity.**

**Fix:** in `executeEffectChain`, return `applied_effect` separately. Skip the `store` when `!applied_effect`.

### C2. Disk store happens *after* the in-RAM markFilled
**Where:** `layer_post_processor.cpp:206-214`. `markFilled` runs first (line 208), then `store` (line 213). If the user scrubs back to the same frame on the next render, the RAM cache hits and the disk store was *unnecessary* for the immediate future. **But the disk entry still gets written on every miss.** That's fine if the disk store is cheap, but it's not (see B).

**Fix:** only write to disk if the layer is not currently being edited. Or: only on `markFilled` to a "real" key, not the temp in-flight one. Today, the same key is used for both RAM and disk.

### C3. When the in-RAM cache misses and the disk hits, we copy into the FBO via a row-flip + GL upload
**Where:** `layer_post_processor.cpp:124-155` → `disk_frame_cache.cpp:392-467`. The `uploadTopToBottomRgba8` is the slow path (see B7/B8). **A 4K RGBA8 frame from disk takes ~30ms of pure C++ row-flip + GL upload on a desktop CPU.** That's enough to drop a 60-fps frame.

**Fix:** see B7/B8.

### C4. `loadEffectResultFromDiskCache` returns a pointer to either the RAM cache FBO or the local `m_effect_output`
**Where:** `layer_post_processor.cpp:124-155`. The caller (`executeEffectStage`) returns this pointer via `out_stage->output_framebuffer`, and the layer renderers then use that FBO as the source for downstream compositing. **The FBO is owned by the cache (or by `m_effect_output`), but the caller has no idea which.** When the next render tick runs, the cache can evict/replace the entry, and the layer compositing that was deferred (in `composition_renderer.cpp:683-742`) can be using a stale FBO. **Real aliasing bug.**

**Fix:** after the cache returns a framebuffer, the caller should `markUsed` it (push the LRU). Currently we do that in `find`, but the disk path returns `&m_effect_output` which is never marked.

### C5. `executeEffectChain` ping-pongs between `m_effect_output` and `m_effect_scratch` in a way that requires a `uv_transform` argument
**Where:** `layer_post_processor.cpp:252-321`. The `uv_transform` is always identity (`layer_post_processor.cpp:275`). **Dead argument.**

**Fix:** remove the parameter. (The pass supports it; just stop passing it.)

### C6. `executeEffectChain` returns the same `current_src` if `applied_effect` is false
**Where:** `layer_post_processor.cpp:313-317`. Then the caller (line 205) uses `*effect_result` as `stage_output` and writes it to the cache. **We cache the un-processed layer source as the post-effect result.** Subsequent renders hit this cache, return the un-processed source, and the post-process path skips recomputation — fine, but it means **the on-disk entry is the raw source, not a post-effect result.** This is a semantic ambiguity: the file on disk is named for the post-effect key but contains pre-effect pixels if no effect was applied. Not a bug because the in-RAM key has the same `effect_revision` and would hit too, but **the disk file is misleading.**

**Fix:** in `executeEffectStage`, only call `m_disk_cache.store` if `applied_effect`. Skip storing the no-op case.

### C7. `LayerStepResult::from_cache` is set for both RAM hits and disk hits, but never for the "cache miss + just write" path
**Where:** `layer_post_processor.cpp:175-179` (RAM hit), `:152-153` (disk hit → goes through `loadEffectResultFromDiskCache`). After `markFilled` (line 208), `from_cache` stays `false`. So a render that just populated the cache reports `from_cache: false` in its step list. **Telemetry/observability bug.** Not visible to the user but the `RenderPlan` trace will under-report cache effectiveness.

**Fix:** set `out_stage->from_cache = true` after the store-and-markfilled path, or refactor to a tri-state.

---

## D. `CompositionRenderer` and the key-builders — bugs, smells, redundant work

### D1. `build_layer_stack_revision` is huge and called every render
**Where:** `composition_renderer.cpp:85-201`. This walks every layer of every composition recursively, hashing all keyframe data, all animation channel data, all exposure data, the full transform, and the recursive child composition. **For a 30-frame project with 20 keyframed layers, this is hundreds of thousands of hash combines per render tick, just to compute a `layer_stack_revision` that almost never changes.**

**Fix:** cache the `layer_stack_revision` on the `Composition` itself. Bump it on any structural change (which the existing edit commands already detect via `invalidateComposition`). Read it instead of recomputing.

### D2. `make_layer_source_key` + `make_post_effect_key` + `effect_revision_for_frame` are **duplicated three times**
**Where:**
- `raster_layer_renderer.cpp:31-82` (raster)
- `composition_layer_renderer.cpp:15-78` (composition-layer)
- `media_layer_renderer.cpp:14-82` (media)
All three define `effect_revision_for_frame` with identical bodies. All three define `make_layer_source_key` with the same skeleton but different identity fields. All three define `make_post_effect_key` identically.

This is a direct violation of the AGENTS.md simplicity philosophy ("If the answer is weak, do not add the abstraction."). It also means: any bug fix to the cache key (e.g. adding a new revision field) has to land in three files.

**Fix:** move to `rendering/composition/frame_cache_key_builders.h` and consolidate. Each builder takes a small "source identity" struct.

### D3. `CompositionPreview` cache key is missing `source_desc_revision`
**Where:** `composition_renderer.cpp:400-415`. The composition-preview key is built from `composition_revision` + `layer_stack_revision` + `onion_skin_revision` + `settings_revision`. It does NOT include the individual layer `content_revision` or `effect_revision` — those are baked into `layer_stack_revision` only if every layer in the stack is hashed, which is what `build_layer_stack_revision` does. So the key is correct, but it depends on `D1` being correctly bumped.

**Fix:** see D1. Add a fast-path that uses the cached `layer_stack_revision` and only recomputes when a relevant command invalidates it.

### D4. `hash_frame_cache_key` and `FrameCacheKey::operator==` process all 18 fields
**Where:** `frame_cache.cpp:100-122`, `frame_cache.h:39-59`. For an `CompositionPreview` key, `child_composition_id` / `child_composition_revision` / `drawing_id` / `effect_revision` / `mask_revision` are always zero. For a `LayerSource` key, `child_composition_revision` is always zero. **Pure waste.**

**Fix:** per-tier key structs, or a `bool operator==(const FrameCacheKey&, const FrameCacheKey&)` that returns early on the tier and skips the zero fields.

### D5. `markFilled` walks the entire cache looking for a match
**Where:** `frame_cache.cpp:331-348`. O(N) on every fill. For 8 entries it's nothing, but if we increase the entry count, this becomes a hot spot.

**Fix:** hash-map from `key.hash()` → slot index. Add a `m_lookup` member.

### D6. The `composition_layer_renderer` always copies the child output into a cache FBO via `copyFramebufferColor` — even for the first render where the source is brand new
**Where:** `composition_layer_renderer.cpp:181-190`. Same pattern in `raster_layer_renderer.cpp:191-200` and `media_layer_renderer.cpp:154-163`. **Every frame, every layer, we do a full-screen blit into the cache.** For 4K: 32 MB of GPU bandwidth per layer per frame.

**Fix:** when `cache->find` misses AND we don't expect the same source to be needed again soon (e.g. while scrubbing), skip the cache write. The current code unconditionally writes. A simple `if (m_use_tick - entry.last_use_tick > some_threshold)` heuristic would help.

### D7. `renderWithCache` checks the `CompositionPreview` cache, but `m_compositor.setCurrentOutput(cached)` makes the cache entry the *current output*
**Where:** `composition_renderer.cpp:417-435`. **The caller (`Renderer::renderActiveCompositionFrame`) then calls `presentCompositionWithOverlay(*composition_output)` which uses `composition_output` as the source for the present pass.** But the present pass reads the FBO. **If the cache evicts/replaces this entry later, the next present will be drawing a different (or invalid) FBO.**

**Fix:** after the cache hit, the composition renderer should `markFilled` (or `markUsed`) on the key. Currently it doesn't.

### D8. `invalidateCompositionAndParents` is O(N²)
**Where:** `frame_cache_invalidator.cpp:23-58`. For every composition in the BFS, we scan `m_document->compositions` and for every composition we do `std::find` over `invalidated`. The outer loop is O(C), the inner is O(C × L) where L is layers per composition, and `std::find` is O(C). Total O(C² × L). **Called on every effect add, every keyframe change, every property change — i.e. hundreds of times per session.**

**Fix:** pre-compute a reverse-dependency map ("composition X is referenced by Y, Z") at project load, update it on every structural change, walk the map in O(1) per dependent.

### D9. `invalidateCompositionAndParents` is also called when the change is local-only
**Where:** `renderer_project_session_timeline.cpp:487` calls `invalidateLayerAndParents` for layer changes. But `invalidateCompositionAndParents` is called for things like `setLayerLabelSlot` (`renderer_project_session_project.cpp`), which is purely cosmetic. **Wasted invalidation thrashes the cache.**

**Fix:** audit each caller. `setLayerLabelSlot`, `setLayerName` etc. should not invalidate the cache.

### D10. No composition-preview cache hit on first frame after invalidation
**Where:** `composition_renderer.cpp:452-462`. If `acquireWriteTarget` returns null (cache full or zero-cap), we fall through to `renderComposition` (no cache). **But we never retry the cache on a later frame.** This is OK behaviorally but means once a cache is saturated, the `CompositionPreview` cache is effectively disabled.

**Fix:** add stats: a `skipped_due_to_target_unavailable` counter. Useful for diagnosing why the cache isn't helping.

---

## E. FFmpeg (`media_decoder.cpp`, `media_decode_session.cpp`) — leaks, churn, redundant work

### E1. `read_image_rgba8(path)` opens a fresh `AVFormatContext` and decoder per call
**Where:** `media_decoder.cpp:622-651`. For an image sequence with 1000 frames, this is 1000 `avformat_open_input` + `avformat_find_stream_info` + `avcodec_find_decoder` + `avcodec_open2` cycles on disk. **For an image sequence where every frame is a JPEG with the same parameters, this is the dominant cost.**

**Fix:** introduce a `MediaDecodeSession`-like owner for still images / image sequences, similar to the video session, that opens once and reuses. The infrastructure is already there in `MediaDecodeSession`; the read paths just don't use it.

### E2. The `FfmpegFrame::owned_buffer` field is dead weight in the read path
**Where:** `media_decoder.cpp:74-89`. Set only by the encoder path (line 525). The decoder path doesn't set it. The destructor checks it. **8 bytes + branch on every read.**

**Fix:** remove the field. The encoder can hold its own `av_image_free` scope.

### E3. `decode_first_frame_to_rgba8` loops through every packet in the file
**Where:** `media_decoder.cpp:302-395`. For a video file with audio + video streams, this reads ALL audio packets and unrefs them before the video. For a multi-stream file, the function does `av_read_frame` in a tight loop, sending only video packets to the decoder. **Works, but slow for big multi-stream files.** Better: use `avformat_seek_file` or `av_index_search_timestamp` to jump near the first video packet.

**Fix:** for image inputs, this is fine. For video/image-sequence inputs (which today only flow through `MediaDecodeSession`), this is a moot point because they don't go through `read_image_rgba8`. So: **just document the path is for "first image frame only"** and use a separate code path for video.

### E4. `init_ffmpeg_once` is duplicated in two files with two different implementations
**Where:** `media_decoder.cpp:119-124` (uses `std::once_flag`), `media_decode_session.cpp:32-39` (uses a bare `bool`). Same effect, different mechanism. The bare `bool` in `media_decode_session.cpp` is a data race in C++17 (relaxed atomicity).

**Fix:** move `init_ffmpeg_once` to a shared header. Use the `std::once_flag` version.

### E5. `acquireVideoSession` LRU eviction can stomp the session the user is currently scrubbing on
**Where:** `media_source_resolver.cpp:660-676`. The LRU evicts the *least* recently used. If the user has 4 video layers visible and adds a 5th, the 5th's `target` slot is filled with a new session, but the previous 4 are still in the LRU order. **Adding the 5th doesn't evict anything, but opening the 5th resets `m_use_tick` to its current value +1.** OK, not a real bug.

But: when 5+ videos compete, eviction is LRU by `last_use_tick`. **If the user just opened a new project and is hovering over a 5th video layer, that layer is "recently used" and won't be evicted; but the 1st video layer (which the user has been ignoring) is.** That's intended. OK.

### E6. `MediaSourceResolver::m_resolved_sources` and `m_video_sessions` grow unboundedly
**Where:** `media_source_resolver.cpp:313-319` (`resolveSource` adds a new entry on URI miss) and `:660-664` (`acquireVideoSession` adds a new entry on miss). **Neither vector is ever compacted.** Only `shutdown()` clears them. **Long-running sessions leak.** For a project that imports 1000 image-sequence frames, the `m_resolved_sources` vector grows to 1000 entries even if only 10 are currently in use.

**Fix:** bound the size or evict by LRU. The `m_video_sessions` already has LRU; `m_resolved_sources` does not.

### E7. `MediaSourceResolver::m_use_tick` could overflow
**Where:** `media_source_resolver.cpp:104` — `std::uint64_t m_use_tick = 1u`. Same rollover concern as `FrameCache::m_current_tick`. **No rollover handler.** At 60 fps, overflow is in ~9.7 billion years. Academic, but worth a comment.

### E8. `MediaDecodeSession` keeps `current_frame` and `lookahead_frame` in CPU RAM forever
**Where:** `media_decode_session.cpp:414-415, 803-823`. Each `VideoFrameCache` is a full RGBA8 `ImageRgba8` (~32 MB at 4K). With `kMaxVideoSessions = 4`, that's **256 MB of CPU memory held idle per session**. There's no config knob to shrink it.

**Fix:** make the lookahead a single `std::optional<ImageRgba8>`, or hold only the *metadata* of the lookahead and re-fetch on demand. Or: drop the lookahead entirely and re-seek on every scrub step.

### E9. `MediaDecodeSession::reset()` re-allocates every RAII wrapper by value-assign
**Where:** `media_decode_session.cpp:417-436`. `sws_context = FfmpegSwsContext{};` is a move-assign from a default-constructed value. The default ctor doesn't allocate, the move-assign moves. Fine, but the sequence of assignments looks like it could be one call to a private `clearMembers()`.

**Fix:** cosmetic. No bug.

### E10. `acquireVideoSession` size of `kMaxVideoSessions = 4` is hard-coded
**Where:** `media_source_resolver.cpp:16`. No config. **For a project with 6 video layers, the 5th and 6th thrash 4 sessions: every render opens a fresh format context, finds the best stream, allocates a codec, opens it, and (for hardware) creates an HW device context.** That's ~50-200ms per open. For scrubbing, this is 50-200ms × (6-4) × 60 = 2.4-24 seconds of overhead per second of scrubbing. **Real perf cliff.**

**Fix:** parameterize via `MediaSourceResolver` constructor. Or: increase to 16-32 and let the LRU handle eviction. Or: detect "session for same source" and reuse the open format context.

### E11. `fallbackToSoftware` does a full reopen
**Where:** `media_decode_session.cpp:876-887`. On hardware decode failure mid-stream, we `openVideoFile(..., false, ...)`. This re-reads the file header, re-creates the decoder. The current frame is lost. **Acceptable for a fallback path, but it does mean a transient hardware glitch blows away the decoder state.**

**Fix:** keep the software context warm in parallel? Probably overkill. Document it.

### E12. `decodeFrameAtSeconds` returns `ImageRgba8` by value
**Where:** `media_decode_session.cpp:715, 834`. The `ImageRgba8` contains a `std::vector<std::uint8_t>` that gets copy-constructed. **For 4K that's a 32 MB allocation + copy.**

**Fix:** return a `std::shared_ptr<const ImageRgba8>` or use a caller-provided output buffer. The caller (`MediaSourceResolver::resolveCurrentFramebuffer`) is then forced to handle the lifetime.

### E13. The `MediaFrameUploadCache` (`media_frame_upload_cache.h`) is a *third* frame cache
**Where:** `media_frame_upload_cache.h:58-93`. The `MediaSourceResolver` uses a `MediaFrameUploadCache m_upload_cache;` to cache uploaded decoded frames. **This is a third frame cache, alongside `FrameCache` (composition/layer) and `DiskFrameCache` (post-effect).** Three caches, three LRU policies, three stats counters. The user asked for analysis of "frame cache (RAM AND disk)" but there's actually three tiers.

**Fix:** document the three-tier structure clearly. Consider consolidating `MediaFrameUploadCache` into `FrameCache` (it has the same `find`/`upload` interface, just with `MediaFrameUploadKey` instead of `FrameCacheKey`).

### E14. The decoded frame in `MediaFrameUploadCache` is keyed on 10 fields; many are redundant
**Where:** `media_frame_upload_cache.h:27-51`. `source_id` + `source_revision` already encode the URI + version. `stream_index`, `width`, `height`, `alpha_mode` could change without `source_revision` changing... actually, if the source file changes dimensions, the content_revision hint also changes. **The key is over-specified.** Adding more key fields means lower hit rate.

**Fix:** benchmark and remove redundant fields. At minimum, `source_id + source_revision + width + height + sampling_mode + source_frame_index` should be sufficient.

### E15. `MediaSourceResolver` decodes the frame into `ImageRgba8` then uploads via `MediaFrameUploadCache::upload`
**Where:** `media_source_resolver.cpp:617-620`. **The decoded pixels are in CPU RAM (`ImageRgba8`) and then uploaded to a GPU FBO.** The CPU copy is the cost. If we had a hardware decode path that wrote directly to a GPU texture (D3D11VA / D3D12VA / DXVA2 / QSV / CUDA — all listed in `media_decode_session.h:13-20`), the upload would be a `glInterop` copy, not a full pixel readback.

**Fix:** the `MediaDecodeBackend` enum implies this is intended. Wire it up. Currently, the hardware-backend selection is in `MediaDecodeSession::openVideoFile` but the upload path in `MediaSourceResolver` doesn't know about the GPU texture.

---

## F. Caller-side smells (renderers, project session)

### F1. `RasterLayerRenderer::renderLayer` and friends have **the same `find → acquireWriteTarget → copyFramebufferColor → markFilled` block 3 times**
**Where:** `raster_layer_renderer.cpp:181-200`, `composition_layer_renderer.cpp:171-191`, `media_layer_renderer.cpp:144-164`. **Identical control flow, different identity structs.** This is D2's cousin.

**Fix:** move to a helper `tryReadThroughCache(cache, key, width, height, source) -> const Framebuffer*`.

### F2. `Renderer::renderActiveCompositionFrame` skips the cache during live edit, but the bypass is silent
**Where:** `renderer.cpp:348-373`. `bypass_cache_for_live_edit` is true when `active_canvas->isDrawing() || needsContinuousRendering()`. The bypass calls `renderComposition` directly. **No stats counter, no log.** Difficult to know if the bypass is hurting or helping.

**Fix:** log or count bypass events.

### F3. `Renderer::m_frameCacheConfig{8u, 64u}` is a magic value
**Where:** `renderer.h:176`. Should come from `EngineInitParams` or a `EngineFrameCacheConfig` ABI field.

**Fix:** add to the ABI.

### F4. `Renderer::invalidateActiveCompositionFrameCache` does the wrong thing if no composition exists
**Where:** `renderer.cpp:306-316`. It calls `invalidateAll()` if there's no active composition, which is fine. But if the active composition's `id` is 0 (the default), it still tries to invalidate by id=0. **If any composition has id 0, it gets wiped.** This is more of a "by convention, ids are nonzero" situation, but worth a `if (composition->id == 0u) return;` guard.

### F5. `LayerPostProcessor` is held by value inside `CompositionRenderer`
**Where:** `composition_renderer.cpp:83-84` and `:297-307`. So it's owned by the composition renderer. The `DiskFrameCache` it holds is also held by value. **The `DiskFrameCache` root path is resolved on every `store` via `AssetResolver::instance().getDiskFrameCacheRoot()`.** `Utilities::getPrefDir` is called on every call. **For a 60-fps render with 10 post-effect layers, that's 600 prefs-dir lookups per second.** Mostly cheap, but `Utilities::getPrefDir` may walk the registry / `%APPDATA%` on Windows.

**Fix:** cache the root path in `DiskFrameCache` once. Resolved in `setConfig` or first `store`.

---

## G. The flow of a single frame, end-to-end, with the bad paths highlighted

```text
Renderer::renderFrame
  -> Renderer::renderActiveCompositionFrame
     -> FrameCache::beginFrameTick  (m_current_tick++)
     -> m_compositionRenderer.renderWithCache(m_frameCache, request)
        -> build_layer_stack_revision(...)         (D1 — recomputed every frame)
        -> build_composition_settings_revision(...)
        -> cache->find(key)                         (A1 — wastes work for LayerSource tier)
        -> if miss: cache->acquireWriteTarget(...)  (A3 — reservation race; A6 — multi-walk)
        -> renderCompositionToTarget
           -> per layer:
              -> raster_layer_renderer.renderLayer
                 -> cache->find(layer_source_key)  (A1)
                 -> cache->acquireWriteTarget(...)
                 -> GlHelpers::copyFramebufferColor  (D6 — full-screen blit per layer)
                 -> post_processor.process
                    -> executeEffectStage
                       -> m_disk_cache.loadInto(...)  (B7, B8 — slow row-flip + C++ arithmetic)
                       -> if miss:
                          -> m_disk_cache.store(...)
                             -> readback (glReadPixels) (B5 — triple buffer)
                             -> 2x cleanupForBudget     (B2, B3)
                             -> scanEntries (B16)
                             -> fstream write
     -> m_frameCache.beginFrameTick
```

---

## H. The shortest list of high-value fixes

1. **Delete the `LayerSource` RAM cache calls** in `raster_layer_renderer.cpp:181-200`, `composition_layer_renderer.cpp:171-191`, `media_layer_renderer.cpp:144-164` — they're dead code under default config. **(A1)**
2. **Cache `layer_stack_revision` on `Composition`** so `build_layer_stack_revision` doesn't recompute every frame. **(D1)**
3. **Delete the second `cleanupForBudget` call** in `DiskFrameCache::store`. **(B2)**
4. **Move `m_byte_scratch.clear()` / `m_upload_byte_scratch.clear()` to end of `loadInto`** to free 32 MB of CPU RAM. **(B6)**
5. **In `DiskFrameCache::uploadTopToBottomRgba8`, delete the `GL_FLOAT` branch** unless a real caller needs it. **(B8)**
6. **Bound `MediaSourceResolver::m_resolved_sources`** by LRU eviction; today it's an unbounded leak. **(E6)**
7. **Replace `FrameCacheInvalidator` O(N²) parent walk** with a reverse-dependency map. **(D8)**
8. **Consolidate `make_layer_source_key` / `make_post_effect_key` / `effect_revision_for_frame`** to one file. **(D2)**
9. **Tie `bypass_cache_for_live_edit` to a stat counter** so it's visible. **(F2)**
10. **In `executeEffectStage`, skip `m_disk_cache.store` when `applied_effect` is false.** **(C1, C6)**

---

## I. Things that are *not* bugs but are worth knowing

- `FrameCache::stats()` is useful for diagnosing, but counters can drift (see A10).
- The disk cache format is `.rgba` with a 64-byte header, version 1. There's a `static_assert` that the header is POD, which is correct. The format is versioned but has no migration story — fine since it's a cache.
- `m_currentTick` rollover at `uint64::max()` is a real edge case but is not a leak (line 400-413 handles it).
- The `LayerSource` cache in `DiskFrameCache` is **not** a thing — only `PostEffectLayer` writes to disk (see `disk_frame_cache.cpp:86, 158`). So layer-source rendering is RAM-only or no-cache. That matches the design.
- `read_image_rgba8` is one-shot. Image sequences go through it once per frame, so opening + closing a format context per frame is a real cost. But this path is rare (mostly `loadActiveRasterLayerFromFile`).
- `MediaSourceResolver::kMaxVideoSessions = 4` is hard-coded but never asserted. Tests don't exercise >4 video layers, so the eviction path is untested.
- The hardware decode backend enum exists, but the upload path in `MediaSourceResolver` always reads back to CPU. Hardware decode only saves the *decode* step, not the upload.