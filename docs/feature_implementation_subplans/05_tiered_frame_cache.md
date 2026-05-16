# Subplan 05: Tiered Frame Cache

## Scope

Turn current composition-only cache into a practical tiered cache foundation: streaming source frames from disk, memory cache for decoded/uploaded source frames, disk cache for expensive rendered paint/composition frames, and explicit invalidation by owner/revision.

## Current Anchors

- `FrameCacheTier` already names `LayerSource`, `PostEffectLayer`, `CompositionPreview`, and `CompositionExport`.
- Current `FrameCache` stores only GL framebuffers in memory and invalidates layer by clearing composition entries.
- Media import will introduce disk-backed source frames.
- Paint payloads and effects already carry revisions.

## Proposed Additions And Why

- `FrameCacheKey` expansion: include layer id, payload/media asset id, effect stack revision, mask revision, frame range, source revision, and scale/quality. Needed to avoid false hits.
- `DecodedFrameCache`: CPU RGBA frame cache for image sequence frames. Justified by disk IO and decode cost; keep bounded and direct.
- `DiskRenderCacheIndex`: small on-disk cache index for rendered paint/composition outputs. Justified because preview/export cache must survive memory pressure and avoid re-rendering heavy frames.
- `CacheBudget` plain config: memory bytes, disk bytes, entry count. Needed for predictable eviction.

Do not add a generic cache manager. Separate CPU decoded frames, GL framebuffers, and disk blobs because their lifetimes and ownership differ.

## Invalidation Matrix

Track 05 should turn this into tests before adding storage tiers:

| Change | Layer Source Tier | Post-Effect Layer Tier | Composition Preview Tier | Disk Cache |
|---|---|---|---|---|
| Active frame changes | Reuse matching source frame or miss by frame | Miss by frame | Miss by frame/onion state | Reuse only matching frame/key |
| Paint payload content changes | Paint runtime source revision changes | Invalidate affected paint layer/effects | Invalidate compositions containing layer | Reject stale entries by payload revision |
| Media source file/revision changes | Invalidate media asset/frame entries | Invalidate layers using asset | Invalidate compositions using layer | Reject stale entries by media revision |
| Layer transform/opacity/range changes | Usually unchanged | Invalidate post-effect only if transform is baked before effects | Invalidate composition preview | Reject stale entries by layer revision |
| Effect param/enabled/order changes | Unchanged | Invalidate affected layer post-effect | Invalidate composition preview | Reject stale entries by effect revision |
| Onion settings change | Unchanged | Unchanged unless onion is folded into source | Invalidate composition preview | Reject stale entries by onion revision |
| Viewport output size/quality changes | Miss by quality if source is scaled | Miss by quality/scale | Miss by output size/quality | Reject stale entries by output identity |

Keep the owner visible in code: decoded CPU frames are owned by the media/source path, GL FBO entries by renderer cache, disk files by app-cache path plus index. Do not centralize these behind a forwarding manager.

## Phase 1: Cache Key Audit

- Document every revision source: composition structure/render, layer transform/content/mask/effects, media asset, paint payload, onion skin, output size, quality.
- Add tests that each mutation changes the relevant key and does not change unrelated keys.
- Expand `FrameCacheKey` only where storage will actually use it in later phases.

Exit:

- False cache hits are test-covered before adding more cache tiers.

## Phase 2: Layer Source Memory Tier

- Cache uploaded layer source framebuffers for media sequence frames at current quality.
- Paint payload layer source can remain its runtime framebuffer; do not copy it into cache unless a measured problem appears.
- Invalidate media source entries by media asset revision and frame.

Exit:

- Scrubbing imported image sequence reuses decoded/uploaded frames within budget.

## Phase 3: Post-Effect Layer Tier

- Cache result after layer effects for a layer/frame/revision/quality.
- Use this for Gaussian Blur first.
- Do not cache while the active paint layer is currently drawing unless a stable snapshot revision exists.

Exit:

- Expensive Gaussian Blur does not rerun for unchanged frame/layer.

## Phase 4: Composition Preview Tier

- Keep existing composition preview cache but make invalidation targeted where possible.
- Include timeline active frame, onion settings, layer stack hash, and output size.
- Preview quality tiers: full/half/quarter. UI can come later, but key semantics should exist.

Exit:

- Composition preview cache cooperates with layer/effect cache instead of duplicating invalidation policy.

## Phase 5: Disk Cache

- Add disk cache for rendered composition preview/export frames and optionally paint payload snapshots.
- Store cache files under app cache/docs path, not project file unless explicitly exporting/packaging.
- Cache records contain enough identity to reject stale files without opening project schemas.
- Evict by budget and LRU.

Exit:

- App can restart or memory-pressure flush without losing all expensive preview cache.

## Phase 6: UI/Diagnostics

- Add cache status in bottom bar or timeline: cached/current/rendering/missing.
- Add clear cache command.
- Log cache hit/miss reason in debug mode.

Exit:

- User-visible preview cache behavior is diagnosable.

## Validation

- Native key/invalidation tests.
- WGL cache hit/miss tests for source, post-effect, composition.
- Disk cache tests with temp directory.
- Manual sequence scrub: repeated scrub should show fewer decodes/uploads.
