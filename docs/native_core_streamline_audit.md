# Native Core Streamline Audit

Phase 00 baseline, recorded 2026-05-15. This document captures current native behavior and contracts before production code moves.

## Baseline Validation

Command run from repository root:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"
```

Result: 132/132 tests passed. Configure emitted existing third-party warnings for optional TLS libraries, AWK, CMake policy/deprecation, and Ninja recovered from a premature end-of-file warning. No baseline test failure.

## File Responsibility Map

| Area | Current owner files | Current responsibilities | Refactor pressure |
|---|---|---|---|
| Renderer orchestration | `EngineCore/include/rendering/renderer.h`, `EngineCore/src/rendering/renderer.cpp` | Engine init/shutdown, pass ownership, output FBO, readback, active project, frame dirty state, pointer routing, paint runtime binding rebuild, project save/load/import callbacks, dialog pending paths, context loss/restore, ImGui resources. | Too broad. Keep frame orchestration, output/readback, pass ordering, dirty/cache decisions. Move runtime table, project IO payload callbacks, pointer edit session, and file dialog state later. |
| Canvas compatibility paint owner | `EngineCore/include/rendering/canvas.h`, `EngineCore/src/rendering/canvas.cpp` | Paint targets, brush programs, brush UBO, noise map, mesh layouts, brush runtime resources, stroke state, hover velocity, PNG import/export, brush preset IO, context backup/restore. | Temporary destination abstraction. Phase 02 should split paint surface/runtime, brush edit session, IO/assets, pass resources. |
| Composition renderer | `EngineCore/include/rendering/composition_renderer.h`, `EngineCore/src/rendering/composition_renderer.cpp` | Output sizing, cache key construction, layer traversal, frame exposure resolve, runtime lookup, effect ping-pong allocation, onion-skin overlay collection, compositing. | Needs render-source/evaluation split before masks/media/effects multiply. Avoid generic pass interface now. |
| Raster paint pass | `EngineCore/include/rendering/raster_paint_pass.h`, `EngineCore/src/rendering/raster_paint_pass.cpp` | Brush draw submission, soft-mask segments, scratch/live compositing, smudge bucket update, brush material sampler branches, local draw-state cache. | Accept GL here, but Phase 01 should make state contracts explicit and reduce repeated uniform/sampler ladders. |
| GL wrappers | `EngineCore/include/rendering/gl/*`, `EngineCore/src/rendering/gl/*` | Move-only-ish wrappers for textures, arrays, FBOs, shaders, mesh, UBO, fullscreen triangle. Descriptors preserve recreate data for core resources. | Valid GL home. Future helpers should preserve real invariants, not become a resource manager. |
| Frame cache | `EngineCore/include/rendering/frame_cache.h`, `EngineCore/src/rendering/frame_cache.cpp` | Whole-composition output cache, bounded entry count/pixel budget, LRU tick, composition-wide invalidation. | Current key tracks composition/frame/output/quality/composition revision/layer stack/onion skin. No layer/effect tier, mask revision, tile tier, or targeted layer invalidation. |
| Project IO | `EngineCore/include/io/project_io.h`, `EngineCore/src/io/project_io.cpp` | Serializes `ProjectDocument` plus PNG chunks through runtime raster callbacks. | Correct for one raster chunk per layer, incorrect for multiple exposed payloads per layer because callback/chunk identity is composition/layer only. |
| Brush assets | `EngineCore/include/assets/*`, `EngineCore/src/assets/*`, `EngineCore/include/io/animated_brush_tip_loader.h`, `EngineCore/src/io/animated_brush_tip_loader.cpp` | URI parsing/resolution, singleton cache index, placeholder `uid://` fetch/upload, GIH/ABTT decode, direct GL texture/texture-array creation. | CPU decode and context-bound GPU upload are fused in `AnimatedBrushTipLoader`. `AssetResolver` singleton has placeholder cloud behavior. |
| Engine API commands | `EngineCore/include/engine_api.h`, `EngineCore/src/engine_api.cpp` | C ABI structs, engine lifetime, render/readback, pointer/key, save/load/create/import, command payload encode/decode. | Command handling still asks `Renderer::getCanvas()` before dispatch; brush settings and preset commands are Canvas-bound. |
| Presentation/readback | `PresentPass`, `Renderer::readPixels`, `ReadbackBuffer` | Composition output encoded/presented into RGBA8 output FBO, read through `glReadPixels`, optional row repack. | Explicit boundary today. Phase 01/07 should document readback GL state; do not remove until Windows texture path changes. |

## GL Call Classification

| Classification | Files | Notes |
|---|---|---|
| GL wrappers | `src/rendering/gl/framebuffer.cpp`, `fullscreen_triangle.cpp`, `mesh.cpp`, `shader.cpp`, `texture.cpp`, `texture_array.cpp`, `uniform_buffer.cpp` plus matching headers | Allowed. Own GL object lifecycle, descriptor/recreate behavior, shader logs, FBO completeness, buffer upload. |
| Render passes | `raster_paint_pass.cpp`, `layer_composite_pass.cpp`, `effect_pass.cpp`, `onion_skin_pass.cpp`, `present_pass.cpp`, `brush_program_set.cpp`, `raster_paint_targets.cpp` | Allowed. These should set complete state contracts at entry. `brush_program_set.cpp` is shader ABI/program setup rather than a draw pass. |
| Temporary compatibility owner | `canvas.cpp` | Many GL calls remain because Canvas owns paint resources, mesh layout, UBO, backup/restore, import/export. Accept only until Phase 02/06/07 split owners. |
| Presentation/readback boundary | `renderer.cpp` (`setViewport`, `readPixels`, output FBO), `readback_buffer.cpp` | Allowed boundary, but state contract must be explicit. `setClearColor`/`clear` are legacy raw GL utility calls in Renderer. |
| Debug/test harness | `render_debug.cpp`, `tests/*gl*`, `effect_pass_test.cpp`, `image_import_test.cpp` | Allowed for diagnostics and WGL coverage. |
| GL leak to watch | `io/animated_brush_tip_loader.cpp` | CPU asset decode creates `Texture2D`/`Texture2DArray` directly. Needs CPU decode result plus separate GPU upload owner when brush resources are cleaned up. |

## Pass State Contracts

| Pass/boundary | Inputs | Outputs | State currently set | Recreate/failure contract |
|---|---|---|---|---|
| `RasterPaintPass::renderBrushInstances` | Packed stamp words, projection, brush settings, brush resources, paint targets, UBO, brush program selection. | Scratch target receives coverage or color stamp data. | Program, UBO, texture units, framebuffer via targets, blend state for brush accumulation, sRGB disabled; contains debug `glGet*` probes around blend state. | Returns void; failure mostly by missing state/no draw/log. Phase 01 should make failure/log behavior clearer before movement. |
| `RasterPaintPass::renderSoftMaskSegments` | Packed segment words, projection, brush settings, soft-mask mesh. | Scratch/soft mask target contribution. | Disables sRGB, enables blend, `GL_ONE, GL_ONE`, `GL_MAX`; restores partial blend/sRGB state afterward. | Returns void; depends on valid targets/programs. |
| `RasterPaintPass::compositeToCanvas` | Scratch, live/clean canvas target, brush settings, scissor rect. | Clean canvas ping-pong target. | FBO, optional scissor, sampler units 0/1/2, blend/sRGB toggles, fullscreen draw. | Returns void. State is local but not expressed as a named contract. |
| `RasterPaintPass::compositeScratchOverLive` | Scratch color target, live canvas target, brush settings, scissor rect. | Work/live destination with scratch over existing content. | Enables alpha-over blend, enables sRGB for composite, sampler unit 1, fullscreen draw, clears output flag after. | Returns void; used by live canvas sampling brushes. |
| `RasterPaintPass::clearScratchRect` | Scratch target and optional rect. | Transparent scratch region. | Optional scissor, clear color, `glClear`. | Returns void. |
| `RasterPaintPass::updateMyPaintSmudgeBucket` | One packed instance, brush settings, smudge state textures. | Smudge ping-pong state. | Disables blend, sets uniforms, binds canvas/smudge textures on units 6/7, draws fullscreen/scratch update, then restores additive blend. | Returns void. |
| `LayerCompositePass::beginCompositionTarget` | Composition output FBO, background color. | Cleared composition target. | Binds target with viewport, disables blend/scissor/sRGB, clears color. | Logs debug FBO status; void. |
| `LayerCompositePass::compositeRasterLayer` | `LayerCompositeState`, source texture ID, target FBO. | Target alpha-composited layer. | Binds target, enables alpha-over blend, sets matrix/size/opacity uniforms, binds source on unit 0, fullscreen draw. | Returns false for invalid shader/VAO/target/source size/texture. |
| `EffectPass::applyColorMultiply` | Source FBO, destination FBO, effect params, UV transform. | Destination FBO. | Rejects same FBO, binds dst, disables blend/scissor/depth/sRGB, uniforms, source unit 0, fullscreen draw. | Returns false for invalid resources, wrong type, size mismatch, GL error. |
| `OnionSkinPass::compositeTinted` | Source FBO, target FBO, tint, opacity. | Target overlay. | Binds target, disables scissor/sRGB, enables alpha-over blend, source unit 0, fullscreen draw. | Returns false on invalid resources/draw failure. |
| `PresentPass::presentToOutput` | Composition output FBO, RGBA8 output FBO. | Output FBO ready for readback. | Binds output, disables scissor/blend/sRGB, source unit 0, fullscreen draw, then enables blend. | Returns false on invalid resources. Phase 01 should decide whether reenabling blend is contract or legacy cleanup. |
| `Renderer::readPixels` | Output FBO, destination pointer, stride. | Caller buffer in RGBA rows. | Binds read FBO, `GL_PACK_ALIGNMENT=1`, `glReadPixels`, optional `ReadbackBuffer::copy_to`, restores pack alignment 4 and read FBO 0. | Silent return on invalid dst/FBO/size/scratch. Keep boundary but improve failure reporting later. |

## Canvas Responsibility Disposal

| Current Canvas responsibility | Current methods/fields | Future owner |
|---|---|---|
| Editable paint surface targets and display source | `RasterPaintTargets m_paintTargets`, `initialize`, `resize`, `clear`, `getDisplayFramebuffer`, `getDisplayTextureID` | Paint layer runtime / paint surface runtime. |
| Brush stroke session and hover velocity | `BrushStrokeState`, `beginStroke`, `continueStroke`, `updateHoverPosition`, `update`, `endStroke`, pressure/tilt helpers | Brush edit session / stroke runtime. |
| Brush settings storage | `BrushSettings m_brushSettings`, `getBrushSettings`, `applyBrushSettings` | Brush settings owner reachable from engine API without Canvas. |
| Brush GPU resources | `BrushRuntimeResources`, `reloadBrushRuntimeResources`, noise map | Brush resource owner; CPU asset decode separated from GPU upload. |
| Brush shader program and UBO setup | `BrushProgramSet`, `TypedUniformBuffer`, `createBrushUBO`, `updateUBO`, `initializeRasterPaintPassResources` | Brush draw module / paint pass resource bundle. |
| Mesh/instance layout | `createMesh`, instance vectors | Brush draw module near `stamp_packing` layout contract. |
| Paint GL submission | `RasterPaintPass m_rasterPaintPass` and calls inside `update`/`endStroke` | Keep in `RasterPaintPass`; Canvas replacement orchestrates direct calls. |
| PNG import/export of canvas pixels | `saveToFile`, `loadFromFile`, `exportSrgbRgba8`, `importSrgbRgba8` | IO/project runtime payload source/sink. |
| Brush preset file IO | `saveBrushPreset`, `loadBrushPreset`, `loadBrushPreset(data)` | Brush preset repository/helper or engine command owner; avoid Canvas dependency. |
| Context backup/restore | `backup`, `releaseGpuResourcesForContextLoss`, `onResourcesRecreated`, `m_backupPixels` | Paint runtime resource lifecycle, coordinated by Renderer context events. |
| Default brush generation | `createDefaultBrushes` | Brush preset/tooling path, not paint surface. |

Read-only media boundary: imported stills, image sequences, and video must remain source layers. Editable pixels belong to paint payloads or future mask payloads. The current `importImageToActiveRasterLayer` mutates the active raster paint surface as an early workflow convenience; future media-layer import must not use this as a model for editable media.

## Active Canvas API Dependencies

`engine_api.cpp` calls `Renderer::getCanvas()` before command dispatch. Current Canvas-dependent commands:

- `ENGINE_COMMAND_BRUSH_SETTINGS_GET`: reads `canvas->getBrushSettings()`.
- `ENGINE_COMMAND_BRUSH_SETTINGS_SET`: decodes payload and calls `canvas->applyBrushSettings(settings)`.
- `ENGINE_COMMAND_BRUSH_PRESET_LOAD`: calls `canvas->loadBrushPreset(preset_name)` and returns `canvas->getBrushSettings()`.

`ENGINE_COMMAND_BRUSH_PRESET_LIST` only scans the preferences brush directory, but it is still blocked by the up-front Canvas lookup. Before Canvas deletion, command dispatch needs a brush settings/preset owner independent of active paint surface allocation.

Renderer direct Canvas dependencies:

- Render loop advances `active_canvas->update()` before composition render.
- Pointer routing converts output pixels to canvas coordinates and calls `beginStroke`, `continueStroke`, `updateHoverPosition`, `endStroke`.
- Context loss/restore calls `backup`, `releaseGpuResourcesForContextLoss`, `onResourcesRecreated` for every runtime canvas.
- Project save/load/import callbacks initialize Canvas instances and call `exportSrgbRgba8` / `importSrgbRgba8`.
- Active brush settings setter writes `active_canvas->getBrushSettings() = settings`, bypassing `applyBrushSettings`.

## Payload Identity And Project IO

Current durable identity:

- `ProjectDocument.active_composition_id` and `active_layer_id`.
- `Composition.id`, dimensions, active frame, `render_revision`.
- `Layer.id`, `kind`, `payload_index`, `render_revision`, `effect_stack.revision`.
- `RasterLayer.layer_id`, dimensions, `payload_token`, and `exposures`.
- `RasterFrameExposure.frame_index` to `raster_payload_index`.

Current runtime identity:

- `RasterLayerBinding { composition_id, layer_id, payload_index, runtime_index }`.
- `RasterLayerRuntimeLookup::find(composition, layer)` returns first binding for layer; overloaded find includes payload.
- Renderer has duplicate helper scans: local `find_raster_runtime_state`, `resolve_active_payload_index`, `count_raster_runtime_entries`, `rebuildRasterLayerRuntimeBindings`.

Current project IO identity:

- `ProjectRuntimeRasterSource::read_layer_rgba8(user, composition_id, layer_id, out_image)`.
- `ProjectRuntimeRasterSink::write_layer_rgba8(user, composition_id, layer_id, image)`.
- File raster chunks store `{ composition_id, layer_id, width, height, png_bytes }`.
- Save writes `count_raster_layers(document)` chunks and only reads `layer.payload_index`.
- Load rejects duplicate `(composition_id, layer_id)` chunks.

Finding: project IO cannot round-trip every exposed raster payload when one layer has multiple `RasterFrameExposure` payloads. Runtime bindings can represent multiple payloads, but IO callbacks and chunk keys collapse them to one chunk per layer. Phase 05 must key chunks and callbacks by payload identity, likely composition/layer/payload index or stable payload ID. Existing `ProjectIoTest.SaveLoadRoundTripPreservesProjectAndRasterPayload` and WGL project IO smoke cover one payload only.

## IDs, Revisions, And Gaps

| Entity | Exists now | Gap |
|---|---|---|
| Project | Settings and active IDs, no project ID observed. | Project/file identity not needed yet; future undo/keyframes may need document revision. |
| Composition | `id`, `render_revision`. | No explicit layer-stack revision field; cache hashes layers each render. |
| Layer | `id`, `render_revision`, transform/opacity/frame range. | `LayerKind` only has `Raster`; no stable property address model. |
| Raster/Paint payload | `payload_index`, `payload_token`, exposure payload index. | `payload_token` is not used by runtime binding or IO chunk key. Paint vs media naming not separated. |
| Effect | Type plus four params; stack `revision`. | No effect ID, typed params, or property address for keyframes/undo. |
| Mask | None. | Need mask ID, kind, revision, and property paths before mask passes. |
| Cache | Whole composition key includes frame, output size, quality, composition revision, layer-stack hash, onion-skin hash. | No layer source/post-effect tiers, mask revision, media revision, tile/export tier. `invalidateLayer` currently invalidates whole composition. |

Mutation discipline observed:

- Pointer stroke end increments active layer `render_revision` and composition `render_revision`, then invalidates active composition cache.
- Import image increments active raster/layer/composition revisions and invalidates cache.
- Effect stack mutators increment stack `revision`; effect edit cache test proves key changes.
- Active frame changes do not mutate composition dimensions; output size remains stable in WGL tests.

## Asset Resolver And Brush Tip Boundaries

- `AssetResolver` is a singleton with `assets://`, `file://`, and `uid://` schemes.
- `uid://` only checks cache; `fetchAsync` and `uploadAsset` are placeholders that log and return empty strings.
- Cache path is `{prefDir}/brush_cache/{uid}.bin`; in-memory UID index is rebuilt by scanning files.
- `AnimatedBrushTipLoader` parses GIH/ABTT metadata and GBR/PNG pixel data, then directly allocates `Texture2D`/`Texture2DArray`.
- `loadGBRFromMemory` is the useful CPU-only decode seam. `load`, `loadFromMemory`, `loadGBR`, and ABTT path cross into GL upload.

Phase 06 should preserve `loadGBRFromMemory`-style CPU decode, add a CPU brush-tip payload shape if needed, and move GL texture creation into context-owned brush runtime resources.

## Context Restore Contract

Current flow:

- `Renderer::onContextLost` asks every runtime Canvas to `backup()` and `releaseGpuResourcesForContextLoss()`, destroys output FBO/readback and pass/cache resources, then shuts down ImGui GL.
- `Renderer::onContextRestored` reloads GL functions, disables dither, recreates ImGui/icons, asks every Canvas to `onResourcesRecreated()`, recreates passes, initializes composition renderer and frame cache, then calls `setViewport`.
- `Canvas::onResourcesRecreated` recreates paint targets, brush program set, noise map, brush runtime resources, pass wiring, meshes, UBO, and restores clean source from linear backup if valid.
- GL wrapper tests cover descriptor-backed recreate for texture/framebuffer/fullscreen triangle and Canvas direct restore.

Gap: resource recreate ownership is split across Renderer and Canvas. Later phases should keep CPU descriptors sufficient for recreate and avoid raw GL handles as durable state.

## Tests Protecting Later Phases

| Behavior | Tests |
|---|---|
| Bridge/command ABI structs and enum stability | `bridge_serialization_test.cpp`, `engine_status_test.cpp`, `engine_project_create_test.cpp`, `engine_input_batch_test.cpp` |
| Project document/raster payload invariants | `engine_project_document_test.cpp`, `renderer_raster_layer_test.cpp`, `onion_skin_test.cpp`, `composition_renderer_test.cpp` |
| Project IO single-payload round trip and malformed input rejection | `project_io_test.cpp`, `gl_integration_test.cpp::ProjectIoRoundTripPreservesNonDefaultCompositionSizeAndRasterPixels` |
| Import mutation/revision behavior | `image_import_test.cpp`, `gl_integration_test.cpp::ImportThenPaintWorkflowKeepsRasterEditable` |
| Brush stroke math and stamp ABI | `brush_stroke_sampler_test.cpp`, `brush_stamp_packing_test.cpp`, WGL brush shader tests |
| GL wrappers/resource lifecycle/context restore | `gl_resource_lifecycle_test.cpp`, `gl_integration_test.cpp::RasterPaintTargetsRecreateMaintainsPingPongAndSmudgeInvariants` |
| Pass shaders and compositing | `effect_pass_test.cpp`, WGL `LayerCompositePass*`, `PresentShaderEncodesLinearCanvasToSrgb`, effect visibility tests |
| Composition cache and invalidation | `frame_cache_test.cpp`, WGL `CompositionRendererCache*`, `CachedCompositionOutputStillPresentsAndReadsBack`, `EffectEditInvalidatesFrameCacheRenderKey` |
| Onion skin exposure/rendering | `onion_skin_test.cpp`, WGL `OnionSkin*` tests |
| Readback row handling | `readback_buffer_test.cpp`, WGL cached readback test |

## Phase 01 Handoff

- Start with pass contracts above. Do not add `IRenderPass`.
- Best first helpers: fullscreen source-to-target setup, explicit blend/composite state setup, sampler slot constants, and debug-only state probes.
- Keep GL calls inside wrappers, passes, Renderer readback/presentation boundary, and tests.
- Treat `PresentPass` reenabling blend and `RasterPaintPass` debug `glGet*` probes as audit points.
- Do not move Canvas ownership in Phase 01 unless a pass contract fix requires a tiny local change.
- Preserve current tests as the phase gate; WGL pass/cache/brush/context tests are especially relevant.
