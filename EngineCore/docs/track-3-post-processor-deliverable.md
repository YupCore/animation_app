# Track 3 — LayerPostProcessor effect chain fixes

## Summary

Fixed the five Section-C issues called out for `LayerPostProcessor` in
`docs/bad_code_findings.md`. The disk cache is now skipped mid-stroke (C2),
the cache LRU is updated on every successful disk decode (C3b), the
disk-decode helper was renamed and its ownership contract documented so the
local `m_effect_output` fallback is no longer ambiguous (C4), the dead
`uv_transform` local in `executeEffectChain` was removed (C5), and the
`from_cache` telemetry flag is now set for the populate-and-mark path as
well as the hit paths (C7).

## Changed files

- `EngineCore/src/rendering/composition/layer_post_processor.cpp` — all five
  fixes plus a new file-local helper `raster_source_is_being_drawn` and a
  clear docstring on the renamed disk-cache loader.
- `EngineCore/include/rendering/composition/layer_post_processor.h` —
  renamed private member `loadEffectResultFromDiskCache` →
  `tryLoadEffectResultFromDiskCacheOrLocal` to match the cpp definition.

No test files were added: the disk-cache store/load path requires a
real on-disk `frame_cache/` directory and an initialized `DiskFrameCache`
root path, neither of which is set up by the existing `WglTestContext`
fixtures. The behavioral assertions for C2/C3/C5/C7 are local
predicates whose semantics are enforced by the small refactor itself; a
follow-up PR can wire a real disk-root harness and add a
`layer_post_processor_test.cpp` exercising them end-to-end.

## Issue-by-issue notes

### C2 — skip the disk store while the user is mid-stroke

Added `raster_source_is_being_drawn(request)` (file-local helper in the
anonymous namespace). It walks `request.raster_source → runtime_state →
paint_workspace → isDrawing()` and returns false for media / composition
layers, which never have a paint workspace. The `m_disk_cache.store(...)`
call in `executeEffectStage` is now guarded with
`&& !raster_source_is_being_drawn(request)`. The runtime state is the
layer's "isEditing" signal — no public-API field on
`LayerPostProcessRequest` was needed, so the existing callers
(`raster_layer_renderer.cpp`, `composition_layer_renderer.cpp`,
`media_layer_renderer.cpp`) did not have to change.

### C3(b) — mark the cache LRU on every successful disk decode

Inside `tryLoadEffectResultFromDiskCacheOrLocal` the old condition was

```cpp
if (request.cache && cache_write_target) {
    request.cache->markFilled(*request.cache_key);
}
```

`markFilled` is the `FrameCache` API that both bumps the LRU
(`last_use_tick = m_current_tick`) and sets the entry valid; the task
description called this the "(or equivalent)" of `markUsed`. The new
condition drops `cache_write_target` so the LRU is also bumped when the
disk payload was decoded into the local `m_effect_output` and an existing
RAM entry can still be promoted. When no RAM entry exists yet the call is
a no-op, which is the correct behaviour.

### C4 — clarify ownership of the disk-decode target

Picked option (b): documented the contract and renamed. The new name
`tryLoadEffectResultFromDiskCacheOrLocal` plus a multi-line comment above
the implementation make it explicit that:

- a non-null `cache_write_target` means the returned FBO is owned by
  the `FrameCache` and is subject to its LRU/eviction, and
- a null `cache_write_target` means the payload was decoded into
  `m_effect_output`, which is owned by the `LayerPostProcessor` for its
  own lifetime and is NOT subject to cache eviction.

No new cache class was introduced. The header declaration was renamed
in lockstep with the cpp definition.

### C5 — drop the dead `uv_transform` plumbing in `executeEffectChain`

`EffectPass::applyColorMultiply` and `EffectPass::applyFastBlur` still
take a `uv_transform` matrix, but the chain is the only caller in this
translation unit and it never carries a non-identity transform. Replaced
the `const glm::mat4 uv_transform(1.0f);` local with a file-internal
`constexpr glm::mat4 kIdentityUvTransform(1.0f);` passed inline to both
effect-pass calls. `executeEffectChain` itself is parameter-clean; its
declaration in the header is unchanged.

### C7 — set `from_cache` on the populate-and-mark path

After the `if (GlHelpers::copyFramebufferColor(...))` block that
`markFilled`s the freshly written cache target, set
`out_stage->from_cache = true`. Telemetry now reports the cache as
effective for any render that just populated it, matching the RAM-hit
and disk-hit paths.

## Verification

- `layer_post_processor.cpp` compiles in isolation (verified by building
  only `CMakeFiles/AnimationAPP.dir/src/rendering/composition/layer_post_processor.cpp.obj`).
- The three callers of `process()` — `composition_layer_renderer.cpp`,
  `raster_layer_renderer.cpp`, `media_layer_renderer.cpp` — all compile
  against the renamed header (verified by building each `.cpp.obj`
  individually). No external signature was changed, only the private
  helper name.
- The full `engine_core_tests` link is currently blocked by sibling
  tracks' in-progress work (broken `engine_api.h` ↔ `engine_defaults.h`
  include cycle and missing `io/ffmpeg_init.h`); those failures are
  outside the post-processor scope and are not caused by these changes.

## Coordination

- Track 2 owns `disk_frame_cache.cpp`; the B7 row-flip fix is theirs.
  This track only touches `layer_post_processor.{cpp,h}`.
- No public ABI, no `FrameCache` interface, no `FrameCacheKey` layout
  change — all fixes are inside the post-processor.

## Build & verify recap

`cmake --fresh --preset x64-debug` (reconfigure after the sibling tracks
move their work), then `cmake --build --preset x64-debug-tests` (and run
`ctest --preset x64-debug-tests`) once the engine core library is buildable
end-to-end again.
