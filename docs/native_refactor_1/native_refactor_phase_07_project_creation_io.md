# Native Refactor Phase 07 Subplan: Project Creation And Save/Load

Master reference: `docs/native_core_refactor_master_plan.md` (Phase 7).

## Phase Goal

Add explicit native project creation API and move save/load from implicit single-canvas PNG semantics to real project document semantics, with in-place serialization on runtime structs and explicit raster payload IO.

## Boundaries

- No duplicated schema structs.
- No DTO/envelope for internal native runtime state.
- No heap allocation in serialization codepaths.
- No copying large runtime structs for serialization.
- No virtual polymorphism for project IO.
- Keep ABI validation strict and explicit.
- Viewport resize must remain presentation-only.

## Preconditions

Phase 7 assumes these are already true:

- Durable `ProjectDocument` / `Composition` / `Layer` / `RasterLayer` structs exist with in-place serialize support or clear serialization extension points.
- Composition renderer path (phase 6) works for one or more raster layers.
- Raster layer runtime owns GPU surfaces separate from durable project fields.

If serialize hooks are missing on durable structs, add them directly to those structs first; do not introduce mirror serialization models.

## Files To Touch

Primary:

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/project/project_settings.h` (or existing project settings header)
- `EngineCore/include/project/project_document.h`
- `EngineCore/include/project/composition.h`
- `EngineCore/include/project/layer.h`
- `EngineCore/include/project/raster_layer.h` (if split)
- `EngineCore/include/io/project_io.h` (new)
- `EngineCore/src/io/project_io.cpp` (new)
- `EngineCore/include/io/png_io.h` (new or existing IO split)
- `EngineCore/src/io/png_io.cpp` (new or existing IO split)
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/CMakeLists.txt`
- `EngineCore/tests/engine_project_create_test.cpp` (new)
- `EngineCore/tests/project_io_test.cpp` (new)
- `EngineCore/tests/engine_status_test.cpp`
- `EngineCore/tests/bridge_serialization_test.cpp`
- `EngineCore/tests/gl_integration_test.cpp`
- `windows/runner/engine_plugin.cpp` (only if existing method map must expose create-project command immediately)

Optional:

- `docs/cpp_flutter_bridge.md` note update if bridge payload shape changes in this phase.

## New Types And Functions (Must Add)

Add only these phase-7 types/functions.

1. `struct EngineProjectCreateParams`
- Why needed: versioned/size-checked C ABI input for project invariants crossing bridge boundary.
- Required fields:
  - `uint32_t struct_size`
  - `uint32_t version`
  - `uint32_t width`
  - `uint32_t height`
  - `uint32_t fps_numerator`
  - `uint32_t fps_denominator`
  - `uint32_t duration_frames`
  - `float background_rgba[4]`
- Invariant: binary-compatible growth via `struct_size`/`version` checks.

2. `EngineStatus engine_create_project(void* engine, const EngineProjectCreateParams* params)`
- Why needed: explicit document creation command separates project semantics from viewport/output resizing.
- Required validation:
  - null checks
  - struct size/version compatibility
  - positive width/height/duration
  - fps denominator nonzero
  - finite background color components

3. `bool Renderer::createProject(const ProjectSettings& settings)`
- Why needed: renderer owns native runtime document lifetime and must rebuild composition/layer/runtime state from validated settings.
- Nontrivial responsibilities:
  - replace document root
  - create default composition and default raster layer
  - rebuild raster runtime bindings
  - resize composition output path to new project dimensions

4. `bool ProjectDocument::serialize(auto& archive)` (or equivalent concrete archive signature)
- Why needed: document root must serialize in place with runtime structs, no mirrors.
- Scope: include project settings, compositions, active ids, and layer durable fields.

5. `bool RasterLayer::serialize(auto& archive)` (or existing equivalent)
- Why needed: layer durable metadata and raster payload references/ids must serialize directly on runtime struct.
- Constraint: GPU handles/resources excluded; only durable identifiers/metadata serialized.

6. `bool save_project(const ProjectDocument& document, const ProjectRuntimeRasterSource& raster_source, const char* path)`
- Why needed: write durable metadata + raster bytes payloads together in one project file contract.
- Nontrivial rules:
  - stable format header/version
  - per-layer raster payload chunking
  - explicit dimension/format metadata

7. `bool load_project(ProjectDocument* document, ProjectRuntimeRasterSink* raster_sink, const char* path)`
- Why needed: reconstruct document state and restore raster layer payloads into runtime-owned raster surfaces.
- Nontrivial rules:
  - format/version validation
  - robust bounds checks
  - deterministic id/layer ordering restore

8. `bool read_png_rgba8(...)` / `bool write_png_rgba8(...)`
- Why needed: move PNG rules out of broad utility code into explicit IO functions reusable by project payload import/export path.
- Constraint: keep row-order/color-format behavior explicit and tested.
- Required concrete payload type: `ImageRgba8` with `int width`, `int height`, and `std::vector<uint8_t> pixels`.
- Ownership rule: this becomes the canonical PNG decode/encode path. Later image import phases reuse it and do not add a second decoded-image struct.

9. `EngineStatus engine_save_project(void* engine, const char* path)` and `EngineStatus engine_load_project(void* engine, const char* path)`
- Why needed: explicit ABI commands for project semantics; avoids overloading old canvas-only behavior.
- Compatibility rule:
  - either keep legacy `engine_save`/`engine_load` as aliases with documented semantics
  - or intentionally replace and document break in this phase file + status messages

Do not add one-line wrappers that simply rename existing calls without new validation or format rules.

## Types/Functions To Delete Or Inline In This Phase

- Remove direct `Canvas`-owned save/load PNG entrypoints as public persistence contract.
- Inline/delete temporary save/load helpers that bypass project document state.
- Delete silent fallback behavior that saves/loads only current framebuffer without project metadata.

If legacy function names remain for compatibility, they must forward through full project IO path with explicit status semantics.

## Implementation Steps

1. Add/create-project ABI contract:
- define `EngineProjectCreateParams` in `engine_api.h`
- implement strict validation in `engine_api.cpp`
- call `Renderer::createProject` on success

2. Finalize durable serialization on runtime structs:
- ensure `serialize()` exists on project/composition/layer/raster structs
- avoid mirror structs and copy buffers

3. Add project IO module:
- define file header + version
- write/read document metadata
- write/read raster payload chunks by layer identity

4. Hook renderer save/load:
- save: flush pending paint state, snapshot raster payloads from runtime, persist document+payload
- load: deserialize document, allocate/rebuild raster runtime, upload payload pixels, rebuild active routing

5. Wire ABI save/load commands:
- `engine_save_project` / `engine_load_project`
- maintain or intentionally replace legacy commands with documented behavior

6. Preserve resize boundary:
- project create/load changes document/composition dimensions
- viewport resize path unchanged and presentation-only

7. Add tests and run suites.

## Required Invariants

- Project dimensions/FPS/duration/background are durable project state and survive save/load.
- Active composition/layer ids are valid after create/load.
- No GPU runtime pointers/handles serialized.
- Raster payload data restored to matching raster layer ids and dimensions.
- Invalid params/file payloads fail with explicit engine status + error text.
- Legacy save/load behavior is either preserved through full project path or removed with explicit documented break.

## Tests To Add/Run

Add:

- `EngineCore/tests/engine_project_create_test.cpp`
  - valid params create project with expected settings
  - invalid params fail with expected status/error
  - create project resets active composition/layer to valid defaults

- `EngineCore/tests/project_io_test.cpp`
  - round-trip project settings/composition/layer metadata
  - round-trip raster payload for at least one layer
  - invalid header/version/size handling
  - malformed chunk bounds handling

Update:

- `EngineCore/tests/engine_status_test.cpp`
  - status mapping for create/save/load failures

- `EngineCore/tests/bridge_serialization_test.cpp`
  - ABI struct-size/version compatibility behavior

- `EngineCore/tests/gl_integration_test.cpp`
  - create project with non-default size and verify composition output dimensions
  - save/load and render smoke for restored raster content

Run on Windows MSVC environment:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"
```

Manual smoke:

- create new project with custom size/fps/duration/background through native call path
- draw brush stroke, save project, load project, verify stroke restoration
- viewport resize after load does not mutate project dimensions

## Expected Build/Compile Impact

- Adds IO translation units and tests.
- `engine_api.h` ABI surface expands.
- `engine_api.cpp` and `renderer.cpp` get stricter validation and lifecycle orchestration.

## Migration Safety

- Prefer additive ABI first (`engine_create_project`, project save/load names), then optionally map legacy calls.
- Keep old commands working until Flutter bridge subplan is ready, unless intentional break is explicitly documented and coordinated.
- If load path partially fails, keep previous valid runtime untouched and return explicit error.

## Handoff To Phase 8

Phase 8 GL resource cleanup can rely on:

- stable project/document lifecycle entrypoints
- stable project persistence contract
- clear separation between durable serialized state and runtime GL resource ownership

## Exit Criteria

- Native project creation supports explicit resolution/FPS/duration/background.
- Save/load restores project settings and at least one raster layer payload.
- Persistence uses in-place runtime struct serialization (no mirror schemas).
- Viewport resize remains presentation-only.
- Core + GL tests pass on Windows.

## Simplification Check (Required)

- New forwarding-only classes added: `0`.
- New serialization mirror structs added: `0`.
- New heap allocation in serialization path added: `0`.
- New ABI function without strict validation: `0`.
- Legacy persistence shortcuts bypassing project document after phase: `0`.
