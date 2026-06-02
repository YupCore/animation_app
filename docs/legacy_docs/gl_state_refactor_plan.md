# Renderer GL State Refactor Plan

**Status:** Synthesized from the audit. Aggressive end-state, no compatibility shims left at the end.
**Scope:** `EngineCore` rendering GL state, framebuffer/texture lifecycle, fullscreen-triangle ownership, RAII helpers, debug-only paths.
**Out of scope:** Bridge, ABI, project format, Flutter side, composition math.

---

## Goals

1. **One resource, one owner.** Every GL resource has exactly one owning object whose destructor releases it. No singletons, no acquire/release refcounts.
2. **State is a contract, not a convention.** Every pass that touches blend/scissor/FBO/sRGB/viewport does it through a named helper, and the helper's destructor restores what the helper's name promised.
3. **No `glGet*` in frame code.** No `glGetError` in release paths. No `glGen*`/`glDelete*` per frame.
4. **No raw sRGB enable/disable outside `GlHelpers`.** All `GL_FRAMEBUFFER_SRGB` mutations go through one helper.
5. **No manual scissor/enable/disable pairs.** Replace with RAII.
6. **At the end of the plan, every "compatibility shim" the audit flagged is deleted, not hidden.**

---

## Non-Goals

- No new render graph, no command bus, no renderer manager.
- No new abstraction layer between Flutter and native.
- No speculative generalization of `BlendMode`, FBO state, or shader uniforms.
- No change to coordinate spaces, brush math, or the C ABI.
- No rewriting of composition/layer/brush logic.

---

## Phases

Each phase ends with the build green, all tests green, and the listed exit criteria met before the next phase starts. Do not start a phase until the previous phase's exit criteria are met.

### Phase 1 — Delete `shared_pass_lifecycle.h` and own the fullscreen VAO per pass

**Goal:** Each pass owns its own `FullscreenTriangle`. No global VAO, no refcount.

Files touched:
- `EngineCore/include/rendering/shared_pass_lifecycle.h` — delete.
- `EngineCore/src/rendering/gl/gl_helpers.{h,cpp}` — remove `acquireSharedState`, `releaseSharedState`, `recreateSharedState`, `sharedStateReady`, the `GlHelpersSharedState` singleton, `drawFullscreenTriangle`, the `runFullscreenPass(Framebuffer, ...)` overload. Keep only the `runFullscreenPass(const FullscreenTriangle&, ...)` overload, and the static helpers that don't touch the singleton.
- `EngineCore/src/rendering/passes/effect_pass.{h,cpp}` — replace `m_device_acquired` + `shared_pass_lifecycle.h` includes with `FullscreenTriangle m_triangle;`. `initialize` → `m_triangle.initialize() && loadShader()`. `recreate` → `m_triangle.recreate(); if (m_shader.isValid()) m_shader.recreate() else loadShader();` then refresh uniforms. `shutdown` → `m_shader.destroy(); m_triangle.shutdown();`. Use the `FullscreenTriangle` overload of `runFullscreenPass`.
- `EngineCore/src/rendering/composition/layer_composite_pass.{h,cpp}` — same pattern.
- `EngineCore/src/rendering/passes/present_pass.{h,cpp}` — same pattern.
- `EngineCore/src/rendering/overlays/brush_tip_preview_pass.{h,cpp}` — same pattern.
- `EngineCore/tests/gl_resource_lifecycle_test.cpp` — delete `GlHelpersSharedStateAcquireRecreateRelease` and `GlHelpersDrawDoesNotImplicitlyAcquireSharedState`; replace with per-pass tests (see Phase 7).
- `EngineCore/tests/effect_pass_test.cpp` — already doesn't use shared state, but the test fixture should reset each pass's own triangle; add a teardown helper that calls `shutdown()` on every pass it created.

Exit criteria:
- `shared_pass_lifecycle.h` is deleted; no source file references it.
- `GlHelpers` has no singleton VAO, no acquire/release/recreate/ready accessors, no `drawFullscreenTriangle`.
- `EffectPass`, `LayerCompositePass`, `PresentPass`, `BrushTipPreviewPass` each have a `FullscreenTriangle m_triangle` member, initialized in `initialize`, recreated in `recreate`, shut down in `shutdown`.
- All four passes call `GlHelpers::runFullscreenPass(triangle, ...)` (the only overload that exists).
- All existing tests still pass.

---

### Phase 2 — Single scratch FBO in `GlHelpers`

**Goal:** Remove the per-call `glGenFramebuffers`/`glDeleteFramebuffers` from `Texture::clear`, `Texture::read`, and `render_debug_log_texture_summary`.

Tasks:
- In `gl_helpers.{h,cpp}`, add a private static `GLuint s_scratch_fbo` (lazy-create on first use) and a small set of internal helpers that:
  - bind the scratch FBO,
  - attach a `GL_TEXTURE_2D` to `GL_COLOR_ATTACHMENT0`,
  - save the previous read/draw FBO bindings,
  - restore them on destruction or end of function.
- Refactor `Texture::clear` to call a new `GlHelpers::clearTexture2D(Texture&, r, g, b, a)` that uses the scratch FBO. The function should also update the CPU backup if the texture keeps one.
- Refactor `Texture::read` to call `GlHelpers::readTexture2D(const Texture&, x, y, w, h)` that uses the scratch FBO and returns `std::vector<unsigned char>`. Drop the inline `glGenFramebuffers`/`glDeleteFramebuffers` and the local `glGetError` (Phase 4 covers that).
- Refactor `render_debug_log_texture_summary` to use `GlHelpers::bindScratchFramebuffer` / `unbindScratchFramebuffer` for its probe FBO. The 9×9 grid is kept (user wants high info, slow on purpose) but the FBO is reused.
- Provide one `GlHelpers::shutdownScratchFbo()` that the `Renderer::shutdown` path calls for clean context-loss behavior.

Exit criteria:
- A repo-wide grep for `glGenFramebuffers`/`glDeleteFramebuffers` outside `gl_helpers.cpp` and `framebuffer.cpp` returns zero matches.
- `Texture::clear` and `Texture::read` no longer touch FBO creation/deletion directly.
- `render_debug_log_texture_summary` no longer calls `glGenFramebuffers`/`glDeleteFramebuffers`.
- The scratch FBO is destroyed in `Renderer::shutdown`.

---

### Phase 3 — RAII helpers for scissor, blend, pixel-store

**Goal:** Replace every `enableTopLeftScissor` → … → `disableScissor` and every `setOverwriteState`/`set*BlendState` → … → `setupBrushBlendState` pair with a `Scoped*` whose destructor restores the previous state.

Tasks (in `gl_helpers.h` / `gl_helpers.cpp`):
- `ScopedPackAlignment(GLint alignment)` — promoted from `texture.cpp`. Save `GL_PACK_ALIGNMENT`, restore in dtor.
- `ScopedUnpackAlignment(GLint alignment)` — promoted.
- `ScopedScissor(int target_h, int x, int y, int w, int h)` — enable + `glScissor`, dtor restores prior `GL_SCISSOR_TEST` enable state and prior scissor box.
- `ScopedBlendState(BlendMode mode, bool srgb_for_linear_target = true)` — sets blend + sRGB, dtor restores prior `GL_BLEND` enable, prior blend funcs/equations, prior `GL_FRAMEBUFFER_SRGB` enable.
- `ScopedCommonDrawState(bool scissor_enabled = false)` — disables scissor/depth/cull, sets color mask; dtor restores the four capabilities + color mask.
- `ScopedFramebuffer(Framebuffer& fbo)` — binds the FBO, dtor binds the default framebuffer. (Use this only at the top of a pass, not inside helpers that already bind/unbind.)

Apply in:
- `layer_composite_pass.cpp` — `compositeRasterLayerInternal` and the `beginCompositionTarget` setup. Replace `GlHelpers::drawFullscreenTriangle()` + `disableScissor` with `ScopedScissor` + `m_triangle.draw()`.
- `effect_pass.cpp` — no current scissor; just use `ScopedBlendState(Overwrite, /*srgb=*/false)` in `applyColorMultiply`.
- `present_pass.cpp` — both `presentToOutput` and `presentToScreen` should use `ScopedBlendState` and call `m_triangle.draw()`. Drop the `GlHelpers::setOverwriteState(false)` raw calls.
- `brush_tip_preview_pass.cpp` — replace the manual `setScissorRect` + `drawFullscreenTriangle` + `disableScissor` with `ScopedScissor` + `m_triangle.draw()`.
- `raster_paint_pass.cpp` — the `compositeToCanvas`, `composeCanvasSampleRect`, `applyFilterScratchToWorkViaTemp`, `clearScratchRect`, `clearFilterScratchRect` paths all use manual `enableTopLeftScissor` + `disableScissor` pairs. Convert each to `ScopedScissor`. The `setupBrushBlendState()` trailing call is replaced by RAII too: each brush draw opens a `ScopedBlendState(Additive)` and lets it destruct at end of scope.
- `paint_layer_runtime.cpp` — the raw `glDisable(GL_FRAMEBUFFER_SRGB)` at line 2209 is replaced by `ScopedBlendState` or a dedicated `ScopedSrgbForLinearTargets(false)` that sets + restores.

Exit criteria:
- A repo-wide grep for `enableTopLeftScissor` returns only `gl_helpers.{h,cpp}` (the implementation).
- A grep for `disableScissor` returns only `gl_helpers.{h,cpp}`.
- A grep for `setupBrushBlendState` returns zero in call sites; the function body becomes trivial or is deleted.
- No manual `setOverwriteState` + draw + manual-restore pattern remains.

---

### Phase 4 — Stop using `glGet*` in frame code

**Goal:** Remove every `glGetError` / `glGetIntegerv` / `glIsEnabled` from frame paths.

Tasks:
- `effect_pass.cpp:103` — the `glGetError()` after `runFullscreenPass` is dropped. `applyColorMultiply` returns `true` from the success path. The caller (`LayerPostProcessor::executeEffectChain`) still branches on the bool, but now it branches on precondition validity, not on a post-hoc GL poll. Add a one-time `glCheckFramebufferStatus` assertion in the `runFullscreenPass` path, gated by `render_debug_enabled()`, so a real error still surfaces in debug builds.
- `raster_paint_pass.cpp:246-258` — the 7× `glGet*` block is removed. The contract is "this pass is the owner of the brush additive blend state; if some other pass left it wrong, that's the other pass's bug". Replace with a single `assert` (debug-only) and a no-op in release.
- `texture.cpp:350` — the `glGetError` after `glReadPixels` in `Texture::read` is removed. Use the texture's `glGetError` only inside `render_debug_log_gl_errors`, called from a debug wrapper around the new `GlHelpers::readTexture2D`.
- `render_debug.cpp:436` — the per-sample `glGetError` in the 9×9 grid is removed. If `glReadPixels` fails the whole summary is unusable; one `glGetError` after the loop suffices, and only when `render_debug_gl_verbose_enabled()`.
- `paint_layer_runtime.cpp:3221` — the `glGetError` after `glFinish` is replaced with `render_debug_log_gl_errors` (debug-only) and the early-out is conditional on it. In release, the `glFinish` + check pair is removed entirely (it's context-restore work; debug-only path).

Exit criteria:
- Grep for `glGetError` in `EngineCore/src` returns only `render_debug.cpp` (debug paths) and the debug logging entrypoint itself.
- Grep for `glGetIntegerv`, `glIsEnabled` in `EngineCore/src/rendering/{raster,passes,composition,overlays,presentation}/` returns zero matches outside `render_debug.cpp`.
- The `effect_pass` unit test still asserts the post-pixel value; the test no longer relies on `glGetError` to validate.

---

### Phase 5 — Single FBO restore rule

**Goal:** Pick one rule and apply it everywhere. Eliminate the "helper secretly restores FBO 0" ambiguity.

Decision (documented in `gl_helpers.h`):
> **FBO-mutating helpers bind the requested target and leave it bound on return.** Callers that need a clean default framebuffer call `GlHelpers::bindDefaultFramebuffer()` themselves. The only exception is `clearFramebuffer` (a one-shot, no-follow-up-draw helper) which restores to FBO 0 because the caller's next step is typically "do something else".

Tasks:
- `gl_helpers.cpp:457, 483` — drop the `glBindFramebuffer(GL_FRAMEBUFFER, 0u)` at the end of `copyFramebufferColor` and `blitFramebufferColor`. Those functions use separate READ/DRAW bindings; the trailing `0` bind is meaningless.
- `gl_helpers.cpp:402, 421` — same for `readFramebufferRgba8TopToBottom` and `readFramebufferFloatRgbaRect`. (The `read` functions already return through their own paths; the trailing bind is just paranoia.)
- `gl_helpers.cpp:183` — keep the `bindDefaultFramebuffer()` in `clearFramebuffer` because of the documented exception above.
- `renderer.cpp:200, 210, 222, 234, 247` — the four `Renderer::renderFrame` exit points that call `GlHelpers::bindDefaultFramebuffer()` stay. The two exit points that *don't* (the success path of `renderActiveCompositionFrame`) should also call it for consistency. The point: at the end of `Renderer::renderFrame`, FBO 0 is always bound, no matter which branch.
- Update the doc comment on `bindFramebuffer`, `bindDefaultFramebuffer`, `copyFramebufferColor`, `blitFramebufferColor`, and the readback helpers to state the rule.

Exit criteria:
- A repo-wide grep for `glBindFramebuffer\(GL_FRAMEBUFFER, 0u\)` in `EngineCore/src` returns only the documented sites (`Renderer::renderFrame` exits and `Framebuffer::create` cleanup).
- The doc comment on `GlHelpers` declares the rule.

---

### Phase 6 — Cleanup small and mid-size items

**Goal:** Tighten the helper and resource layer where the audit flagged concrete smells.

Tasks:
- `gl_helpers.cpp:apply_common_draw_state` — drop the `framebuffer_srgb` parameter; it was always `false` in practice. Move sRGB into `ScopedBlendState` (Phase 3) where it actually belongs.
- `gl_helpers.cpp:bindFramebuffer` — replace the per-call `std::vector<GLenum>` with a stack-allocated `std::array<GLenum, 8>` (real FBO color attachment counts are ≤ 8 in this engine). Cap with a debug `assert` if exceeded.
- `framebuffer.{h,cpp}` — delete `m_created`; `isValid()` already checks `m_fboID` and texture validity. Same for `texture.{h,cpp}`.
- `framebuffer.cpp:Framebuffers::create` — add a comment on `getColorTexture` clarifying that recreating the FBO invalidates any previously-returned `Texture*` reference. The pointer is stable; the GPU resource behind it is not. (No code change, doc only — the Texture is a member, so pointer is fine; the texture's GL handle is what changes.)
- `texture.cpp:getMemorySize` — rename to `getApproximateMemorySize` to match what it actually returns.
- `texture.cpp:encode_clear_component` / `updateBackupClear` — log an error when the texture's type is not one of the supported values. The `static_assert` route is wrong here because the types are runtime values, but a clear log on unsupported types prevents silent regression when someone introduces a `GL_HALF_FLOAT` target.
- `mesh.h` / `mesh.cpp` — keep, no change. (Audit only flagged it as a comparison point.)
- `render_debug.cpp:render_debug_log_texture_summary` — keep the 9×9 grid (per user). Already covered by Phase 2 for the FBO. Drop the per-pixel `glGetError` (Phase 4). Add a `ScopedPackAlignment(1)` to replace the manual `glPixelStorei` save/restore dance.
- `shader.cpp:setInt` and the other location-based setters — if `location < 0`, return early. The cached-location path already returns early when the cache misses; the raw-location path should too.
- `framebuffer.h:m_additionalColorTextures` — leave as `std::vector<Texture>`. The optimization to `std::unique_ptr<Texture[]>` is real but minor; not worth a separate change.
- `renderer.cpp:executeRendererFramePlan` — split the frame plan (work) from the frame trace (observability). Concretely: `RendererFramePlan` keeps the work list. A new `RendererFrameTrace` struct accumulates the per-node execution events for the debug log. `executeRendererFramePlan` does the work and feeds events into the trace. The `m_lastFramePlan` debug dump goes through the trace, not the work plan.
- `RendererPresentation::setViewport` — no change (audit confirmed it's correct).
- `RendererPresentation` sRGB encoding — keep as-is for now; the present shader is the right place to encode linear→sRGB and the readback contract is documented. Add a one-time comment in `present.frag` saying "this shader encodes linear→sRGB for the GL_RGBA8 readback target".

Exit criteria:
- `m_created` is gone from `Framebuffer` and `Texture`.
- `apply_common_draw_state` has no `framebuffer_srgb` parameter.
- `RendererFrameTrace` exists and the debug dump uses it.
- `gl_helpers.h` carries the FBO restore rule doc comment.

---

### Phase 7 — Tests and validation

**Goal:** Lock the new state contract with regression tests. Cover what changed, not just that the build still links.

New tests (add to `EngineCore/tests/gl_resource_lifecycle_test.cpp` and a new `gl_state_test.cpp`):

- `OwnedFullscreenTriangle_PassInitializeCreateOwnVAO` — each of the four passes (Effect, LayerComposite, Present, BrushTipPreview) gets its own VAO id; the four ids are distinct.
- `OwnedFullscreenTriangle_PassRecreateReplacesOwnVAO` — after `recreate()`, each pass's VAO id is different from its previous one. The other passes' VAO ids are unchanged.
- `OwnedFullscreenTriangle_PassShutdownReleasesOwnVAO` — after `shutdown()`, `isValid()` is false. Subsequent `draw()` is a no-op.
- `ScratchFBO_TextureClearAndReadReuseFBO` — instrumented test that calls `Texture::clear` then `Texture::read` 100 times on the same texture; verify via a counter that the FBO is created at most once.
- `ScratchFBO_RenderDebugSummaryReusesFBO` — same, for the debug summary.
- `ScopedScissor_RestoresPriorState` — push scissor with a tiny rect, set a different rect, then let the `ScopedScissor` go out of scope; verify scissor is disabled and the prior rect is restored.
- `ScopedBlendState_RestoresPriorState` — set additive blend, push `ScopedBlendState(Overwrite)`, verify additive is gone, then dtor restores.
- `EffectPass_PostConditionCheck` — assert the dst FBO has expected pixels after `applyColorMultiply` (already exists, refresh it to drop the `glGetError` dependency).
- `FboRestoreRule_HelpersDoNotRestoreToZero` — `copyFramebufferColor` leaves the dst FBO bound, not FBO 0.
- `ContextLoss_PerPassTriangleRecreatesCleanly` — call `initialize` → `shutdown` → `onContextLost`-equivalent → `recreate` for each of the four passes; verify each pass still works.
- `FramePlan_WorkAndTraceAreSeparate` — `RendererFramePlan` has a work list; the trace log is built separately; modifying work state does not mutate trace.

Update existing tests:
- `gl_resource_lifecycle_test.cpp` — remove `GlHelpersSharedStateAcquireRecreateRelease` and `GlHelpersDrawDoesNotImplicitlyAcquireSharedState`. Replace with the per-pass tests above.
- `effect_pass_test.cpp` — refresh the fixture to `shutdown()` after each test so the test-suite teardown is clean.
- `gl_integration_test.cpp` — verify the brush additive blend state is correct after a stamp draw (no need to query; the test draws and checks pixels).

Exit criteria:
- All new tests pass.
- All old tests still pass.
- A manual smoke test in the Windows host: open project, paint a few strokes, switch compositions, present, undo/redo, change brush, change blend mode. No visual regression.

---

### Phase 8 — Documentation

**Goal:** The new state contract is documented where agents will look for it.

Tasks:
- `docs/native_core.md` — add a "Renderer GL state contract" section that names the helpers (`ScopedBlendState`, `ScopedScissor`, `ScopedCommonDrawState`, `ScopedPackAlignment`, `ScopedUnpackAlignment`, `ScopedFramebuffer`, `GlHelpers::clearAllColorAttachments`, `GlHelpers::clearTexture2D`, `GlHelpers::readTexture2D`), the FBO restore rule, and the "no `glGet*` in frame code" rule. Reference this from the existing "State Change Discipline" section.
- `docs/native_core.md` — update the "Current Native Facts" `RenderPlan` blurb to mention `RendererFrameTrace` as the observability surface.
- `docs/index.md` — regenerated automatically by `python tools/rebuild_project_structure.py`. The script picks up the file deletions (e.g. `shared_pass_lifecycle.h`) and the new `RendererFrameTrace` location. Re-run the script and commit the diff.

Exit criteria:
- The doc section exists, is referenced from the existing rules section, and is consistent with the post-refactor code.
- `docs/index.md` reflects the actual file tree.

---

## Risks and Mitigations

- **Phase 1 + Phase 7 risk:** Per-pass ownership means a context loss in one pass doesn't tear down the others. That's the *intended* behavior, but the existing tests assume a single shared VAO that dies on context loss. The fix is the `OwnedFullscreenTriangle_*` tests in Phase 7 plus a clear `recreate()` contract.
- **Phase 2 risk:** The scratch FBO must not collide with whatever the caller has currently bound for draw. The save/restore pattern inside the helper solves this. Add a unit test that calls `GlHelpers::clearTexture2D` while a different FBO is bound, then verifies the different FBO is still bound.
- **Phase 3 risk:** `ScopedBlendState` is a non-trivial state save/restore. Misuse (forget to actually use it) silently reverts to the current bug. Mitigation: keep `setupBrushBlendState()` as a thin inline helper that wraps `ScopedBlendState(Additive)`, so call sites read like before but get the RAII.
- **Phase 4 risk:** Removing `glGetError` from `applyColorMultiply` means a real GL error in the draw will no longer be caught. Mitigation: `runFullscreenPass` already logs via `render_debug_log_gl_errors` at the right spot, and the postcondition pixel test in `effect_pass_test.cpp` catches "the draw didn't happen" cases.
- **Phase 6 `RendererFrameTrace` risk:** This is a real semantic split, not a rename. The frame plan is the work list; the trace is the observability. Adding a struct means the `RendererFrameNode` `executed` flag has to move out of the work plan into the trace. Any external reader of `m_lastFramePlan` (none in the current repo, but `RendererBrushInput` and overlay code may inspect it) needs an update.

---

## Sequencing Notes

- Phases 0 → 1 → 2 → 3 → 4 → 5 → 6 → 7 → 8 are the natural order. Phases 2 and 3 are independent of each other and can be parallelized if multiple agents are working in different files.
- Phase 6 should be the last code-changing phase before Phase 7. If a smell survives the first six phases, fix it in Phase 6, not in Phase 7.
- Phase 7 must run after every code-changing phase. If a phase is "small enough", at minimum the existing tests must still pass.
- Phase 8 runs last and is documentation only.

---

## What "Done" Means

The plan is complete when:

1. `shared_pass_lifecycle.h` does not exist.
2. `GlHelpers` has no singleton VAO, no acquire/release/recreate/ready accessors, no `drawFullscreenTriangle` free function.
3. No `glGen*`/`glDelete*` per call in `Texture::clear`, `Texture::read`, or `render_debug_log_texture_summary`.
4. No `glGet*` in `EngineCore/src/rendering/{raster,passes,composition,overlays,presentation}` outside `render_debug.cpp`.
5. No `enableTopLeftScissor`/`disableScissor` pair in call sites.
6. No raw `glDisable(GL_FRAMEBUFFER_SRGB)` outside `gl_helpers.cpp`.
7. `apply_common_drawState` has no sRGB parameter.
8. `m_created` is gone from `Framebuffer` and `Texture`.
9. FBO restore rule is documented and applied uniformly.
10. All tests green; Windows host smoke test passes; no visual regression.
11. `docs/native_core.md` and `docs/index.md` are updated.

If any item remains at the end, the plan is not done. Do not stop with "almost done" — finish or roll back the offending phase.