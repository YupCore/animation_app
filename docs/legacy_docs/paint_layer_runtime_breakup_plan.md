## Final Plan: Full 3-phase breakup of `paint_layer_runtime.cpp`

### Phase 1 — Move pure helpers out (~540 LoC, zero behavior change)

**1.1** Create `EngineCore/include/rendering/raster/paint_layer_pixel_io.h` + `src/rendering/raster/paint_layer_pixel_io.cpp`
- Move: `srgbBytesToLinearFloats`, `linearFloatsToSrgbBytes`, `readLinearPaintLayerPixels`, `readLinearPaintLayerPixelsRect`, `linearFloatsGlRectToSrgbTopToBottom`, `flip_rows_rgba8`, and the `g_paintLayerGpuReadbackCount` counter + `debugResetGpuReadbackCount`/`debugGpuReadbackCount` static accessors.
- ~120 LoC out.

**1.2** Extend `EngineCore/include/brush_engine/stamp_packing.h` + `src/brush_engine/stamp_packing.cpp`
- Move: `make_brush_settings_layout(const BrushSettings&)`, `append_packed_brush_stamp_for_settings(...)`, `packed_words_per_brush_stamp(...)`.
- `BrushSettingsLayout` already lives in `brush_engine/brush.h`, so the layout builder belongs here.
- ~210 LoC out.

**1.3** Create `EngineCore/include/brush_engine/stamp_extents.h` + `src/brush_engine/stamp_extents.cpp`
- Move: `unpack_snorm_pair`, `unpack_unorm_pair`, `packed_float_word`, `blur_radius_px`, `smudge_sample_extent_px`, `stamp_write_radius_px`, `stamp_source_padding_px`, `stamp_source_sampling_rect`, `rect_from_packed_instances`, `source_sampling_rect_from_packed_instances`.
- Pure introspection over packed stamp words + `BrushSettings`. Lives next to `stamp_packing` because they decode the same word layout.
- ~280 LoC out.

**1.4** Extend `EngineCore/include/rendering/raster/raster_tile.h` (next to existing `raster_rect_intersection`, `raster_rect_union`, `raster_layer_bounds`)
- Move: `rect_from_float_bounds`, `inflate_rect`, `align_rect_to_tiles`, `rect_contains`.
- Inline in header is fine (they're 5-10 LoC each).
- ~50 LoC out.

After Phase 1: anonymous namespace in `paint_layer_runtime.cpp` is ~150 LoC down from ~830. Total file drops from 3,420 → ~2,880 LoC.

### Phase 2 — Concept extractions, fold into existing classes per your choice (~900 LoC out)

**2.1 Fold mesh layout setup into `BrushProgramSet`**
- Add `Mesh quad_mesh, color_quad_mesh, color_mix_quad_mesh, blur_quad_mesh, smudge_quad_mesh, soft_mask_segment_mesh;` (or pointers/unique_ptrs to match current ownership) as members.
- Add `bool createInstanceMeshes()` method that holds the 261-line vertex-attribute setup currently in `PaintLayerRuntime::createMesh`.
- `BrushProgramSet::initialize` and `recreate` call `createInstanceMeshes`.
- `BrushProgramSet::shutdown` resets them.
- `RasterPaintPass::initialize` already takes 6 separate `Mesh*` arguments — those pointers now come from `BrushProgramSet` instead of `PaintLayerRuntime`.
- ~265 LoC out of `paint_layer_runtime.cpp`.

**2.2 Fold brush tip outline cache into `BrushToolState`**
- Move into `brush_tool_state.cpp`'s anonymous namespace: `coverage_to_outline` (BFS), `create_outline_texture`, `create_outline_texture_array`, `is_analytic_brush_tip_preview`, `clear_brush_tip_outline_cache`.
- Move `bakeBrushTipCoverageLayer` and `rebuildBrushTipOutlineCache` to be private methods on `BrushToolState`, taking the brush shader + UBO + quad mesh as injected dependencies via a new `BrushToolState::setBakeContext(BrushProgramSet*, UniformBuffer<BrushSettingsLayout>*, Mesh* quadMesh)` setter (called once by `PaintLayerRuntime::initializeSharedResources`).
- Hook the outline-cache rebuild into `applySettings()` and `reloadResources()` so it happens automatically when the brush changes, eliminating the explicit `rebuildBrushTipOutlineCache(...)` calls from `PaintLayerRuntime::refreshBrushToolState`.
- ~350 LoC out.

**2.3 Fold noise map into `BrushToolState`**
- `BrushToolState` already holds GPU assets in `BrushRuntimeResources`. Add `std::unique_ptr<Texture> noiseMap;` to `BrushRuntimeResources` (it's a per-brush-engine GPU asset, not per-paint-layer).
- Move `loadNoiseMap()` body into a `BrushToolState::loadNoiseMap()` method or directly into `applySettings()`/init.
- `RasterPaintPass::initialize` already takes a `Texture* noise_map` — that pointer now comes from `BrushToolState::resources().noiseMap.get()`.
- ~40 LoC out.

**2.4 New `EngineCore/include/rendering/raster/paint_workspace_window.h` + `src/.cpp`** — class `PaintWorkspaceWindow`
- Owns: `TiledRasterRuntime* m_canonical`, `RasterPaintTargets* m_targets`, `BrushProgramSet* m_programs` (for `initializeRasterPaintPassResources` calls), `RasterPaintPass* m_pass`, layer width/height, `m_usesBoundedWorkspace`, `m_workspaceRect`.
- Methods: `bool ensureForWriteRect(RasterIntRect, const BrushSettings&, bool samples_paint_layer_color)`, `bool rebuild(RasterIntRect)`, `bool copyCanonicalToWorkspace()`, `bool flushDirtyRect(RasterIntRect, PaintLayerUpdateResult*)`, `bool refreshFromCanonical()`, `glm::vec2 instanceTranslation() const`, accessors for `workspaceRect()` / `usesBoundedWorkspace()`.
- Replaces: `inflateForSourceSampling`, `workspaceRectForWriteRect`, `rebuildWorkspace`, `copyCanonicalToWorkspace`, `refreshWorkspaceFromCanonical`, `ensureWorkspaceForRect`, `flushWorkspaceDirtyRect` (170 LoC of methods + 6 fields).
- `PaintLayerRuntime` holds one `PaintWorkspaceWindow` member.
- ~250 LoC out.

**2.5 New `EngineCore/include/rendering/raster/stroke_tile_history.h` + `src/.cpp`** — class `StrokeTileHistory`
- Owns: `TiledRasterRuntime* m_canonical`, layer width/height, `std::vector<PaintStrokeTileChange> m_active`, `std::vector<PaintStrokeTileChange> m_committed`.
- Methods: `void beginStroke()`, `bool recordBefore(RasterTileCoord)`, `bool recordAfter(RasterTileCoord)`, `bool finalize()`, `std::vector<PaintStrokeTileChange> consumeCommitted()`, `void clearCommitted()`, `const std::vector<PaintStrokeTileChange>& committed() const`.
- Move `find_tile_change`, `snapshotStrokeTile`, `recordStrokeTileBefore`, `recordStrokeTileAfter`, `finalizeStrokeTileHistory`, `consumeCommittedStrokeTileChanges` into it.
- `PaintStrokeTileChange` struct stays in `paint_layer_runtime.h` (it's the public output) or moves to `stroke_tile_history.h` (cleaner).
- ~120 LoC out.

**2.6 Move `importWorkspacePixels` onto `RasterPaintTargets`**
- It's targeting `clean_source` and `work_dest` — those are `RasterPaintTargets` members. Method becomes `RasterPaintTargets::importLinearLayerPixels(const std::uint8_t* srgb, int w, int h)`.
- ~30 LoC out.

**2.7 Move 3 predicates to free functions**
- Add to `brush_engine/brush.h` (or a new `brush_traits.h`): `bool brush_uses_color_scratch(const BrushSettings&)`, `bool brush_samples_layer_color(const BrushSettings&)`, `bool brush_uses_swept_soft_mask(const BrushSettings&, bool scratch_stores_color, bool has_brush_texture)`.
- Replace 3 methods (~30 LoC out).

After Phase 2: `paint_layer_runtime.cpp` ≈ 1,900 LoC, header drops ~12 fields and ~12 method declarations.

### Phase 3 — Internal split of `update()` and dedupe `endStroke` (~250 LoC restructured, ~80 LoC duplication killed)

All within `paint_layer_runtime.cpp` as private methods. No new files. Same class so `m_*` access stays cheap.

**3.1** `void buildPendingStampInstances(bool applyFadeOutOverride);`
- Body: airbrush timed dab → first-stamp deferral/immediate stamp → Catmull-Rom segment sampling → fade-out rerender stamp emit.
- Called from both `update()` (with `applyFadeOutOverride=false` for the live path and re-used internally for fade) AND from the new fade rerender method.
- ~210 LoC carved out of `update()`.

**3.2** `RasterIntRect computeLayerDirtyRect(std::size_t wordsPerStamp, bool sweptSoftMask) const;`
- Wraps `rect_from_packed_instances(...)` with the `dirtyMin/dirtyMax` fallback.
- ~30 LoC.

**3.3** `bool renderFilterStampsSequentially(int totalInstances, std::size_t wordsPerStamp, glm::vec2 instanceTranslation, PaintLayerUpdateResult& result);`
- The per-stamp Smudge/Blur/Liquify/ColorMix loop including the preview-quality logic + canvas-sample refresh.
- ~190 LoC.

**3.4** `void renderBatchedStamps(int totalInstances, std::size_t wordsPerStamp, RasterIntRect sc_rect, bool sweptSoftMask);`
- The else branch: `renderSoftMaskSegments` or `renderBrushInstances` → `compositeToCanvas`.
- ~40 LoC.

**3.5** `bool applyEndFadeRerender(RasterIntRect& fade_dirty);`
- Extracted from `endStroke` (lines 3007-3141). Reuses `buildPendingStampInstances` logic via a shared internal helper that emits packed words for `m_strokeState.strokeStamps[i]` with fade multipliers.
- Removes ~80 LoC of duplicated stamp-packing logic between `update()`'s fade-out path and `endStroke`'s fade-out path.

After Phase 3: `update()` body is ~80 LoC of orchestration, `endStroke` is ~30 LoC, file ≈ **1,700-1,800 LoC** focused on stroke pipeline + render dispatch coordination only.

## Cross-cutting cleanup along the way

- Update `PaintLayerRuntime`'s 2 move ops to reflect the smaller member set (probably down to ~15 fields from ~25).
- Update tests in `EngineCore/tests/gl_integration_test.cpp`, `tests/gl_resource_lifecycle_test.cpp`, `tests/raster_layer_source_resolver_test.cpp` to use the new entry points where they hit the removed APIs (they mostly use `setCanonicalRuntime`/`usesBoundedWorkspace` which stay).
- `renderer_brush_input.cpp`, `paint_edit_session.cpp`, `project_runtime_payload_io.cpp`, `raster_layer_source_resolver.cpp`, `raster_layer_runtime.cpp` include `paint_layer_runtime.h` — their callers of `PaintLayerRuntime` methods stay the same since the public API is preserved. Internal helpers just move.
- The 5 `#pragma region` markers can be deleted once the file is small enough that they're no longer load-bearing.

## Build verification per phase

After each phase:
```cmd
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests"
```

The `gl_integration_test.cpp`, `gl_resource_lifecycle_test.cpp`, and `tiled_raster_runtime_test.cpp` exercise the bounded-workspace, stroke tile history, and tiled canonical paths that get extracted — they're the test signal we want green at each phase boundary.

## End state

- `paint_layer_runtime.cpp`: ~1,700-1,800 LoC, owns stroke recording + stamp orchestration + render dispatch + workspace/history/preset coordination. The `update()` method becomes readable.
- `paint_layer_runtime.h`: ~200 LoC, fewer fields and private methods.
- `BrushProgramSet`: now owns brush GPU mesh layouts alongside shaders (program ↔ vertex attribs already coupled).
- `BrushToolState` + `BrushRuntimeResources`: now own outline cache + noise map (per-brush GPU assets).
- New `paint_workspace_window.{h,cpp}`: bounded canvas projection logic.
- New `stroke_tile_history.{h,cpp}`: undo capture.
- New `paint_layer_pixel_io.{h,cpp}`: sRGB↔linear conversion + readback counter.
- New `stamp_extents.{h,cpp}`: packed-stamp inspection / extent math.
- Extended `stamp_packing.{h,cpp}`: settings layout + dispatch helpers.
- Extended `raster_tile.h`: rect geometry helpers.