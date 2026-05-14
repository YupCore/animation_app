# Native Refactor Phase 01 Subplan: Project And Composition CPU State

Master reference: `docs/native_core_refactor_master_plan.md` (Phase 1).

## Phase Goal

Introduce durable native project/composition/layer runtime state without changing current drawing behavior. Keep current `Canvas` pipeline as raster payload renderer and keep Windows present path unchanged.

## Boundaries

- No DTO, envelope, manager, or forwarding-only wrapper classes.
- No duplicated schema structs.
- No heap allocation in serialization paths.
- No large-struct copies for serialization.
- Viewport/output resize remains presentation-only.
- Project/document size is separate from viewport size.

## Files To Touch

- `EngineCore/include/project/project_settings.h` (new)
- `EngineCore/include/project/layer.h` (new)
- `EngineCore/include/project/composition.h` (new)
- `EngineCore/include/project/project_document.h` (new)
- `EngineCore/src/project/project_document.cpp` (new)
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/CMakeLists.txt`
- `EngineCore/tests/engine_project_document_test.cpp` (new)

Optional only if existing tests need adaptation:

- `EngineCore/tests/engine_status_test.cpp`
- `EngineCore/tests/gl_integration_test.cpp`

## New Types And Functions (Must Add)

Before writing production code, add these only:

1. `struct ProjectSettings`
- Why needed: stores durable document invariants (width, height, fps, duration, background) separately from viewport/present size.
- Fields (minimum): `uint32_t width`, `uint32_t height`, `uint32_t fps_num`, `uint32_t fps_den`, `uint32_t duration_frames`, `float bg_rgba[4]`.
- Serialization: in-place `serialize(Archive&)`.

2. `enum class LayerKind : uint8_t`
- Why needed: explicit payload discriminator for non-virtual layer model.
- Values now: `Raster`.

3. `struct LayerTransform`
- Why needed: direct shared transform data for composition layer math.
- Fields (minimum): position, scale, rotation, anchor.
- Serialization: in-place `serialize(Archive&)`.

4. `struct Layer`
- Why needed: common durable layer state required by composition model.
- Fields (minimum): `uint32_t id`, `std::string name`, `LayerKind kind`, `bool visible`, `float opacity`, `LayerTransform transform`, `uint32_t payload_index`.
- `payload_index` rule: index into the kind-specific payload array in `Composition`; never infer by id lookup or map.
- Serialization: in-place `serialize(Archive&)`.

5. `struct RasterLayer`
- Why needed: concrete first layer payload for existing canvas content.
- Fields (minimum): `uint32_t layer_id`, raster logical width/height, optional raster payload token/index owned by renderer-side runtime.
- Serialization: in-place for durable fields only (no GPU handles).

6. `struct Composition`
- Why needed: explicit ordered layer container, independent of viewport.
- Fields (minimum): `uint32_t id`, composition width/height, ordered `std::vector<Layer> layers`, and `std::vector<RasterLayer> raster_layers`.
- Ownership rule: ordering lives only in `layers`; `raster_layers` is payload storage, not an independent order list.
- Serialization: in-place `serialize(Archive&)`.

7. `struct ProjectDocument`
- Why needed: durable root runtime state for project + active selection.
- Fields (minimum): `ProjectSettings settings`, `std::vector<Composition> compositions`, `uint32_t active_composition_id`, `uint32_t active_layer_id`.
- Serialization: in-place `serialize(Archive&)`.

8. `ProjectDocument make_default_project_document()`
- Why needed: nontrivial bootstrap logic reused by renderer init and tests, avoids hardcoded 1920x1080 duplication.
- Behavior: one composition, one visible raster layer, defaults match current behavior.

9. `bool Renderer::initializeProjectDocumentDefaults()` (or equivalent non-alias method on renderer init path)
- Why needed: explicit renderer ownership of document bootstrap with validation and layer/canvas wiring.
- Must not be one-line alias; include invariant checks (nonzero dimensions, valid active ids, at least one composition/layer).

10. `Composition* find_composition_by_id(ProjectDocument&, uint32_t id)` and `Layer* find_layer_by_id(Composition&, uint32_t id)`
- Why needed: prevent repeated fragile id scans in renderer routing code.
- Constraint: keep as direct free/static functions with invariant checks; do not add a manager class.

## Functions/Types To Avoid In Phase 1

- No `ProjectManager`, `LayerManager`, `DocumentService`, factory classes.
- No virtual `LayerBase` hierarchy.
- No bridge/API create-project struct yet (`EngineProjectCreateParams` deferred to Phase 7).
- No save/load format migration yet beyond in-place struct serialize readiness.

## Implementation Steps

1. Add plain project-layer structs + in-place `serialize()` declarations/definitions.
2. Add default document bootstrap helper with current constants.
3. Add `ProjectDocument` member to renderer-owned native runtime state.
4. On renderer init, build default document, then initialize current canvas from active composition/raster dimensions.
5. Keep existing stroke/render path routed to current canvas object.
6. Ensure viewport resize path updates present/readback resources only, never `ProjectSettings` or composition dimensions.
7. Add focused tests for document bootstrap invariants and resize separation.
8. Add payload-index consistency assertions:
- every raster `Layer` has `payload_index < raster_layers.size()`
- every non-raster layer (future kinds) keeps `payload_index == UINT32_MAX`

## Invariants To Enforce

- `ProjectSettings.width > 0`, `height > 0`, `fps_num > 0`, `fps_den > 0`, `duration_frames > 0`.
- Exactly one default composition at bootstrap in this phase.
- Exactly one default editable raster layer at bootstrap in this phase.
- Active composition/layer ids resolve to existing entries.
- Composition dimensions equal project dimensions at bootstrap.
- For raster layers, `layers[i].payload_index` resolves to a valid `raster_layers` entry.

## Tests To Add/Run

Add:

- `engine_project_document_test.cpp`
  - Creates default document and validates all bootstrap invariants.
  - Verifies active ids resolve correctly.
  - Verifies one raster layer exists and is editable/visible.

Run on Windows MSVC environment:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests"
```

Manual smoke after tests:

- Existing brush stroke draw still works.
- PNG save/load behavior unchanged.
- Viewport resize does not mutate document settings.

## Expected Build/Compile Impact

- New `project/` headers and one `.cpp` added to native target.
- Renderer compile dependencies increase minimally with explicit include of project document types.
- No ABI changes in `engine_api.h` in this phase.

## Migration Notes

- Keep `Canvas` as raster payload renderer; do not split paint passes yet.
- Hardcoded bootstrap dimensions move to default `ProjectSettings` construction only.
- Existing runtime calls still target current canvas path, but canvas size source becomes active project/composition state.
- Keep `ProjectDocument` runtime-only for now; no ABI exposure in this phase.

## Handoff To Phase 2

Phase 1 must leave these concrete hooks for brush-resource split work:

- `Renderer` can resolve active composition/layer by id without scanning unrelated state.
- Raster-layer payload index contract is explicit and tested.
- No viewport-size fields are reused as document-size fields.

## Exit Criteria

- Renderer initializes with `ProjectDocument` containing one composition and one raster layer.
- Drawing path unchanged from user perspective.
- Viewport resize is presentation-only.
- Tests pass on `engine_core_tests` and relevant GL smoke tests.

## Simplification Check (Required Before Merge)

- Total logic centralized in plain structs + direct renderer wiring, no pass-through architecture layers.
- Any new helper function has invariant logic; no one-line alias helpers remain.
- No duplicated serialization schema introduced.
- No GPU resources in serializable project structs.
- No ownership confusion between document state and viewport/present state.
