
## Playback timing audit — summary of root causes
**Conclusion up front:** the engine is **not frame-dropping in the traditional sense** — it renders everything the Dart scheduler asks for, on a vsync pump. The "24fps feel" comes from **silent frame skipping in the Dart clock, a synchronous per-frame `glReadPixels` stall, and broad UI rebuild churn** that adds 5-15 ms of latency per playback tick. The FFmpeg pipeline is also not the main culprit on a static image-only composition; it only dominates when a media layer is present.

### The hot path in one diagram
```
Flutter Timer.periodic (60Hz, default)
  └─> _advancePlaybackFrame  (lib/features/timeline/.../timeline_panel_controller.dart:4618)
        └─> engineService.setPreviewFrame  (lib/shared/engine/engine_service.dart:1144)
              └─> MethodChannel  (lifecycle channel)
                    └─> EnginePlugin::HandleLifecycleCall  (windows/runner/engine_plugin.cpp:4653)
                          └─> RunEngineTaskSync  (engine_plugin.cpp:2343)  ← platform thread blocks here
                                └─> engine_set_active_frame + record->dirty = true
                                      └─> render thread wakes (vsync pump at monitor Hz)
                                            └─> engine_render_frame  (EngineCore/src/engine_api.cpp:598)
                                                  ├─> renderer.renderFrame       ← full scene re-plan
                                                  └─> readPixels (glReadPixels) ← GPU sync stall
        └─> _pollPresentationStatus / _applyPresentationStatus
              └─> state = state.copyWith(...)  ← rebuilds every selector-watcher
```

### Top bugs (severity-ordered)

**1. Synchronous `glReadPixels` per frame** — `EngineCore/src/engine_api.cpp:643`, `EngineCore/src/rendering/gl/gl_helpers.cpp:312`
   - Every published frame forces a CPU→GPU sync at the readback site. For 1920×1080 RGBA8 on integrated GPUs this is 2-8 ms; on busy scenes it can spike to 10+ ms. This is the **dominant single source of per-frame latency** during steady-state playback and is the strongest reason the user feels "24 fps on a 30 fps source" — each readback eats into the next vsync window.
   - No PBO, no `glFenceSync`, no async. (`glFinish` / `glClientWaitSync` are not used, which is fine — the stall comes from `glReadPixels` itself.)
   - Fix: PBO with double/triple-buffered `glMapBufferRange` + fence; or `glBlitFramebuffer` into a readback FBO and copy on a worker thread.

**2. `RunEngineTaskSync` blocks the platform thread for up to one render-tick** — `windows/runner/engine_plugin.cpp:2343`, `4680-4693`
   - `setPreviewFrame` queues a task, then waits on a `std::promise` for the render thread to process it. The task itself acquires `buffer_mutex_` (`engine_plugin.cpp:4687`) which the render thread holds across the readback (line 3060-3142). When the render thread is mid-readback, the platform thread blocks for that entire duration. During playback at 30 Hz this is 7 calls/sec × up to 16 ms = up to 100 ms of platform-thread block per second.
   - The Dart isolate is also blocked because `setPreviewFrame` is an `await`ed MethodChannel call (`engine_service.dart:1144`).
   - Fix: make `setPreviewFrame` truly fire-and-forget on the platform thread (return immediately, do not block on render thread). Use a one-slot `last_written` atomic for `request_id` so multiple in-flight `setPreviewFrame` calls coalesce, and only mark the platform thread's MethodChannel as resolved once the *task queue* accepted the work — not once it ran.

**3. `activeFrameCommitInFlight=true` is set during every preview frame** — `lib/features/timeline/.../timeline_panel_controller.dart:4645`
   - This was meant for user-initiated scrubs. It now flips true→false→true at 30 Hz during preview playback. The viewport reads it via `_activeLayerAcceptsInputForTimelineState` (`lib/features/viewport/presentation/viewport_panel.dart:1019-1038`) which returns `false` whenever it's true. Net effect: **brush and transform input is silently disabled for the entire playback**, and the viewport's `handleInputTargetChange` listener posts a pointer-cancel to the engine on every flip (`viewport_panel.dart:721-731`). This is a real correctness bug, not just perf.
   - Fix: split the flag. Add a separate `activeFrameCommitInFlightForPlayback` that is not surfaced to the viewport's input gate. Or gate the input-disable on whether playback is active.

**4. `PreviewPlaybackClock` silently skips frames on slow engine** — `lib/features/timeline/domain/timeline_timebase.dart:111-129`
   - `nextFrameForElapsed` computes `(_startFrame + elapsedFrames) % duration` from wall-clock `elapsed`. When the engine stalls, the next tick's `elapsed` jumps past several frame intervals and the clock requests the *target* frame, dropping the in-between ones. The user sees a video that advances in jerky steps.
   - This is the **direct "24 fps feel"** cause: a 30 fps source being requested as 0,1,3,5,7,… under any stall.
   - Fix: instead of "target frame for this moment", use "next frame after the last committed frame" with a deadline. If the deadline is missed, log it but still play the missed frame. Bonus: this also makes the playback deterministic for media layers that need to advance 1 frame at a time.

**5. Frame cache is 0% hit during playback** — `EngineCore/src/rendering/composition/composition_renderer.cpp:506-520`, `EngineCore/src/rendering/composition/frame_cache.cpp:170-190`
   - The cache key includes `frame_index` (`composition_renderer.cpp:509`). Since the active frame changes every playback tick, the cache is guaranteed to miss, then `find()` walks all 8 entries linearly (`frame_cache.cpp:170-186`), then `acquireWriteTarget` does **two more linear scans** plus possible eviction (line 223-300). All this work is wasted because the cache slot is never reused across frames.
   - Fix: in `CompositionPreview` tier, treat the most-recent-write slot as the playback output, bypass the key lookup. Either make the key frame-agnostic for that tier (a "single rolling preview slot") or use the slot returned by `acquireWriteTarget` directly. The current "8 entries, 64 MP per entry" budget (`renderer.h:177`) is also wildly off for a 1920×1080 preview that needs 1 slot, not 8.

**6. `glReadPixels` row-by-row flip adds 1080 memcpys per frame** — `EngineCore/src/rendering/presentation/readback_buffer.cpp:32-62`
   - For 1920×1080 RGBA8, this is 1080 memcpys of 7680 bytes each on the render thread, **after** the readback has already stalled. Avoidable with a vertically-flipped FBO read (`glReadPixels(..., rowLength=width, skipRows=...)` plus negative unpacking), or by blitting into a flipped FBO.
   - Fix: in the readback path, render to a flipped FBO once at startup (a small `present_pass` variant) and read directly top-to-bottom. Or upload with `GL_UNPACK_ROW_LENGTH` and reorder at upload time.

**7. Unconditional `state = state.copyWith(...)` on every status poll** — `lib/features/timeline/.../timeline_panel_controller.dart:4738-4745`
   - Even when no field changed, the new state object is allocated and every selector-watcher re-runs. Combined with the unconditional poll on the 60Hz timer, this is the source of "broad UI rebuild churn" the AGENTS.md warns about.
   - The downstream `_FxParameterUiState` selector at `lib/features/right_panel/presentation/right_fx_panel.dart:1544-1552, 1660-1682` returns a fresh instance per call **with no `==` override** — so every FX parameter row in the right panel rebuilds at 30-240 Hz during playback. The rows contain text fields, drag inputs, animated property indicators. Largest UI-thread cost in the laggy feel.
   - Fix: (a) skip the `copyWith` if no field actually changed; (b) add `==` and `hashCode` to `_FxParameterUiState` and `LayerTransformEditorPropertyState`; (c) make the FX parameter rows `select` only the per-parameter fields they need, not the whole row state.

**8. Media decode is fully synchronous on the render thread** — `EngineCore/src/io/media_decode_session.cpp:912-1136`, `EngineCore/src/rendering/media/media_source_resolver.cpp:631-657`
   - `MediaDecodeSession::Impl` holds at most 2 frames (current + next) — there is no lookahead thread, no ring buffer, no separate decode worker. Each playback tick: `av_read_frame` (file I/O on render thread) + `avcodec_send_packet` + `avcodec_receive_frame` (HW or SW decode) + `sws_scale` (NV12→RGBA on CPU if HW) + `glTexSubImage2D` (sync upload, no PBO).
   - `media_frame_upload_cache.cpp:154-189` does **3× synchronous `glTexSubImage2D` per frame** (Y, U, V planes for YUV420P), no PBO.
   - `media_decode_session.cpp:432-433, 523-524` calls `shrink_to_fit()` after every planar frame extract — guarantees a fresh allocation on the next decode.
   - For a media layer at 1080p software-decode H.264, each tick can cost 5-15 ms; with HW decode the GL upload alone adds ~3-8 ms. This is the only category that the user *might* have noticed if they imported a video clip; the existing `docs/perf_report.md` already lists several of these.
   - Fix (smallest first): drop `shrink_to_fit` (just `clear()`), reserve the pixel buffer once based on first-frame size. Add a PBO with double-buffered map. Long-term: a 3-frame lookahead decode worker thread.

**9. Per-frame heap allocations in `renderWithCache`** — `EngineCore/src/rendering/composition/composition_renderer.cpp:515, 573, 705, 720, 864`
   - `revision_stack`, `recursion_stack`, `RenderPlanExecutionContext::layers` (no `reserve`), and `m_render_plan = execution.frame_plan` (full vector copy) every top-level render. With 30 layers that's ~90 small heap allocs per frame on the render thread.
   - Fix: make them members of `CompositionRenderer` (or thread-local scratch), pre-reserve from layer count. Replace the per-frame `m_render_plan` copy with a move, or just keep the move semantics on `PlanList`.

**10. `evaluate_layer_effects` runs 3× per layer per frame** — `composition_renderer.cpp:261` (apply_layer_stack_frame_overlay), `frame_cache_key_builders.cpp:13` (effect_revision_for_frame), and `project_document.cpp:673` / `layer_post_processor.cpp:330`
   - Each call allocates a fresh `std::vector<Effect>`. For a 30-layer comp with 2 effects each, that's 180 effect evaluations + 180 vector allocations per frame for a value that's identical 99% of the time during steady-state playback.
   - Fix: cache the evaluated effects in a `flat_hash_map<layer_id, std::vector<Effect>>` member, invalidate on `set_layer_effects`/keyframe edits.

**11. `m_lastFrameTrace` is `std::vector<bool>`** — `EngineCore/src/rendering/renderer.cpp:493, 536`; `EngineCore/include/rendering/renderer_frame_plan.h:52-54`
   - `vector<bool>::assign` is the only STL assign that allocates and bit-packs. Per-frame use, but on the slow path. Use `std::vector<uint8_t>` (or a `std::bitset` if the size is bounded).

**12. `lastPresented*` fields are dead** — `lib/shared/engine/engine_presentation_status.dart:63`, `windows/runner/engine_plugin.cpp:3047`
   - `hasPresentedRequest` always returns false in production; `state.lastPresentedFrame` in the footer diagnostics is always 0. Confusing for users reading the live preview diagnostics.
   - Fix: in the non-debug path, also write `presentation_status_.last_raster_copied` after `CopyPixelBuffer` (`engine_plugin.cpp:3200-3203` already updates it, but only on the unlocked path). Or just delete the dead API.

**13. `RunEngineTaskSync` has no back-pressure** — `windows/runner/engine_plugin.cpp:2226` (`PostEngineTask`)
   - `pending_tasks_` is `std::queue` with no size limit. A burst of scrubs or fast 240 Hz ticks can pile up hundreds of tasks, each one a `fut.get()` wait. Bounded by render thread throughput only. (For comparison, `EnqueueInputEvent` at line 2315 has `kMaxInputQueueDepth` and a `wait` cap — `PostEngineTask` does not.)
   - Fix: cap `pending_tasks_` similarly, drop oldest duplicates, or skip the platform-thread wait for fire-and-forget tasks like `setPreviewFrame`.

### Less critical
- `PreviewPlaybackClock.markBackPressured` is a no-op (`timeline_timebase.dart:143`).
- `reason` ternary at `timeline_panel_controller.dart:4728-4736` has an unreachable `presentationBusy` branch.
- `_startPlaybackTimer` writes state BEFORE calling `_stopPlaybackTimer` (`timeline_panel_controller.dart:1097-1105`) — minor ordering, self-correcting.
- Scrub-during-playback races with the in-flight `setPreviewFrame` (no playback-cancel on scrub commit).