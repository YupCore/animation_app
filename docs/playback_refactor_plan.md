# Playback Fix Plan

Goal: turn the playback hot path from a 24fps-feeling, UI-thrashy, input-killing loop into a boring, mostly-vsync-bound, input-respecting path. All line numbers reference the current `main` (or whatever HEAD you're on) unless noted. Every phase has a verify step before moving on.

## Sequencing Rationale

Phases 0-1 are low-risk correctness/cleanup that you can land in one PR each without touching the hot path semantics. Phases 2-3 are the actual hot-path changes (PBO, fire-and-forget, frame-cache bypass) and need careful per-frame verification. Phase 4 is media-only and can wait until a media-layer regression is filed. Phase 5 is opportunistic cleanup. Do not let a phase leak into the next one.

---

## Phase 0 — No-behavior-change cleanups (low risk, ship first)

### 0.1 — `vector<bool>` → `vector<uint8_t>` for `m_lastFrameTrace`
- **Files:** `EngineCore/include/rendering/renderer_frame_plan.h:52-54`, `EngineCore/src/rendering/renderer.cpp:493, 536`, plus any other `m_lastFrameTrace.*` call sites.
- **Change:** `std::vector<bool> m_lastFrameTrace` → `std::vector<std::uint8_t>`. `assign/resize` now allocate raw bytes; the bool semantics were never used. Update indexing with `static_cast<bool>(m_lastFrameTrace[i])` only at the *trace-summarizing* sites (e.g. `debugDump`, observability). If no summarizer actually needs `bool` conversion, leave as `uint8_t` end-to-end.
- **Guardrails:**
  - `grep -n "m_lastFrameTrace" EngineCore` to enumerate every consumer.
  - Add a unit test that pushes 30+ nodes through `RendererFramePlan` and asserts `m_lastFrameTrace.size() == m_lastFramePlan.size()` and that the per-index values are stable across two plan runs with identical inputs.
- **Verify:** `cmake --build --preset x64-debug-tests --target engine_core_tests && ctest --preset x64-debug-tests`.

### 0.2 — Pre-reserve `revision_stack` / `recursion_stack` / `layers` in `renderWithCache`
- **Files:** `EngineCore/src/rendering/composition/composition_renderer.cpp:515, 573, 705, 720, 864`.
- **Change:** Move `revision_stack`, `recursion_stack`, and `RenderPlanExecutionContext::layers` (or equivalent) to members of `CompositionRenderer` (or `thread_local` scratch) and `reserve(composition->layers.size())` once in `renderWithCache` before the loop. For `m_render_plan = execution.frame_plan`, change the assignment to a `std::move` if `frame_plan` is a `PlanList`; if it must stay a copy, `reserve` first.
- **Guardrails:** No behavioral change. Add a perf microbenchmark (`EngineCore/tests/composition_renderer_test.cpp`) that renders the same 30-layer comp 200 times and asserts no more than 1 reallocation of the scratch vectors (use `std::pmr` counters or a custom allocator hook).
- **Verify:** same as 0.1.

### 0.3 — Cache evaluated effects
- **Files:** `composition_renderer.cpp:261` (apply_layer_stack_frame_overlay), `EngineCore/src/rendering/composition/frame_cache_key_builders.cpp:13` (`effect_revision_for_frame`), `EngineCore/src/project/project_document.cpp:673`, `EngineCore/src/rendering/composition/layer_post_processor.cpp:330`.
- **Change:** Add a member `flat_hash_map<layer_id, std::vector<Effect>> m_evaluated_effects_cache` (or `absl::flat_hash_map`; use the `google/dense_hash_map` or `ska::flat_hash_map` already vendored — `grep -n "flat_hash_map" EngineCore/vendor` first). Populate lazily on first per-frame evaluation for each layer; invalidate when `set_layer_effects`, keyframe edits, or `m_projectSession.m_projectDocument.invalidateLayer` is called (extend the existing invalidator pattern at `EngineCore/src/rendering/composition/frame_cache_invalidator.cpp`).
- **Guardrails:** Pure refactor; semantics identical. Add a test that mutates one effect on layer B and asserts layer A's cached effects did not change, and that layer B's cached effects were re-evaluated exactly once for the next render.
- **Verify:** full engine_core_tests + a manual "play back 60 seconds, hit 60 fps" sanity.

### 0.4 — `markBackPressured` no-op + unreachable `presentationBusy` branch + `setPlaybackActive` write-before-stop
- **Files:** `lib/features/timeline/domain/timeline_timebase.dart:143`, `lib/features/timeline/application/timeline_panel_controller.dart:4728-4736, 1097-1105`.
- **Change:**
  - Either delete `markBackPressured()` (preferred — `PreviewBackPressureReason.commitBusy` already carries the signal) or make it increment a counter that surfaces in a debug build. If deleted, also delete the only two call sites in `timeline_panel_controller.dart:4624, 4629`.
  - Restructure the `reason` ternary to `if/else` so the dead `presentationBusy` branch disappears (or actually wire it if you decide to use it in Phase 1.3).
  - In `setPlaybackActive`, call `_stopPlaybackTimer()` *before* writing the new `playbackActive: true` state to avoid the brief tick where the state says "playing" but the timer is being torn down.
- **Guardrails:** All three are pure cleanup. Existing tests should pass unchanged.
- **Verify:** `flutter test test/features/timeline/`.

### 0.5 — `lastPresented*` dead fields
- **Files:** `lib/shared/engine/engine_presentation_status.dart:63`, `windows/runner/engine_plugin.cpp:3047, 3200-3203`.
- **Change:** the report says `presentation_status_.last_raster_copied` is already updated on the unlocked path (`engine_plugin.cpp:3200-3203`). Verify, and if so, the fix is in `engine_presentation_status.dart`: change `hasPresentedRequest` to actually compare `lastPresentedRequestId` against a passed-in `requestId` and stop returning `false` in production. Alternatively, delete the `lastPresented*` accessors from the public Dart API and remove the `lastPresentedFrameIndex` reading at `timeline_panel_controller.dart:4741`.
- **Guardrails:** Pick "make it work" over "delete it" if any debug panel reads these values. Confirm via `grep -n "lastPresented\|hasPresentedRequest" lib/` first.
- **Verify:** `flutter test`; manual: scrub during playback and watch the footer's "presented frame" diagnostic.

### 0.6 — `_FxParameterUiState` value equality + Riverpod `select` shrinks
- **Files:** `lib/features/right_panel/presentation/right_fx_panel.dart:1544-1552, 1660-1682`, plus `lib/shared/ui/layer_transform_editor.dart` (for `LayerTransformEditorPropertyState`).
- **Change:**
  - Add `operator ==` and `hashCode` to `_FxParameterUiState` keyed on `propertyState` (which itself needs the same treatment if missing — check) and `currentStoredValue` quantized to the parameter's `stepStored`. Quantization is important: an animating parameter re-evaluates continuously, and you want the row to update only when the displayed value would actually change.
  - Push the `select` from the whole row into a per-field leaf: replace the single `_effectParameterUiStateSelection(...)` consumer with 3-4 narrow selectors (animated, selected, keyPresent, currentStoredValue) consumed by individual row widgets. Use the existing `editor_rebuild_churn_test.dart` pattern.
  - Inside `_advancePlaybackFrame` (or rather `_applyPresentationStatus` at `timeline_panel_controller.dart:4738-4745`), skip the `state.copyWith` if no field actually changed. A tiny `TimelinePanelState._shallowPlaybackFieldsEqual` helper is enough.
- **Guardrails:**
  - `debugPrintRebuildDirtyWidgets` enabled during the manual test.
  - Existing widget test `test/features/right_panel/presentation/right_fx_panel_widget_test.dart` must still pass.
  - The new selectors must not increase the number of `state.activeFrame` watchers — that flag legitimately changes every frame.
- **Verify:** manual: open 5-effect stack on active layer, hit play, FPS counter in dev tools should not stutter; `editor_rebuild_churn_test.dart` should not see > 5 dirty widgets per playback tick on the right panel.

---

## Phase 1 — Correctness bugs (medium risk, but isolated)

### 1.1 — Split `activeFrameCommitInFlight` into playback vs scrub flags
- **File:** `lib/features/timeline/application/timeline_panel_controller.dart:4645, 4761`, `lib/features/timeline/domain/timeline_panel_state.dart` (add `activeFrameCommitInFlightForPlayback`), `lib/features/viewport/presentation/viewport_panel.dart:1019-1038, 721-731`.
- **Change:** introduce `state.activeFrameCommitInFlightForPlayback` (set/cleared in `_advancePlaybackFrame` / `_applyPresentationStatus` only). Keep the existing `activeFrameCommitInFlight` semantics for user-initiated scrubs (`_commitActiveFrame` at `timeline_panel_controller.dart:1122`, `_pumpScrubCommit` at `:1162, 1171`). In `_activeLayerAcceptsInputForTimelineState`, only check the scrub flag, not the playback one. This un-silences brush and transform input during playback — a real correctness fix.
- **Guardrails:**
  - The scrub-commit flip must still drive `handleInputTargetChange` to issue a pointer-cancel (so gizmo drags don't leak across scrubs). Keep the listener; it already only fires on the bool flip, so once the playback flag stops flipping, the listener stops firing during playback.
  - Add a widget test: trigger `setPlaybackActive(true)`, assert `viewportPanelController._activeLayerAcceptsInput` stays `true`.
  - Add a test: trigger scrub, assert the listener fires once.
- **Verify:** `flutter test test/features/viewport/ test/features/timeline/`; manual: in play mode, paint a stroke — it should appear.

### 1.2 — `PreviewPlaybackClock` deadline-based, not "current frame for elapsed wall clock"
- **File:** `lib/features/timeline/domain/timeline_timebase.dart:111-129` (`nextFrameForElapsed`), plus its caller in `lib/features/timeline/application/timeline_panel_controller.dart:4639`.
- **Change:** Replace the `(_startFrame + elapsedFrames) % duration` math with a *sequential* one:
  ```text
  next = timebase.nextFrameAfter(_lastCommittedFrame)
  if (next is overdue vs. the timer tick that fired):
      log "missed by N frames"  // optional, in debug builds
  return next
  ```
  The key invariant: never skip a frame, even if the engine falls behind. This makes 30 fps source play at 30 fps regardless of the Dart timer jitter. Bounded: cap the catch-up at e.g. 4 frames per tick to avoid one-tick avalanche after a 200 ms GC pause; do not silently drop.
- **Guardrails:**
  - Add tests in `test/features/timeline/domain/timeline_timebase_test.dart`:
    1. timer fires every 16 ms, engine takes 50 ms — assert we still request frames `0,1,2,...` in order, with one "missed" log.
    2. timer fires every 16 ms, engine takes 5 ms — assert we never request the same frame twice.
    3. wraparound: at `durationFrames - 1`, next frame is `0`.
  - The `playbackElapsed` derivation in `timeline_panel_controller.dart:4779-4782` must not be relied on for "what frame is it now" — remove that reading from anywhere that uses it for sequential decisions; use `_lastCommittedFrame` instead.
- **Verify:** `flutter test`; manual: 30 fps source during a hot backtrace, watch the readback-time spike collapse.

### 1.3 — Cancel in-flight `setPreviewFrame` on scrub commit
- **File:** `lib/features/timeline/application/timeline_panel_controller.dart` (`_pumpScrubCommit` and `_advancePlaybackFrame`).
- **Change:** Scrub currently races with in-flight playback. The simplest correct fix: on `_pumpScrubCommit`, bump `_playbackGeneration` (or a new `_scrubGeneration`) and skip the playback result if the scrub beat it. The currently-rendering tick will still produce a frame, but the next tick will see the scrub's `activeFrame` and re-align.
- **Guardrails:** Add a test where scrub is issued while a `setPreviewFrame` is in flight. The new `_applyPresentationStatus` must not advance `activeFrame` past the scrubbed frame.
- **Verify:** `flutter test`; manual: scrub mid-playback, no "backward" frames visible.

---

## Phase 2 — Frame cache + readback hot path (medium risk)

### 2.1 — `CompositionPreview` rolling-slot bypass
- **Files:** `EngineCore/src/rendering/composition/composition_renderer.cpp:506-589`, `EngineCore/src/rendering/composition/frame_cache.cpp:170-300`, `EngineCore/include/rendering/composition/renderer.h:177`.
- **Change:** Introduce a `FrameCacheTier::CompositionPreview` short-circuit in `CompositionRenderer::renderWithCache`:
  1. Build the key with `frame_index = 0` and a `single_rolling_preview` flag, or simpler: add `m_rolling_preview_slot` member on `CompositionRenderer` itself (not the cache). When the caller is the preview pump path (`CompositionRenderRequest` flags or a new `is_preview_pump` bool), skip the key lookup and write directly into the rolling slot.
  2. After render, the slot is the current preview frame. `present.frag`/readback consume from it.
  3. The 8-entry `CompositionPreview` cache budget is wrong for this usage. Either change the default to 1 (`renderer.h:177` — `max_entries` for `CompositionPreview` to 1, or set `max_megapixels_per_entry` so a single 1920×1080 entry fits) or just bypass the cache entry count for this tier and use the rolling slot.
- **Guardrails:**
  - The cache invalidators (`invalidateComposition`, `invalidateLayer`) must still flip `m_rolling_preview_slot` dirty so the next render re-runs.
  - If `present` is in `CompositionExport` tier, do not bypass — exports still need per-frame caching.
  - Add a test: render 30 sequential frames, assert no FBO reallocations and no `find()` linear scans (use a `m_find_call_count` debug counter).
- **Verify:** Manual: play 10s at 60Hz; check `m_stats.evictions` and `m_stats.misses` in the debug log; should drop to 0 during steady playback.

### 2.2 — Readback row flip via negative unpack instead of 1080 memcpys
- **Files:** `EngineCore/src/rendering/presentation/readback_buffer.cpp:32-62` (`copy_to` loop), and the `glReadPixels` call site in `EngineCore/src/rendering/renderer_presentation.cpp` (find via `grep -n "glReadPixels\|readPixels" EngineCore/src/rendering`).
- **Change:** Two options, pick one:
  - **(A, smaller)** Use `GL_PACK_ROW_LENGTH` and `GL_PACK_SKIP_ROWS` together with a vertically-flipped FBO copy via `glBlitFramebuffer` into a small readback-only FBO. Then read that FBO with `glReadPixels(0, 0, w, h, ...)` top-to-bottom with no row flip. Result: one `memcpy` of the whole frame, no per-row flip.
  - **(B, smaller still)** Bind the source FBO as `GL_READ_FRAMEBUFFER`, set `GL_PACK_ROW_LENGTH = w` and call `glReadPixels(0, 0, w, h, ...)` with a destination stride that already has the rows reversed — but this requires the caller to know the layout. The renderer already does the row flip for top-to-bottom display, so the *simplest* concrete change is to set `GL_PACK_ROW_LENGTH` and pass a flipped destination stride to `copy_to` to drop the loop. In `copy_to` replace the row loop with a single `std::memcpy` if `dst_stride == row_bytes` and the caller has already reversed rows in a wrapped destination.
- **Concrete recommendation:** go with (A). Add a private readback FBO in `RendererPresentation` sized exactly `outputWidth × outputHeight`, blit the presentation FBO into it flipped (`glBlitFramebuffer` with negative source Y), then `glReadPixels` on that FBO with no per-row work. The cost is one FBO blit + one synchronous readback per frame instead of one readback + 1080 memcpys. The blit itself is GPU-side and overlapable with the readback.
- **Guardrails:**
  - The presentation FBO must remain bound for the rest of the frame plan; only the readback step uses the helper FBO.
  - `copy_to` semantics must not change. Keep it as a stable boundary (`displayRows` top-to-bottom).
  - Add a pixel-regression test: render a 4×1 strip with distinct colors top-to-bottom; after readback, the destination bytes should have the same top-to-bottom order.
- **Verify:** Manual: instrument `RendererPresentation` with a `ScopedStopwatch` around the readback block. Should drop from `~3-5 ms` (1080p RGBA8) to sub-1 ms.

---

## Phase 3 — Async + bounded backpressure (risky, isolated behind flags)

### 3.1 — PBO for `glReadPixels`
- **Files:** `EngineCore/src/rendering/gl/gl_helpers.cpp:312` (current `glReadPixels` site), `EngineCore/src/rendering/renderer_presentation.cpp` (readback orchestration), `EngineCore/include/rendering/gl/gl_helpers.h`, `EngineCore/src/rendering/presentation/readback_buffer.{h,cpp}`.
- **Approach (keep it small):**
  1. Add a `ReadbackPboRing` class member on `RendererPresentation` with N=2 PBOs (`GL_PIXEL_PACK_BUFFER`), each `outputWidth × outputHeight × 4` bytes. The N=2 is a tradeoff: 2 = double-buffered (typical), 3 = triple-buffered (smoother on slow GPUs). Default to 2; expose as a config knob `m_readback_ring_depth`.
  2. Change the readback sequence to:
     - Bind PBO `i` as `GL_PIXEL_PACK_BUFFER`.
     - `glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);` — this is async; the driver writes into the PBO without stalling.
     - Advance `i = (i + 1) % N` immediately.
     - On the *next* readback tick (or after `kFramesInFlight` ticks), `glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo[(i+N-2)%N])`; `glMapBufferRange(... GL_MAP_READ_BIT)`; if the fence says it's ready, copy the bytes into the user buffer; `glUnmapBuffer`.
     - Use a per-PBO `glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0)` fence; check with `glClientWaitSync(timeout=0)` and treat `GL_TIMEOUT_EXPIRED` as "skip this frame, the engine will retry".
  3. **Bridge contract:** the C ABI `engine->readPixels(dst, stride)` returns the bytes *that were produced N frames ago*. This means the visible preview latency is `N × frame_period`. This is acceptable for the playback path (Dart doesn't need to know which exact frame it's reading). But for thumbnail/IO paths (synchronous "give me *this* frame's pixels") we need a different entrypoint — add `engine_read_pixels_sync` that uses the old path.
  4. The fence wait must be a hard timeout, not infinite: `glClientWaitSync` with a 1 ms budget. If expired, return false and let the engine retry next frame; this is a graceful degradation.
- **Guardrails (concrete, must hit all of these):**
  - **Latency disclosure:** the Dart layer must not assume "I requested frame F, I get back frame F's pixels." It already doesn't (it polls `getPresentationStatus` and uses `lastPublishedRequestId`). Verify that no Dart code reads the bytes and assumes frame-F semantics; the existing flow uses the result as a generic rasterized frame buffer.
  - **Context loss:** PBOs become invalid after `wglMakeCurrent(NULL)` / `engine_resize`. On resize, recreate the ring; flush any in-flight map. Add this to the `resize` path in `renderer_presentation.cpp`.
  - **Pixel ownership:** the `dst` buffer in `engine_render_frame` (`engine_api.cpp:643`) is owned by the host (`record->back_buf`). The host must keep it alive for at least N frames after the readback. Currently the host double-buffers in `record->back_buf` / `record->pres_buf` (`engine_plugin.cpp:3096-3103`) — that already gives 1 frame of slack, so the host must be expanded to 3 buffers (N+1) to match a triple-buffered PBO ring. **For 2-PBO mode, 3 host buffers is enough.**
  - **Resize mid-flight:** if `outputWidth × outputHeight` changes, flush the ring and re-allocate. Add a `RendererPresentation::flushPboRing()` helper called from `resize`.
  - **Test:** add a Windows GL integration test `EngineCore/tests/pbo_readback_test.cpp` that:
    1. Renders 5 frames with a forced readback each.
    2. Verifies that the bytes returned at frame T are *some* valid frame in the recent past, not necessarily T.
    3. Forces a resize between frames 2 and 3, verifies the test still completes without GL errors.
- **Verify:** Manual: turn the flag on, run a 60s playback, check `readback_time_us` in `getPresentationStatus`. Should drop from 3-5 ms to <0.5 ms on iGPU. RenderDoc trace should show async PBO writes, not blocking readbacks.

### 3.2 — Fire-and-forget `setPreviewFrame`
- **Files:** `windows/runner/engine_plugin.cpp:2226-2232, 2343-2357, 4653-4723`, plus the Dart side at `lib/shared/engine/engine_service.dart:1144` (`setPreviewFrame`) and its caller at `lib/features/timeline/application/timeline_panel_controller.dart:4649-4678`.
- **Change:**
  1. Add a `PostEngineTaskNoWait` variant (or accept a flag on `PostEngineTask`) that does not capture a `std::promise`. `setPreviewFrame` uses it: post the work, return `Success` immediately with the new `requestId`.
  2. Coalesce: a one-slot `std::atomic<uint64_t> m_last_preview_request_id` so that if a second `setPreviewFrame` arrives before the first one is picked up by the render thread, the render thread reads the *latest* one and skips the intermediate. This requires a small `PreviewRequestQueue` (single-slot with atomic swap) rather than a `std::queue`.
  3. The Dart `setPreviewFrame` no longer awaits render completion. It awaits MethodChannel `Success` (now immediate). The `then((request) { ... })` in `timeline_panel_controller.dart:4656-4663` still runs but now fires as soon as the platform thread accepted the task. The `_pendingPresentationRequest` is still the gating signal for "should I tick again?".
  4. `RunEngineTaskSync` itself: keep it for *all* other callers (`setActiveFrame`, save, load, composition settings). Only `setPreviewFrame` switches to fire-and-forget.
- **Guardrails:**
  - The fire-and-forget path must still record `last_requested` and `last_published` in `presentation_status_` for the existing `getPresentationStatus` reader.
  - On error inside the fire-and-forget task (e.g. `engine_set_active_frame` returns non-OK), the error must surface. Add a `PreviewRequest last_error_request` member and have `getPresentationStatus` include it.
  - The "no more than 1 in-flight" guarantee is now inverted: the *task* is in-flight briefly (until the render thread picks it up), but the *MethodChannel promise* resolves immediately. Test that the MethodChannel promise resolves in < 1 ms even when the engine is slow.
  - The `RunEngineTaskSync` removal must not affect `_setActiveFrameCommit` paths; only `setPreviewFrame` changes.
  - Test: in a test, slow the render thread to 100 ms per tick, fire 10 `setPreviewFrame` calls in a row; assert they all resolve on the Dart side in < 5 ms total, and the engine eventually renders the *last* requested frame.
- **Verify:** `flutter test`; manual: playback no longer hitches during 1080p render spikes.

### 3.3 — Bounded `pending_tasks_` queue
- **File:** `windows/runner/engine_plugin.cpp:2226-2232` (`PostEngineTask`).
- **Change:** Mirror the input-queue pattern at `:2315` (`kMaxInputQueueDepth`):
  - `static constexpr std::size_t kMaxEngineTaskQueueDepth = 64;` (a generous bound; the fire-and-forget path in 3.2 keeps this from filling in normal use).
  - When pushing would exceed the bound, drop the oldest *preview-related* task (post-Phase 3.2, these are tagged) and keep the rest. For non-preview tasks, do not drop (they're usually synchronous anyway).
  - Add a `tasks_dropped_window_` counter for debug.
- **Guardrails:**
  - This is a defense-in-depth change. The 3.2 fix removes the primary cause of unbounded growth.
  - Test: spam 200 `setPreviewFrame` calls; assert at most 64 are queued at any moment and the dropped counter increments.
- **Verify:** `engine_core_tests` (windows harness); manual: 240 Hz playback + scrub storm, no UI hang.

---

## Phase 4 — Media pipeline (defer until needed)

### 4.1 — Drop `shrink_to_fit`, reserve once
- **File:** `EngineCore/src/io/media_decode_session.cpp:432-433, 523-524`.
- **Change:** Replace `out->pixels.clear(); out->pixels.shrink_to_fit();` (and the same for `plane_data`) with `clear()` and add a `reserve(expected_size)` on first call, sized by the first frame's `width × height × bpp`. Re-reserve if a new frame is materially larger.
- **Guardrails:** Existing decode tests must pass. Add a small allocation-count test (custom allocator hook) that decodes 30 frames and asserts ≤ 1 reallocation of the `pixels` vector.
- **Verify:** Manual: import a 30s 1080p H.264, check `pixels.capacity()` stays stable in the debug log.

### 4.2 — PBO for YUV plane uploads
- **Files:** `EngineCore/src/rendering/media/media_frame_upload_cache.cpp:154-189`.
- **Change:** Add a per-plane PBO ring (N=2) for each Y/U/V upload. The same `glMapBufferRange` / `glFenceSync` pattern as 3.1, but on the unpack side. The YUV → RGBA conversion stays in the shader; only the source bytes flow through the PBO.
- **Guardrails:** Same context-loss / resize / coalescing rules as 3.1. The 3 planes each get their own ring (or one shared ring sized to the largest plane, with separate offsets).
- **Verify:** Manual: 1080p HW-decoded H.264 playback; expect readback-of-readback CPU profile to drop.

### 4.3 — Decode lookahead thread (longer term)
- **File:** `EngineCore/src/io/media_decode_session.cpp:912-1136`.
- **Change:** Add a worker thread that maintains a 3-frame ring of decoded `AVFrame`s, and a `sws_scale` for SW-decode path. Tick the worker from the render thread's `pumpMedia()` step. Don't start this until 4.1 and 4.2 have shipped; the wins from those two are 80% of the per-frame savings.

---

## Phase 5 — Opportunistic cleanups

### 5.1 — Frame plan copy → move
- `m_render_plan = execution.frame_plan` at `composition_renderer.cpp:864` becomes a `std::move`. If `frame_plan` is held by a shared owner, refactor so the renderer takes ownership of the plan after `executeRendererFramePlan` returns.

### 5.2 — `frame_cache` config tightening
- `renderer.h:177`: lower the `CompositionPreview` tier to 1 entry and let 2.1's rolling-slot bypass the cache entirely for the preview pump. Keep `CompositionExport` at 8.

### 5.3 — Document the PBO context-loss contract
- Add a short subsection to `docs/native_core.md` "GL Resource Rules" describing PBO rings: lifetime tied to the FBO they read from, recreated on resize, flushed on context loss, and the fence-wait timeout semantics. This is the kind of context the next agent needs.

---

## Cross-cutting verification matrix

After each phase, run:

```text
# Native
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests"

# Flutter
flutter test
flutter analyze
```

For Phase 3, additionally:
- Run with `ANIMATIONAPP_RENDER_DEBUG=1 ANIMATIONAPP_RENDER_DEBUG_LOG_FILE=1` and look at `debug-*.log`. `readback_time_us` and `render_time_us` should both fall.
- Run with `ANIMATIONAPP_RENDER_DEBUG_TEXTURES=1` once to make sure the brush/border/canvas pipeline still produces correct pixels after the PBO work.

For Phase 1, additionally:
- `test/features/editor_shell/presentation/editor_rebuild_churn_test.dart` should report < 5 dirty widgets per playback tick on the right panel after 0.6 + 1.1.
- `test/features/viewport/application/viewport_input_gating_test.dart` should have a new test that asserts `_activeLayerAcceptsInput` stays true through playback.