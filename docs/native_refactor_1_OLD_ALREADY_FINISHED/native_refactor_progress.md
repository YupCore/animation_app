# Native Core Refactor Progress

## Phase 00 Baseline Lock

- Date: 2026-05-14
- Baseline commit: `7137a64a999aa405f38887273e1f9b9f19740c40`
- Scope: guardrail tests + baseline build/test command validation only
- Production architecture changes: none

## Command Transcript Summary (Windows/MSVC)

1. Toolchain path check
- Command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && where cl && where lib && where link"`
- Result: pass
- Resolved:
  - `D:\VS2026\VC\Tools\MSVC\14.50.35717\bin\Hostx64\x64\cl.exe`
  - `D:\VS2026\VC\Tools\MSVC\14.50.35717\bin\Hostx64\x64\lib.exe`
  - `D:\VS2026\VC\Tools\MSVC\14.50.35717\bin\Hostx64\x64\link.exe`

2. Fresh configure
- Command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"`
- Result: pass

3. Build tests
- Command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"`
- Result: pass
- Command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"`
- Result: pass

4. Run tests
- Command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- Result: pass (`55/55`)
- Command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"`
- Result: pass (`19/19`)

## Added/Extended Guardrail Tests

- `EngineCore/tests/engine_input_batch_test.cpp`
  - Added invalid-argument/unsupported cases:
    - null output view
    - null payload
    - empty event batch accepted
    - unsupported batch version
    - unexpected event size
    - non-zero `layout_padding0`
    - invalid pointer phase
    - invalid pointer kind
    - invalid coordinate space

- `EngineCore/tests/engine_status_test.cpp`
  - Added bridge enum stability coverage for:
    - brush command ids
    - pointer phase/kind/coordinate-space ids

## Manual Behavior Smoke

- Manual app verification reported by user before phase kickoff:
  - drawing works
  - behavior as intended
  - program stable

## Known Gaps (Explicit Defer)

- API-level error-string/status-path tests for `engine_resize`, `engine_save`, `engine_load`, and `engine_post_command` are not yet covered in `engine_core_tests` because that target currently avoids linking full renderer/engine runtime.
- Explicit automated test for "viewport/output resize does not mutate document semantics" is deferred until project/document state exists in phase 01.
- Dedicated PNG save/load round-trip test at engine API level is deferred; current phase keeps existing manual smoke and GL/resource tests.
- Overflow guard branch in input batch validation depends on platform integer limits and is not practically reachable in the current x64 wire contract (`event_count` is 32-bit while `size_t` is 64-bit).

## Phase 01 Project Document Bootstrap

- Date: 2026-05-14
- Starting commit: `496a826c1ee1ec44f9af6a90cf020dc057a6c801`
- Scope: add durable project/composition/layer runtime structs and renderer bootstrap wiring without changing brush draw path.

### Added Native Runtime Types

- `ProjectSettings`
- `LayerKind`
- `LayerTransform`
- `Layer`
- `RasterLayer`
- `Composition`
- `ProjectDocument`

All added as plain runtime structs with in-place `serialize()` and no duplicated schema mirrors.

### Added Native Functions

- `make_default_project_document()`
- `find_composition_by_id(ProjectDocument&, uint32_t)`
- `find_layer_by_id(Composition&, uint32_t)`
- `Renderer::initializeProjectDocumentDefaults()`

### Phase 01 Commands + Results

1. Configure
- Command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"`
- Result: pass

2. Build
- Command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"`
- Result: pass
- Command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"`
- Result: pass
- Command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"`
- Result: pass

3. Tests
- Command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure -R EngineProjectDocumentTest"`
- Result: pass (`3/3`)
- Command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- Result: pass (`58/58`)
- Command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"`
- Result: pass (`19/19`)

### Phase 01 Added Tests

- `EngineCore/tests/engine_project_document_test.cpp`
  - default bootstrap invariants
  - active id resolve helpers
  - serialization round-trip preserving raster payload index contract

### Phase 01 Remaining Gaps

- Automated integration test for renderer `setViewport` proving document settings unchanged is still deferred; current coverage validates document bootstrap at pure runtime-struct layer and keeps GL tests green.
- Manual app smoke for draw/save/load/resize after phase 01 not executed in this run.

## Phase 07 Project Creation And Save/Load

- Date: 2026-05-15
- Scope: explicit project-create ABI + project file save/load over runtime structs and raster payload chunks.

### Added Native API Surface

- `EngineProjectCreateParams`
- `engine_project_create_params_defaults_v1()`
- `engine_create_project(...)`
- `engine_save_project(...)`
- `engine_load_project(...)`

Legacy `engine_save` / `engine_load` now route through project save/load semantics.

### Added Native IO Modules

- `EngineCore/include/io/png_io.h`
- `EngineCore/src/io/png_io.cpp`
- `EngineCore/include/io/project_io.h`
- `EngineCore/src/io/project_io.cpp`

### Added/Updated Runtime Wiring

- `Renderer::createProject(const ProjectSettings&)`
- `Renderer::saveProjectToFile(const std::string&)`
- `Renderer::loadProjectFromFile(const std::string&)`
- `Canvas::exportSrgbRgba8(...)`
- `Canvas::importSrgbRgba8(...)`

### Added/Updated Tests

Added:
- `EngineCore/tests/engine_project_create_test.cpp`
- `EngineCore/tests/project_io_test.cpp`

Updated:
- `EngineCore/tests/engine_status_test.cpp`
- `EngineCore/tests/bridge_serialization_test.cpp`
- `EngineCore/tests/CMakeLists.txt`
- `EngineCore/tests/gl_integration_test.cpp`

### Phase 07 Commands + Results

1. Configure
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"`
- Result: pass

2. Build
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"`
- Result: pass
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target AnimationAPP"`
- Result: pass
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests --target engine_gl_tests"`
- Result: pass

3. Tests
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- Result: pass (`88/88`)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"`
- Result: pass (`26/26`)

### Phase 07 Verification Pass Fixes

- Added transactional rollback in `Renderer::createProject` and `Renderer::loadProjectFromFile` so partial failures restore previous valid runtime/document state.
- Removed stale unused `Renderer::syncActiveRasterLayerDimensionsFromCanvas` compatibility helper.
- Added GL smoke `ProjectIoRoundTripPreservesNonDefaultCompositionSizeAndRasterPixels` to cover:
  - non-default project dimensions through composition output
  - save/load project raster payload round-trip into render path

## Phase 08+ GL Foundation Cleanup

- Date: 2026-05-15
- Scope: finish phase 8 with explicit GL resource ownership, descriptor-backed recreate contracts, shared fullscreen-pass primitive, and a cleaner foundation for onion skin, frame cache, and effects work.
- ABI impact: none. C ABI and Flutter/native bridge contracts remain unchanged.

### Added Native GL / Rendering Types

- `TextureDesc`
- `FramebufferDesc`
- `FullscreenTriangle`
- `ReadbackBuffer`
- `render_target_desc.h` semantic descriptor helpers:
  - output RGBA8
  - composition output
  - linear canvas
  - scratch
  - smudge-state targets

### Resource Ownership And Lifecycle Changes

- Removed fake centralized GL management:
  - deleted production `IGLResource` / `ResourceType` inheritance
  - deleted `GLResourceManager`
  - deleted production `GLStateCache`
  - removed stale centralized-management comments and tests
- GL wrappers now expose direct concrete lifecycle methods:
  - `create`
  - `recreate`
  - `destroy`
  - `isValid`
- `Texture2D`
  - now stores full `TextureDesc`
  - move construction/assignment preserve descriptor, debug name, dimensions, and recreate behavior
  - `bind()` always calls `glActiveTexture` and `glBindTexture`
- `Framebuffer`
  - now stores full `FramebufferDesc`
  - move construction/assignment preserve descriptor, debug name, dimensions, and recreate behavior
- `Shader`
  - `use()` always calls `glUseProgram`
  - string-based uniform setters remain for tests/convenience only; production hot paths use explicit cached locations
- `Mesh`
  - `recreate()` restores recorded VAO/VBO/EBO/instance-buffer layout metadata
- `RasterPaintTargets`
  - owns framebuffer members directly with explicit ping-pong pointers
- `Canvas`
  - removed `m_screenMesh`
  - converted owned brush meshes, noise texture, and brush UBO to `unique_ptr`
  - keeps brush runtime textures as `shared_ptr` for now because loader/runtime resource structs still expose shared ownership
- `Renderer::readPixels`
  - uses `ReadbackBuffer` as the only presentation readback scratch/repack boundary

### Pass And Uniform Flow Changes

- `FullscreenTriangle`
  - now owns the core-profile VAO for fullscreen triangle drawing
  - used by `LayerCompositePass`, `PresentPass`, and `RasterPaintPass`
- `RasterPaintPass`
  - no longer receives or uses `ScreenMesh`
  - brush composite and smudge-state fullscreen draws now use `FullscreenTriangle`
  - brush stamp meshes remain separate and are only used for actual instanced brush geometry
- `BrushProgramSet`
  - owns static sampler bindings and UBO block binding for brush, composite, and smudge-state programs
  - caches explicit sampler/uniform locations for the affected passes
- `Canvas::bindShaderUBOs`
  - removed; duplicate uniform lookups are gone
- `CompositionRenderer`, `Renderer`, and `RasterPaintTargets`
  - use `render_target_desc.h` helpers instead of local descriptor builders

### Added/Updated Tests

Added:
- `EngineCore/tests/gl_resource_lifecycle_test.cpp`
  - framebuffer descriptor create dimensions
  - texture descriptor recreate restores kept data
  - fullscreen triangle initialize/recreate/shutdown lifecycle
  - brush program selection + uniform-cache availability smoke
  - raster targets/programs recreate smoke
  - canvas direct context-restore path remains paintable
  - texture move preserves recreate contract
  - framebuffer move preserves recreate contract
- `EngineCore/tests/readback_buffer_test.cpp`
  - reusable readback byte sizing
  - invalid dimension rejection
  - packed row copy
  - strided row copy/repack
- `EngineCore/tests/render_target_desc_test.cpp`
  - semantic descriptor helpers produce expected formats and dimensions

Updated:
- `EngineCore/tests/CMakeLists.txt`
- `EngineCore/tests/gl_integration_test.cpp`
  - removed obsolete global resource manager / state cache tests
  - kept raster/context-restore/composition smoke coverage

### Phase 08+ Commands + Results

1. Configure
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"`
- Result: pass

2. Build
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"`
- Result: pass
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"`
- Result: pass
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target AnimationAPP"`
- Result: pass

3. Tests
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- Result: pass (`101/101`)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"`
- Result: pass (`24/24`)

### Remaining Phase 08+ Notes

- Brush runtime textures intentionally remain `shared_ptr` until loader/runtime resource ownership is narrowed in a later pass.
- `Texture2DArray` still carries its older descriptor fields; it is not blocking phase 9 and can be cleaned when array targets become active production infrastructure.
- Phase 9 is ready to build on this foundation, but frame/exposure selection policy should stay outside GL pass code. The onion-skin pass should composite resolved targets; it should not decide timeline semantics.

## Phase 09 Onion Skin Foundation

- Date: 2026-05-15
- Scope: add frame/time primitives, active composition frame state, per-frame raster exposure mapping, and onion-skin compositing pass integration without timeline manager/cache/effects abstractions.
- ABI impact: none. C ABI and Flutter/native bridge contracts unchanged.

### Added Native Types And State

- `FrameTime` (`EngineCore/include/project/frame_time.h`)
- `FrameRange` (`EngineCore/include/project/frame_range.h`)
- `RasterLayer::RasterFrameExposure` plus exposure list on canonical raster payload
- `OnionSkinSettings` on `Composition`
- `Composition::duration_frames`
- `Composition::active_frame`
- `Composition::set_active_frame(FrameTime)`

### Added Native Rendering Pass

- `OnionSkinPass`
  - `EngineCore/include/rendering/onion_skin_pass.h`
  - `EngineCore/src/rendering/onion_skin_pass.cpp`
  - shader: `EngineCore/assets/shaders/onion_skin.frag`

Responsibilities:
- pass does only tinted/opacity compositing of already-resolved source targets
- frame/exposure selection remains in composition/renderer logic, outside GL pass internals

### Runtime Wiring Changes

- `CompositionRenderer`
  - now receives both `LayerCompositePass` and `OnionSkinPass`
  - resolves active/adjacent exposures by `FrameTime`
  - composites current frame raster first, then previous/next onion overlays with tint+opacity
  - skips missing adjacent exposures (no nearest-frame fallback)
- `Renderer`
  - adds `setActiveFrame(FrameTime)` entrypoint
  - raster runtime bindings now keyed by `(composition_id, layer_id, payload_index)`
  - active canvas routing resolves current frame exposure payload explicitly
  - runtime rebuild preserves existing canvases per payload key when possible
- `Canvas`
  - adds `getDisplayFramebuffer()` accessor for onion pass source compositing

### Serialization / Topology Validation Updates

- project/runtime structs now serialize:
  - layer frame range
  - composition duration/active frame/onion settings
  - raster exposure list
- `project_io` topology validation now enforces:
  - composition active frame bounds
  - valid half-open layer frame ranges
  - non-empty exposure list on canonical raster payload
  - exposure payload/frame bounds and layer-id consistency

### Added / Updated Tests

Added:
- `EngineCore/tests/frame_time_test.cpp`
- `EngineCore/tests/onion_skin_test.cpp`

Updated:
- `EngineCore/tests/gl_integration_test.cpp`
  - `OnionSkinDisabledRendersCurrentFrameOnly`
  - `OnionSkinOverlaysTintedFramesAndSkipsMissingExposure`
- `EngineCore/tests/renderer_raster_layer_test.cpp`
- `EngineCore/tests/CMakeLists.txt`

### Phase 09 Commands + Results

1. Configure
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"`
- Result: pass

2. Build
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"`
- Result: pass
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"`
- Result: pass

3. Tests
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- Result: pass (`106/106`)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"`
- Result: pass (`26/26`)

### Phase 09 Exit Check

- Native renderer resolves current + nearby frame raster exposures and composites onion overlays: yes
- Single-frame painting path still works (existing brush/composition/present GL integration tests remain green): yes
- Frame state remains separate from viewport/present sizing: yes

### Phase 09 Verification Pass (Post-Implementation)

- Date: 2026-05-15
- Purpose: explicit gap/regression sweep against `docs/native_refactor_phase_09_onion_skin.md`.

Fixes applied in verification pass:

- Onion tint compositing corrected to alpha-mask tinting so black-source strokes still display onion color.
  - updated: `EngineCore/assets/shaders/onion_skin.frag`
- Removed stale const-cast path and duplicate lookup drift by adding const overloads for document/layer find helpers and using them in renderer/composition code.
  - updated: `EngineCore/include/project/project_document.h`
  - updated: `EngineCore/src/project/project_document.cpp`
  - updated: `EngineCore/src/rendering/renderer.cpp`
  - updated: `EngineCore/src/rendering/composition_renderer.cpp`
- Added targeted GL regressions for phase-9 invariants:
  - active-frame switch keeps composition output size stable
  - onion tint works for black source content (alpha mask semantics)
  - updated: `EngineCore/tests/gl_integration_test.cpp`

Verification commands + results:

- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"` → pass
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"` → pass
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"` → pass (`108/108`)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests && ctest --preset x64-debug-gl-tests --output-on-failure"` → pass (`28/28`)

## Phase 10 Frame Cache Foundation

- Date: 2026-05-15
- Scope: bounded composition-preview frame cache with explicit keying, deterministic eviction, and explicit renderer invalidation entrypoints.
- ABI impact: none. C ABI and Flutter/native bridge contracts unchanged.

### Added Native Types

- `FrameCacheKey`
- `FrameCacheEntry`
- `FrameCacheConfig`
- `FrameCache`
- `CompositionRenderRequest`
- `Composition::render_revision`
- `Layer::render_revision`

### Runtime Wiring Changes

- Added cache module:
  - `EngineCore/include/rendering/frame_cache.h`
  - `EngineCore/src/rendering/frame_cache.cpp`
- `CompositionRenderer`
  - added `renderWithCache(FrameCache*, const CompositionRenderRequest&)`
  - cache key includes composition id, frame index, output size, quality tier, composition revision, layer-stack revision hash, onion-skin revision hash
  - non-cache `renderComposition(...)` remains as fallback
- `Renderer`
  - now owns and initializes bounded `FrameCache`
  - `renderActiveCompositionFrame` now uses cache-aware composition render request
  - added explicit `invalidateActiveCompositionFrameCache()`
  - stroke commit (`pointer up/cancel` after active draw) increments layer/composition render revisions and invalidates active composition cache
  - project create/load success paths invalidate cache
- Default document bootstrap now starts composition/layer render revisions at `1`.

### Added / Updated Tests

Added:
- `EngineCore/tests/frame_cache_test.cpp`
  - exact-key hit
  - frame mismatch miss
  - composition revision mismatch miss
  - layer revision mismatch miss
  - bounded LRU eviction
  - composition-only invalidation

Updated:
- `EngineCore/tests/gl_integration_test.cpp`
  - unchanged-frame cache hit reuse
  - invalidation-triggered rerender after layer content change
  - present/readback remains valid with cached composition output
- `EngineCore/tests/CMakeLists.txt`
  - includes new cache test and cache translation unit in GL test target

### Phase 10 Commands + Results

1. Configure
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"`
- Result: pass

2. Build
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build D:\source\animation_app\EngineCore\out\build\x64-debug-tests"`
- Result: pass
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"`
- Result: pass
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"`
- Result: pass

3. Tests
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- Result: pass (`119/119`)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"`
- Result: pass (`31/31`)

### Phase 10 Exit Check

- Unchanged frame renders reuse cached composition output: yes
- Dirty stroke edits invalidate and rerender affected composition cache entries: yes
- Cache behavior bounded and deterministic: yes
- Core and GL presets pass on Windows/MSVC: yes

### Phase 10 Verification Pass (Post-Implementation)

- Date: 2026-05-15
- Purpose: explicit implementation-gap/regression sweep against `docs/native_refactor_phase_10_frame_cache.md`.

Findings and fixes applied:

- Fixed live-stroke cache staleness regression.
  - Issue: renderer revisions were bumped on stroke commit only, so in-progress stroke frames could reuse stale cached composition output.
  - Fix: bypass frame-cache path during live canvas mutation (`isDrawing()` or `needsContinuousRendering()`), render composition directly for those frames.
  - updated: `EngineCore/src/rendering/renderer.cpp`

Verification commands + results:

- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build D:\source\animation_app\EngineCore\out\build\x64-debug-tests"` → transient `LNK1168` lock on `engine_core_tests.exe`, rerun `ctest` after lock cleared
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"` → pass (`119/119`)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"` → pass (`31/31`)

## Phase 11 Effect Stack And Import Readiness

- Date: 2026-05-15
- Scope: add first real composition effect path (`kColorMultiply`) and strict PNG import into the active editable raster layer, with frame-cache invalidation wiring.
- ABI impact: expanded C ABI with `engine_import_image(...)` and `ENGINE_IMPORT_IMAGE_FLAG_FIT_TO_LAYER_BOUNDS`.

### Added Native Types And Modules

Added:
- `EngineCore/include/project/effect.h`
  - `EffectType`
  - `Effect`
  - `EffectStack` (ordered effect list + revision counter)
- `EngineCore/include/rendering/effect_pass.h`
- `EngineCore/src/rendering/effect_pass.cpp`
- `EngineCore/assets/shaders/effect_color_multiply.frag`
- `EngineCore/tests/effect_pass_test.cpp`
- `EngineCore/tests/image_import_test.cpp`

Updated:
- `EngineCore/include/project/layer.h` (layer now persists `effect_stack`)
- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/io/png_io.h`
- `EngineCore/src/io/png_io.cpp`
- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/tests/gl_integration_test.cpp`
- `EngineCore/tests/engine_status_test.cpp`
- `EngineCore/tests/CMakeLists.txt`
- `EngineCore/CMakePresets.json`

### Runtime Wiring And Behavior

- Layer effect state is durable project data (`Layer::effect_stack`) with revision increments on stack edits.
- `EffectPass` owns shader compile/recreate and fullscreen color-multiply execution (`src -> dst`).
- `CompositionRenderer` applies enabled layer effects in stack order via ping-pong effect targets before layer compositing.
- Frame-cache layer stack revision key now includes effect stack revision and effect payload bits.
- `Renderer::importImageToActiveRasterLayer(const char* path, bool fit_to_layer_bounds)`:
  - validates active composition/layer/runtime state and raster ownership invariants
  - decodes PNG into `ImageRgba8`
  - enforces dimension match unless `fit_to_layer_bounds=true`, then nearest-neighbor scales to active raster bounds
  - uploads into active raster canvas, bumps raster/layer/composition revisions, invalidates active composition cache
- Added C ABI `engine_import_image(void* handle, const char* path, uint32_t flags)` with explicit flag validation and status/error plumbing.

### Phase 11 Tests

Added:
- `EngineCore/tests/effect_pass_test.cpp`
  - `ColorMultiplyMatchesExpectedOutput`
  - `DisabledEffectIsNoOp`
  - `TwoEffectSequenceIsDeterministic`
- `EngineCore/tests/image_import_test.cpp`
  - `ImportImageUpdatesActiveRasterAndRevisions`
  - `InvalidImportPathLeavesProjectUnchanged`

Updated:
- `EngineCore/tests/gl_integration_test.cpp`
  - `LayerEffectColorMultiplyVisibleInComposedOutput`
  - `EffectEditInvalidatesFrameCacheRenderKey`

### Phase 11 Commands + Results

1. Build (GL tests target)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build out\build\x64-debug-tests --target engine_gl_tests"`
- Result: pass

2. Tests (full)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- Result: pass (`132/132`)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"`
- Result: pass (`40/40`)

### Verification Pass Fix

- Issue found: new `WglRendererFixture` import tests failed to load shader assets because fixture setup did not initialize utility base paths.
- Fix: initialize shader asset root in fixture setup:
  - `EngineCore/tests/image_import_test.cpp`
  - `AnimationAPP::Utilities::setBasePaths(shaderAssetsBasePath(), "")`

### Phase 11 Verification Pass (Post-Implementation)

- Date: 2026-05-15
- Purpose: explicit implementation-gap/regression sweep against `docs/native_refactor_phase_11_effects_import_readiness.md`.

Findings and fixes applied:

- Added missing phase-plan coverage for import->paint workflow in GL integration tests.
  - Added `WglOpenGLFixture.ImportThenPaintWorkflowKeepsRasterEditable`.
  - updated: `EngineCore/tests/gl_integration_test.cpp`

- Added explicit C ABI failure-contract coverage for image import.
  - Added `WglRendererFixture.EngineImportImageReportsExplicitFailureStatus` covering:
    - unsupported flags -> `ENGINE_STATUS_INVALID_ARGUMENT`
    - missing file path -> `ENGINE_STATUS_ENGINE_FAILURE`
  - updated: `EngineCore/tests/image_import_test.cpp`

- Added direct `EffectStack` mutation invariants coverage (revision and enabled-state behavior).
  - Added `EffectStackTest.RevisionIncrementsOnMutations`
  - Added `EffectStackTest.HasEnabledEffectsTracksEnabledState`
  - added: `EngineCore/tests/effect_stack_test.cpp`

- Added explicit non-raster editability guard coverage to close phase intent around non-raster import eligibility boundaries.
  - Added `RendererRasterLayerTest.NonRasterActiveLayerIsNotEditable`
  - updated: `EngineCore/tests/renderer_raster_layer_test.cpp`

- Linked C ABI implementation into GL test target for the new API-level import status coverage.
  - updated: `EngineCore/tests/CMakeLists.txt`

Verification commands + results:

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"` -> pass
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"` -> pass (`132/132`)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"` -> pass (`40/40`)

### Phase 11 Exit Check

- At least one real native layer effect is applied in composition rendering: yes
- Imported PNG content becomes editable active raster content: yes
- Effect/import changes invalidate frame-cache render keys: yes
- Core + GL test presets pass on Windows/MSVC: yes
