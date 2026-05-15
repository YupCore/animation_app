# Native Core Streamline Progress

Use this as the refactor handoff hub. Every agent starting a phase should read:

1. `docs/native_core_streamline_refactor_master_plan.md`
2. This progress file
3. `docs/native_core_streamline_audit.md` once Phase 00 creates it
4. The current phase subplan under `docs/native_core_streamline_subplans/`
5. Any previous phase notes recorded here

Do not treat unchecked items as permission to skip the phase. Update this file at the end of each phase with status, changed files, tests run, deferred issues, and the next recommended phase.

## Shared Artifacts

- Audit document: `docs/native_core_streamline_audit.md`
- Master plan: `docs/native_core_streamline_refactor_master_plan.md`
- Subplans: `docs/native_core_streamline_subplans/`
- Generated project index: `docs/index.md`

## Status

- [x] Phase 00: Baseline Audit And Contracts
- [x] Phase 01: GL Pass Contracts And State Helpers
- [x] Phase 02: Paint Layer Runtime And Canvas Removal
- [x] Phase 03: Renderer Orchestration And Edit Sessions
- [x] Phase 04: Composition, Effects, And Cache Pipeline
- [x] Phase 05: Project Runtime Payloads And IO Boundaries
- [x] Phase 06: Brush Resources And Shader ABI Cleanup
- [x] Phase 07: GL Resource Lifecycle And Context Restore
- [x] Phase 08: Validation, Tests, And Regression Gates

## Phase Notes

### Phase 00

- Status: complete on 2026-05-15.
- Changed files:
  - `docs/native_core_streamline_audit.md`
  - `docs/native_core_streamline_progress.md`
- Tests run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
  - Result: 132/132 tests passed.
- Baseline notes:
  - `Renderer` still owns frame orchestration, output/readback, pass instances, active project, runtime binding rebuilds, project save/load/import callbacks, pointer edit routing, dialog pending state, and context restore coordination.
  - `Canvas` remains the temporary paint destination and owns paint targets, brush settings, brush runtime resources, brush programs/UBO, mesh layouts, stroke state, PNG import/export, brush preset IO, and context backup/restore.
  - `CompositionRenderer` currently combines traversal, payload resolve, effect ping-pong, onion-skin overlay scheduling, cache key work, and compositing.
  - GL calls are acceptable in wrappers, render passes, Renderer readback/presentation boundary, debug/test code, and temporary Canvas compatibility code. `AnimatedBrushTipLoader` is the notable asset/GL boundary leak because CPU decode directly creates GL textures.
  - Project runtime bindings can represent multiple raster payloads per layer, but project IO still stores one chunk per `(composition_id, layer_id)` and callbacks do not carry payload identity. Multiple exposed payloads cannot round-trip yet.
  - `engine_api.cpp` still blocks all command dispatch on `Renderer::getCanvas()` and uses Canvas for brush settings get/set and brush preset load.
- Deferred issues:
  - No production code moved in Phase 00.
  - Multi-payload project IO fix deferred to Phase 05.
  - Canvas removal deferred to Phase 02 after Phase 01 GL pass contracts.
  - Brush asset CPU/GPU split deferred to Phase 06.
- Next phase recommendation:
  - Begin Phase 01 with explicit pass state helpers/contracts only. Avoid `IRenderPass`; target repeated blend/sampler/fullscreen setup and document `PresentPass`, `RasterPaintPass`, and readback state behavior.

### Phase 01

- Status: complete on 2026-05-15.
- Changed files:
  - `EngineCore/include/rendering/gl/pass_state.h`
  - `EngineCore/src/rendering/gl/pass_state.cpp`
  - `EngineCore/include/rendering/effect_pass.h`
  - `EngineCore/include/rendering/layer_composite_pass.h`
  - `EngineCore/include/rendering/onion_skin_pass.h`
  - `EngineCore/include/rendering/present_pass.h`
  - `EngineCore/include/rendering/raster_paint_pass.h`
  - `EngineCore/include/rendering/readback_buffer.h`
  - `EngineCore/src/rendering/effect_pass.cpp`
  - `EngineCore/src/rendering/layer_composite_pass.cpp`
  - `EngineCore/src/rendering/onion_skin_pass.cpp`
  - `EngineCore/src/rendering/present_pass.cpp`
  - `EngineCore/src/rendering/raster_paint_pass.cpp`
  - `EngineCore/src/rendering/renderer.cpp`
  - `EngineCore/src/rendering/canvas.cpp`
  - `EngineCore/tests/CMakeLists.txt`
  - `docs/index.md`
  - `docs/native_core_streamline_progress.md`
- Tests run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"`
  - Result: build passed.
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
  - Result: 132/132 tests passed.
- Phase notes:
  - Added a tiny `gl_pass` helper module for overwrite, alpha-over, premultiplied alpha-over, additive, max-blend, fixed sampler units, and top-left scissor setup.
  - Routed effect, layer composite, onion skin, present, and raster paint pass state setup through explicit helpers where it removed repeated state code.
  - Documented typed pass/readback contracts in headers and kept pass entrypoints direct; no `IRenderPass`, render graph, global state cache, or pass manager added.
  - Removed `PresentPass` legacy blend re-enable after present; later passes now set their own blend contract.
- Deferred issues:
  - `Canvas` still owns temporary paint resource orchestration and has its own compatibility blend helper; Phase 02 should remove the destination abstraction rather than expand Phase 01 helpers around it.
  - Brush sampler uniform branch ladders remain in `RasterPaintPass`; Phase 06 should clean shader ABI/material state near brush resources.
  - `Renderer::readPixels` remains the current raw readback boundary; Phase 07 can tighten failure logging/state restore further when GL lifecycle is audited.
- Next phase recommendation:
  - Begin Phase 02 with paint layer runtime ownership and Canvas removal seams. Reuse `gl_pass` state contracts instead of adding a generic pass interface.

### Phase 02

- Status: complete on 2026-05-15.
- Changed files:
  - `EngineCore/include/brush_engine/brush_preset_store.h`
  - `EngineCore/include/io/paint_layer_runtime_io.h`
  - `EngineCore/include/rendering/canvas.h`
  - `EngineCore/include/rendering/paint_layer_runtime.h`
  - `EngineCore/include/rendering/raster_layer_runtime.h`
  - `EngineCore/include/rendering/renderer.h`
  - `EngineCore/src/brush_engine/brush_preset_store.cpp`
  - `EngineCore/src/engine_api.cpp`
  - `EngineCore/src/io/paint_layer_runtime_io.cpp`
  - `EngineCore/src/rendering/canvas.cpp`
  - `EngineCore/src/rendering/composition_renderer.cpp`
  - `EngineCore/src/rendering/paint_layer_runtime.cpp`
  - `EngineCore/src/rendering/renderer.cpp`
  - `EngineCore/tests/CMakeLists.txt`
  - `EngineCore/tests/gl_integration_test.cpp`
  - `docs/index.md`
  - `docs/native_core_streamline_progress.md`
- Tests run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"`
  - Result: build passed.
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests"`
  - Result: build passed after restoring the constants include required by paint stamp layout.
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
  - Result: 132/132 tests passed.
- Phase notes:
  - Replaced the production paint destination type with `PaintLayerRuntime`; `rendering/canvas.h` is now only a temporary compatibility alias for older tests/includes.
  - Runtime binding state now stores `paint_runtime`, and `Renderer` / `CompositionRenderer` resolve paint payloads through that name.
  - Moved PNG import/export wrappers into `io/paint_layer_runtime_io.*`; the hot paint runtime now exposes only pixel import/export primitives.
  - Moved brush preset persistence/list/decode into `brush_engine/brush_preset_store.*`.
  - `engine_api.cpp` no longer fetches an active `Canvas` before command dispatch; brush settings and preset commands go through renderer-facing brush methods.
- Deferred issues:
  - The compatibility `Canvas` alias remains so direct GL tests and older includes can migrate incrementally.
  - Some shader/pass method and test names still use "canvas" where they refer to shader ABI or historical test labels; avoid renaming those until Phase 06 shader ABI cleanup.
  - Stroke session, brush program resources, and context backup still live inside `PaintLayerRuntime`; Phase 03 can now extract edit-session orchestration without the old Canvas API shape.
- Next phase recommendation:
  - Begin Phase 03 by shrinking `Renderer`: move pointer edit session state and project save/load/import runtime callbacks behind small direct owners or helpers, preserving the new `PaintLayerRuntime` boundary.

### Phase 03

- Status: complete on 2026-05-15.
- Changed files:
  - `EngineCore/include/io/project_runtime_payload_io.h`
  - `EngineCore/include/rendering/paint_edit_session.h`
  - `EngineCore/include/rendering/raster_layer_runtime.h`
  - `EngineCore/include/rendering/renderer.h`
  - `EngineCore/src/io/project_runtime_payload_io.cpp`
  - `EngineCore/src/rendering/paint_edit_session.cpp`
  - `EngineCore/src/rendering/raster_layer_runtime.cpp`
  - `EngineCore/src/rendering/renderer.cpp`
  - `EngineCore/tests/CMakeLists.txt`
  - `docs/index.md`
  - `docs/native_core_streamline_progress.md`
- Tests run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"`
  - Result: build passed.
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests"`
  - Result: build passed.
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
  - Result: 132/132 tests passed.
- Phase notes:
  - Added `RasterLayerRuntimeTable` as the paint payload runtime owner for binding rebuilds, active payload resolution, lookup creation, runtime initialization, shutdown, and context backup/restore.
  - Added `PaintEditSession` so pointer coordinate conversion, pressure smoothing, pen-down state, and stroke begin/move/end routing are local to edit-session state. `Renderer` now only commits layer/composition revisions and cache invalidation when the session reports a stroke commit.
  - Moved project save/load/import payload callbacks and PNG fit-to-layer import into `project_runtime_payload_io.*`, leaving `Renderer` as the document owner and rollback coordinator.
  - Removed the unused dialog callback and pending save/load path from `Renderer`; bridge save/load already call explicit project save/load APIs.
- Deferred issues:
  - Project IO still stores one paint payload chunk per raster layer because payload-keyed file chunks are Phase 05 scope.
  - Readback stays in `Renderer::readPixels` as the current presentation boundary; row repack remains isolated in `ReadbackBuffer`, with deeper GL lifecycle cleanup deferred to Phase 07.
  - Some names still say raster where they mean paint payload/runtime; keep broader naming migration with Phase 05/06 to avoid churn.
- Next phase recommendation:
  - Begin Phase 04 by splitting composition traversal/source evaluation from effect/cache execution. Reuse `RasterLayerRuntimeTable::lookup()` and keep typed pass entrypoints rather than adding `IRenderPass`.

### Phase 04

- Status: complete on 2026-05-15.
- Changed files:
  - `EngineCore/include/rendering/composition_renderer.h`
  - `EngineCore/include/rendering/frame_cache.h`
  - `EngineCore/src/rendering/composition_renderer.cpp`
  - `EngineCore/tests/frame_cache_test.cpp`
  - `docs/native_core_streamline_progress.md`
- Tests run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"`
  - Result: configure passed.
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"`
  - Result: build passed.
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests"`
  - Result: build passed.
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
  - Result: 133/133 tests passed.
- Phase notes:
  - Split composition evaluation into two stages: non-GL layer source resolve first, then GL submission for mask hook, effect chain, composite, and onion overlays.
  - Added `LayerRenderSourceIdentity` + `LayerRenderSourceResult` flow in `composition_renderer.cpp`, including resolved `composition/layer/frame/payload` identity for each source payload.
  - Moved effect ping-pong execution out of the previous member method into a direct effect-chain executor helper with explicit target ensure/reuse.
  - Added explicit mask and adjustment traversal hooks as no-op seams (deferred behavior) so render flow reads as source -> mask -> effects -> adjustment -> composite.
  - Added frame-cache tier vocabulary (`LayerSource`, `PostEffectLayer`, `CompositionPreview`, `CompositionExport`) while keeping storage behavior unchanged at composition-preview tier.
  - Added a tier-mismatch cache miss test to pin new cache-key semantics.
- Deferred issues:
  - Mask and adjustment behavior remain traversal hooks only; no functional passes yet.
  - Effect chain still supports `kColorMultiply` only and still uses four-float effect params.
  - Cache storage remains single composition-preview tier; layer/post-effect/export tier storage and targeted invalidation remain future work.
- Next phase recommendation:
  - Begin Phase 05 to introduce payload-keyed runtime/IO identity and property-address seams, then revisit cache key expansion once payload identity is durable across save/load.

### Phase 05

- Status: complete on 2026-05-15.
- Changed files:
  - `EngineCore/include/io/project_io.h`
  - `EngineCore/include/io/project_runtime_payload_io.h`
  - `EngineCore/include/project/composition.h`
  - `EngineCore/include/project/layer.h`
  - `EngineCore/src/io/project_io.cpp`
  - `EngineCore/src/io/project_runtime_payload_io.cpp`
  - `EngineCore/src/project/project_document.cpp`
  - `EngineCore/src/rendering/composition_renderer.cpp`
  - `EngineCore/src/rendering/renderer.cpp`
  - `EngineCore/tests/gl_integration_test.cpp`
  - `EngineCore/tests/image_import_test.cpp`
  - `EngineCore/tests/project_io_test.cpp`
  - `docs/native_core_streamline_progress.md`
- Tests run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"`
  - Result: build passed.
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
  - Result: 134/134 tests passed.
- Phase notes:
  - Project IO raster callbacks and chunk headers are now payload-keyed (`composition_id/layer_id/payload_index`), and file version bumped to `2`.
  - Save/load now round-trips every unique exposed payload per raster layer (canonical payload plus non-canonical exposure payloads), with strict duplicate/chunk-dimension validation.
  - Runtime payload save/load/import helper paths now use explicit payload identity and import payloads into the matching runtime binding rather than canonical-only layer identity.
  - Added forward-ready `LayerKind` variants and native property-address conventions, plus scoped revision fields (`composition.structure_revision`, layer `transform/content/mask` revisions).
  - Composition render/cache layer-stack revision hashing now includes structure/content-specific revisions and payload token identity.
- Deferred issues:
  - Property-address conventions are data-contract scaffolding only; no keyframe/undo mutation routing implemented yet.
  - Effect IDs and mask runtime ownership remain future work with Phase 06+ feature phases.
- Next phase recommendation:
  - Begin Phase 06 by separating brush CPU asset decode from context-bound GPU upload, then clean brush shader ABI/material uniform routing without widening renderer ownership.
- Depends on: Phase 00 payload identity audit.

### Phase 06

- Status: complete on 2026-05-16.
- Changed files:
  - `EngineCore/include/assets/asset_resolver.h`
  - `EngineCore/include/brush_engine/brush_runtime_resources.h`
  - `EngineCore/include/brush_engine/stamp_packing.h`
  - `EngineCore/include/io/animated_brush_tip_loader.h`
  - `EngineCore/src/assets/asset_resolver.cpp`
  - `EngineCore/src/brush_engine/brush_runtime_resources.cpp`
  - `EngineCore/src/brush_engine/stamp_packing.cpp`
  - `EngineCore/src/io/animated_brush_tip_loader.cpp`
  - `EngineCore/src/rendering/paint_layer_runtime.cpp`
  - `EngineCore/src/rendering/raster_paint_pass.cpp`
  - `EngineCore/tests/brush_stamp_packing_test.cpp`
  - `docs/native_core_streamline_progress.md`
- Tests run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
  - Result: 135/135 tests passed.
- Phase notes:
  - Split animated brush tip path into explicit CPU decode payloads (`AnimatedBrushTipDecoded`) and context-owned GPU upload in `brush_runtime_resources`, so decode logic no longer owns `Texture2D`/`Texture2DArray`.
  - Kept `BrushRuntimeResources` as derived GPU state and clarified rebuild intent in-code.
  - Marked `AssetResolver` `uid://` remote fetch/upload as explicitly deferred cache-only behavior to prevent accidental dependence on placeholder cloud paths.
  - Moved packed stamp ABI indices into `stamp_packing` constants and rewired paint mesh vertex attributes to those indices so pack layout and shader attribute wiring stay coupled.
  - Replaced repeated raster-pass texture/mask uniform branch ladders with a compact `BrushMaterialState` resolve/apply path and cached uniform helper.
- Deferred issues:
  - `AnimatedBrushTipLoader::decodeFromMemory` remains GIH-only; ABTT decode currently requires filesystem zip path.
  - Brush shader source still uses existing GLSL target/profile setup; this phase focused on ABI/layout and state cleanup, not shader language migration.
- Next phase recommendation:
  - Start Phase 07 by auditing explicit recreate ownership for brush textures/arrays, paint targets, and pass resources under context-loss restore, then tighten GL wrapper recreate contracts and remaining raw state edges.

### Phase 07

- Status: complete on 2026-05-16.
- Changed files:
  - `EngineCore/include/rendering/gl/mesh.h`
  - `EngineCore/include/rendering/gl/shader.h`
  - `EngineCore/include/rendering/gl/uniform_buffer.h`
  - `EngineCore/include/rendering/render_target_utils.h`
  - `EngineCore/src/rendering/brush_program_set.cpp`
  - `EngineCore/src/rendering/composition_renderer.cpp`
  - `EngineCore/src/rendering/effect_pass.cpp`
  - `EngineCore/src/rendering/frame_cache.cpp`
  - `EngineCore/src/rendering/gl/framebuffer.cpp`
  - `EngineCore/src/rendering/gl/mesh.cpp`
  - `EngineCore/src/rendering/gl/shader.cpp`
  - `EngineCore/src/rendering/gl/texture.cpp`
  - `EngineCore/src/rendering/gl/texture_array.cpp`
  - `EngineCore/src/rendering/gl/uniform_buffer.cpp`
  - `EngineCore/src/rendering/layer_composite_pass.cpp`
  - `EngineCore/src/rendering/onion_skin_pass.cpp`
  - `EngineCore/src/rendering/present_pass.cpp`
  - `EngineCore/src/rendering/renderer.cpp`
  - `EngineCore/tests/gl_resource_lifecycle_test.cpp`
  - `docs/index.md`
  - `docs/native_core_streamline_progress.md`
- Tests run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"`
  - Result: configure and `engine_core_tests` build passed.
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
  - Result: `engine_gl_tests` build passed; 136/136 tests passed.
- Phase notes:
  - Made `Mesh` explicitly non-copyable/movable and backed static vertex/index buffers with CPU bytes so `Mesh::recreate()` restores drawable geometry rather than only layout/capacity.
  - Made `UniformBufferObject` explicitly non-copyable/movable and added generation failure logging.
  - Preserved texture and texture-array CPU backup data across failed recreate attempts, and added clearer framebuffer/texture recreate failure logging.
  - Added shader source labels to `Shader` logs and wired pass/program source names for brush, composite, effect, onion skin, and present shaders.
  - Added `ensure_framebuffer_target` as a small target-allocation helper for composition output, effect ping-pong targets, and frame-cache entries; no resource manager or render graph added.
  - Made context restore ordering/logging explicit: paint runtime resources, render passes, composition renderer, then empty frame cache reinitialization.
  - Added a GL lifecycle regression proving mesh static vertex data still draws after recreate.
- Deferred issues:
  - Destructors still assume the caller follows the existing context/thread lifetime contract before object destruction; no cross-platform context abstraction added.
  - Dynamic instance-buffer contents are not preserved by `Mesh::recreate()`; current paint restore rebuilds meshes and stroke state rather than resuming in-flight instance buffers.
  - Frame cache still starts empty after context restore; preserving cached pixels across context loss remains intentionally deferred.
- Next phase recommendation:
  - Begin Phase 08 with validation hardening: keep the full native test gate, consider adding explicit context-restore renderer smoke coverage if platform hooks expose a stable fake loss/restore sequence, and audit docs/deferred issues before closing the streamline refactor.
- Depends on: Phase 01 pass contracts and Phase 06 brush resource ownership notes.

### Phase 08

- Status: complete on 2026-05-16.
- Changed files:
  - `EngineCore/tests/CMakeLists.txt`
  - `EngineCore/tests/animated_brush_tip_loader_test.cpp`
  - `EngineCore/tests/engine_command_test.cpp`
  - `EngineCore/tests/engine_project_document_test.cpp`
  - `EngineCore/tests/renderer_raster_layer_test.cpp`
  - `docs/index.md`
  - `docs/native_core_streamline_progress.md`
- Tests run:
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"`
  - Result: configure and `engine_core_tests` build passed.
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests"`
  - Result: `engine_gl_tests` build passed.
  - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
  - Result: 144/144 tests passed.
- Phase notes:
  - Added CPU brush-tip decode regression coverage for GBR parsing, GIH multi-layer pixel preservation, and GIH layer-dimension rejection.
  - Added engine command smoke coverage proving brush settings get/set and preset listing work through the active paint runtime command path.
  - Added project contract coverage for layer kind/property domain numeric stability and revision-field serialization.
  - Added active-frame paint payload exposure tests proving editable payload resolution follows frame exposures and rejects payloads owned by another layer.
  - Refreshed `docs/index.md` after adding validation test files.
- Deferred issues:
  - ABTT decode coverage still requires a filesystem zip fixture; no fixture was added in this phase.
  - No new manual UI QA run was performed; this phase closed the native test gate only.
- Next phase recommendation:
  - Treat the native streamline refactor as closed. Start future feature work from the current ownership boundaries and keep the 144-test native gate as the regression baseline.
- Depends on: all implementation phases and their deferred issue notes.
