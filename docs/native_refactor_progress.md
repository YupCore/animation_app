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
