# Feature Implementation Master Plan

This plan starts after the native streamline refactor finished. It assumes the current 144-test native baseline from `docs/native_core_streamline_progress.md` and the ownership boundaries in `AGENTS.md`, `docs/native_core.md`, `docs/flutter_guidance.md`, and `docs/cpp_flutter_bridge.md`.

Goal: turn the refactored foundations into the first actually usable editor feature set without adding fake architecture. The plan is deliberately split into one master tracker plus direct subplans. Subplans may contain phases, but they must not spawn their own subplans.

## Product Target

Build the first serious working editor loop:

1. User starts app, creates or opens a project with real composition settings.
2. Timeline shows actual project layers and frame range, not placeholder tracks.
3. User can create paint layers and raster image-sequence layers.
4. Paint layer pixels render through the composition stack and onion skin works from timeline frame exposures.
5. Imported image sequences appear in the media panel and as raster source layers.
6. A real GPU Gaussian Blur effect can be added, edited, toggled, saved, rendered, cached, and later keyframed.
7. Brush tip preview renders in-engine and reflects brush tip image/shape/size.
8. Eraser, color picker, and paint bucket are functional tools, not toolbar placeholders.
9. Keyframes can animate layer transform/opacity and effect parameters.
10. Preview caching is tiered enough from day one that media playback, paint payloads, effects, and final composition do not fight one cache bucket.

## Current Findings

- Native project data exists: `ProjectSettings`, `ProjectDocument`, `Composition`, `Layer`, `RasterLayer`, onion skin settings, layer revisions, property-address scaffolding, and payload-keyed project IO.
- Native engine has `engine_create_project`, `engine_save_project`, `engine_load_project`, and `engine_import_image`, but Flutter `EngineService` only exposes init/resize/save/load/pointer/brush commands. Windows plugin handles save/load but not create-project or import-image method calls.
- App startup currently initializes the engine from `ViewportPanel` layout. There is no startup project dialog, no project settings window, and no Dart model for active project settings.
- Timeline UI is placeholder tracks (`[WhiteSolid]`, `[BlackSolid]`) and only local blend-mode state. Native has real active frame, frame ranges, exposures, and paint payload resolution.
- Right media and FX panels are scaffolds. Right properties panel has rich brush controls, blur/smudge tool panels, and tool switching, but no layer/effect properties flow.
- Native composition renders only `LayerKind::Raster` through paint payload runtimes. Forward enum values for image/video/text/shape/adjustment/audio exist, but image sequence/raster source rendering is not implemented.
- Existing image import loads a PNG into the active editable paint payload. That is useful for early paint workflows but must not become the model for read-only raster/media layers.
- `EffectPass` only supports `kColorMultiply` with four float params. `CompositionRenderer` has an effect-chain executor and ping-pong targets, so Gaussian Blur should extend that direct path before introducing a generic render graph.
- `FrameCache` stores only composition-preview targets. Tier names exist, but storage/invalidation is not yet tier-aware.
- Onion skin pass is real and composition traversal collects previous/next paint payloads. Missing pieces are UI controls, timeline exposure creation/editing, and layer/frame commands.
- Toolbar already lists Eraser, Color Picker, and Paint Bucket, but viewport input only forwards brush/smudge/blur tools to native.
- Brush CPU/GPU tip split exists after streamline phase 06. ImGui/ImGuizmo are vendored and allowed for native in-viewport tooling, but production panels remain Flutter.

## Implementation Tracks

Do tracks in this order unless a subplan proves a narrow dependency can move earlier.

1. [Project Startup And Settings](feature_implementation_subplans/01_project_startup_and_settings.md)
2. [Timeline Layers And Onion Skin](feature_implementation_subplans/02_timeline_layers_and_onion_skin.md)
3. [Raster Image Sequence And Media Panel](feature_implementation_subplans/03_raster_image_sequence_and_media_panel.md)
4. [Gaussian Blur Effect Stack And FX UI](feature_implementation_subplans/04_gaussian_blur_effect_stack_and_fx_ui.md)
5. [Tiered Frame Cache](feature_implementation_subplans/05_tiered_frame_cache.md)
6. [Brush Tip Preview And Tip Cache](feature_implementation_subplans/06_brush_tip_preview_and_tip_cache.md)
7. [Simple Tools: Eraser, Color Picker, Paint Bucket](feature_implementation_subplans/07_simple_tools.md)
8. [Keyframe Editor](feature_implementation_subplans/08_keyframe_editor.md)

## Progress Tracker

Status values:

- `Not started`: no implementation work has landed for this feature track.
- `In progress`: at least one phase has landed, but the subplan exit criteria are not complete.
- `Blocked`: work needs a prior handoff or unresolved technical decision.
- `Complete`: subplan exit criteria and validation gate are recorded.

| Track | Status | Depends On | Must Hand Off |
|---|---|---|---|
| 01 Project Startup And Settings | Complete | Current engine init/save/load path | Active project state, composition settings, frame range via duration, file path, create/load/update settings sync, and document-vs-viewport resize contract |
| 02 Timeline Layers And Onion Skin | Not started | Track 01 active project state | Timeline summary, selected layer id, active frame, exposure model, layer revision rules |
| 03 Raster Image Sequence And Media Panel | Not started | Track 02 selected real layers | Media asset identity, raster source layer metadata, media summary, source revision rules |
| 04 Gaussian Blur Effect Stack And FX UI | Not started | Track 02 selected real layers | Stable effect identity decision, effect param summary, effect revision/property-address rules |
| 05 Tiered Frame Cache | Not started | Tracks 02-04 revision sources | Cache key contract, tier ownership, invalidation matrix, cache diagnostics |
| 06 Brush Tip Preview And Tip Cache | Not started | Track 01 engine/project lifecycle | Brush preview request/result contract, preview cache key, throttling behavior |
| 07 Simple Tools | Not started | Track 02 active paint layer selection | Tool input routing, paint payload mutation rules, color sample semantics, fill settings |
| 08 Keyframe Editor | Not started | Tracks 02 and 04; Track 05 cache key hooks | Property animation storage, evaluation order, keyframe summary, cache/revision behavior |

Every phase completion should update this table, not only the subplan. If a phase intentionally ships before a listed dependency, note the reduced dependency in the track's subplan before implementation.

## Hard Boundaries

- No duplicated schema structs. Project, layer, effect, media, cache, and keyframe state should live on runtime/durable structs that actually own the behavior.
- No DTO/envelope layers. Bridge structs are allowed only when the payload needs ABI/versioning or many fields.
- No manager/factory/wrapper class whose only job is forwarding. If an owner is introduced, its invariant must be written in the subplan and in implementation notes.
- No heap allocation in native serialization hot paths. Project save/load can use existing vectors and zpp/archive flows, but do not mirror runtime structs into serialization-only copies.
- No full render graph yet. Direct typed calls stay preferred: source resolve, effect pass, composite pass, cache target, present.
- Flutter widgets do not call method channels directly. Add explicit methods to `EngineService`, parse in `windows/runner/engine_plugin.cpp`, call explicit C ABI functions.
- ImGui/ImGuizmo can render native in-viewport overlays/previews. Do not build production editor panels in ImGui.
- Imported media is read-only source content. Paint layers remain editable payloads.

## Phase Strategy

Each subplan starts with a thin vertical slice, then grows behavior. Do not build complete UI before native command paths exist, and do not add native commands that no UI/test can exercise.

Recommended phase cadence:

1. Native/Dart contract and tests.
2. Minimal UI command path.
3. Rendering/composition behavior.
4. Save/load and cache invalidation.
5. Focused rebuild/performance tests.

## Subplan Detail Standard

For this feature set, each phase should be explicit enough that the next agent can implement it without inventing a second connection path. Before coding a phase, add or confirm:

- Owner: which layer owns the state or resource: Flutter, Windows host glue, EngineCore CPU document, EngineCore renderer/GL, or app cache.
- Commands: exact `EngineService` method, method-channel method, and C ABI function when a bridge command is required.
- Summaries: exact Dart-visible summary fields needed by UI. Summaries are UI/bridge views, not duplicated native schemas.
- Revisions: which native revision changes and which cache tiers must invalidate.
- Rebuild target: the smallest widget/provider region expected to rebuild for committed and draft state.
- Tests: lowest useful native, bridge, Flutter, WGL, or integration test.

Do not add one-line helper functions or wrapper classes just to satisfy this checklist. The checklist is for ownership and connection clarity.

## Cross-Track Dependencies

- Project startup must land before meaningful timeline/media/effect editing because UI needs active composition settings and document lifecycle.
- Timeline layer creation should land before image-sequence import and effects, so imported media/effect stack attaches to a selected real layer.
- Gaussian Blur can start after layer selection exists; keyframing effect params requires the effect property-address route from that work.
- Tiered frame cache planning should begin before image sequence playback becomes expensive, but implementation can land after raster source layers exist.
- Brush tip preview can land independently after project startup, as long as it reads active brush settings and renders only a preview target.
- Keyframe editor should be last because it depends on property identity, active frame, timeline selection, and effect parameters.

## Cross-Track Handoff Contracts

- Project state handoff: Track 01 owns active project readiness, file path, composition dimensions, fps, duration frames, background color, and the distinction between viewport output resize and document canvas resize. Tracks 02-08 must consume that state instead of assuming hidden defaults.
- Timeline handoff: Track 02 owns active frame, selected layer id, layer order, layer visibility/lock/opacity/range, and paint exposure identity. Tracks 03, 04, 07, and 08 must use selected real layers from this summary.
- Media handoff: Track 03 owns media asset ids, source frame mapping, missing/offline state, and media source revisions. Track 05 must include those revisions in source cache keys.
- Effect handoff: Track 04 must decide stable effect ids before properties UI becomes durable. Track 08 must not keyframe effect stack index alone if reorder/remove can change identity.
- Cache handoff: Track 05 owns the final cache key/invalidation matrix. Earlier tracks may bump revisions and add provisional key fields, but should avoid building parallel cache policy.
- Brush preview handoff: Track 06 owns preview cache keys and request throttling only for brush preview output. It must not become a generic thumbnail/media preview service.
- Tool handoff: Track 07 mutates active paint payloads only. It must reject or no-op against read-only raster/media layers with visible UI feedback.
- Keyframe handoff: Track 08 owns animation evaluation after static layer/effect properties are loaded and before render/cache key evaluation for the active frame.

## Master Exit Criteria

- App startup forces a user-visible project choice: create new or open existing. Default hidden project creation remains only for tests/headless fallback.
- File menu has project settings entry that edits the current project/composition settings through the real engine document.
- Timeline tracks mirror native layers, can add Paint Layer and Raster Layer, can select layers, scrub frames, and edit basic exposure/visibility/lock/rename state.
- Paint layer runtime is used through timeline layer selection and onion skin is driven by frame exposures.
- Image sequence import creates media assets plus a read-only raster source layer, visible in Media panel and composition render.
- Gaussian Blur is a two-pass GPU effect in the layer effect stack, with FX tab library entry and properties UI.
- Frame cache has explicit layer source, post-effect layer, composition preview, and disk-backed tiers with honest invalidation rules.
- Brush tip preview is generated in native GL and displayed in Flutter without recomputing every frame.
- Eraser, color picker, and paint bucket work against active paint payloads with correct revisions/cache invalidation.
- Keyframe editor can create, move, delete, and scrub keyframes for layer transform/opacity and Gaussian Blur parameters.
- Native test gate and Flutter targeted tests pass for each completed phase.

## Validation Gate

Native feature phases that touch EngineCore:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"
```

Flutter feature phases:

```bash
dart run build_runner build --delete-conflicting-outputs
flutter analyze
flutter test -r compact
```

Integrated Windows behavior:

```bash
flutter build windows --debug
```

Run narrower tests during inner loops, but every subplan completion should state which gate passed and which gate was skipped.
