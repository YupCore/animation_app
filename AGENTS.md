# AnimationAPP Agent Guide

AnimationAPP is a cross-platform motion graphics, drawing, and video compositing editor. It should evolve like a serious creative tool: dense Flutter editor UI, fast native rendering, strong drawing workflows, clean timeline/layer fundamentals, and code that future agents can extend without chaos.

## Cleanup Refactor Bias

When the task is explicitly a cleanup, contract simplification, legacy removal, format unification, color-space unification, transform refactor, or "remove redundant X" refactor, do not preserve the old shape by default.

Default cleanup behavior in this repo:

- Delete obsolete code instead of moving it under a new wrapper.
- Remove compatibility shims unless the user explicitly asks to preserve them.
- Collapse duplicated paths to one canonical path, even if that breaks old internal call sites that can be updated in the same change.
- Prefer changing tests to the new intended contract over preserving accidental legacy behavior just because tests currently assert it.
- Treat "make it compile and keep old behavior" as the wrong goal for cleanup refactors.
- If an old helper, bridge method, payload field, CPU conversion step, row-flip path, color conversion, or transform abstraction only exists to preserve a superseded contract, cut it out.

During cleanup refactors, do not add:

- New wrappers around legacy behavior.
- Temporary-looking "compat" helpers that have no explicit removal step in the same change.
- Parallel old/new code paths unless the user explicitly asked for staged migration.
- "Backwards compatible for external callers" preservation when the callers are all inside this repo and can be updated now.

Required mindset for cleanup work:

- First identify the intended final contract.
- Then identify every place still shaped around the old contract.
- Then remove the old contract from root ownership boundaries: native model, bridge payloads, Flutter state, tests, and helper APIs.
- If a helper becomes trivial, duplicated, or policy-confused after the cleanup, inline or delete it.

AnimationAPP is early-stage. For cleanup refactors, bias strongly toward a clean slate over compatibility unless the user says otherwise.

## Skill Use Requirement

Before planning large refactors or architecture work, inspect the skills available in the current agent environment and use the relevant ones. For this repo, Flutter/Riverpod work should use Flutter and Riverpod guidance; native rendering work should use C++/OpenGL guidance; design-heavy UI work should use frontend/design guidance when available.

## Current Project State

The project structure changes quickly. Do not rely on stale static structure text in this guide.

Since the project is moving fast, the latest rebuilt structure index is available at `docs/index.md`. Treat that generated index as the current project shape for planning and implementation work.

To refresh it manually after repository changes, run:

```bash
python tools/rebuild_project_structure.py
```

## Current Wired Slice

The current app is a Flutter editor shell backed by the Windows native texture path. The active Flutter feature areas are editor shell, toolbar, viewport, timeline, and right panel. Shared engine code lives under `lib/shared/engine` and includes `EngineService`, `EngineCompositionSettings`, binary payload helpers, pointer input encoding, and brush settings bridge code.

Thumbnail behavior is intentionally narrow now. The media tab keeps native thumbnails only for paint-layer cel raster payloads. Composition items no longer render live preview thumbnails; they use static icons in Flutter. Raster thumbnail refresh is driven from Flutter by real native presentation events with `contentRendered == true`, not by a host-side thumbnail dirty scheduler.

The editor shell also has a routed hotkey system under `lib/features/editor_shell`: `editor_hotkey_controller.dart`, `hotkey_preferences_store.dart`, and `hotkey_models.dart`. It supports editor-wide commands, active-window-scoped commands, text-input guards, and user overrides in `keybindings.ini`. When adding new editor actions, wire keyboard access through this system instead of local ad hoc `RawKeyboard`/`KeyboardListener` handlers.

Composition creation and editing use the shared `CompositionSettingsForm`, not separate project settings UI. New Project, New Composition, and File -> Composition Settings all edit composition format data. Basic FPS is the friendly field; Advanced exposes exact `fpsNumerator` / `fpsDenominator`. Keep these fields synchronized and preserve transparent `(0,0,0,0)` as the default background for newly created compositions.

The timeline has an AE-style split UI with the layer-name table on the left, track area on the right, a top zoom navigator/ruler, and a footer scrollbar plus mountain scale control. Zoom and scroll math lives in `lib/features/timeline/domain/timeline_zoom_geometry.dart`; do not duplicate it inside widgets. Ctrl+wheel zoom is cursor-anchored and consumes pointer signals through Flutter's `PointerSignalResolver` so nested scroll views do not fight the zoom.

The active native model is no longer just a loose canvas. `EngineCore` has `ProjectDocument`, `Composition`, `Layer`, raster payload/runtime tables, effect stacks, onion skin settings, `CompositionRenderer`, `FrameCache`, `PaintEditSession`, GL pass helpers, and project/runtime payload IO. Width, height, fps, duration, and background live only on compositions; a project is just a container with default/active composition IDs.

The current bridge operations include project creation, composition settings, save/load, viewport resize, `setPreviewPlaybackActive`, raster-payload thumbnail requests, presentation events, binary brush settings/preset commands, and binary `pointerBatch` input. Older wording that mentions a direct `setBrushColor` channel method, project-level format settings, `setPreviewFrame`, `getPresentationStatus`, a `pointer` method, generic thumbnail source kinds, or composition thumbnail refresh queues is stale.

Editor app data should stay under the app support area, not scattered through user folders. Current Windows paths use `%APPDATA%\AnimationAPP\` for `keybindings.ini`, native brush presets, and native brush asset cache (`brushes/`, `brush_cache/`).

## Required Reading Before Large Changes

Read the relevant docs before significant changes:

- Flutter/UI architecture: `docs/flutter_guidance.md`
- Native engine internals: `docs/native_core.md`
- Flutter/native bridge: `docs/cpp_flutter_bridge.md`
- Shadcn Flutter reference: `llms/shadcdn_flutter/llms-full.txt` when touching shadcn-heavy UI

If a change touches both Flutter and C++, read Flutter, bridge, and native guidance first.

## Simplicity Philosophy

AnimationAPP should not accumulate AI-generated ceremony. Build the smallest clear implementation that satisfies the current task, then add safety checks only where the code has a real failure mode.

Prefer:

- One direct function over a tiny framework.
- Plain data and explicit calls over generic command buses.
- Local widget state for local UI behavior.
- A focused helper over a configurable god-helper.
- Deleting fake abstraction before adding real abstraction.
- A boring testable boundary over speculative architecture.

Avoid:

- Repositories, services, coordinators, managers, registries, or factories that only forward calls.
- "Future-proof" layers for features that do not exist yet.
- Giant reusable components with unrelated options.
- Catch-all error handling that hides failures.
- Duplicating the same state in multiple providers/classes because names differ.
- Monolith files where UI, parsing, bridge calls, and state changes are fused together.

Before adding a new abstraction, answer:

- What duplication or complexity does this remove right now?
- What concrete boundary does it protect: UI state, native bridge, disk persistence, platform glue, or hot-path performance?
- Can the same behavior be written as one small function instead?
- Will another agent understand and safely modify this in one pass?

If the answer is weak, do not add the abstraction.

## Flutter Rebuild Discipline

The editor UI must not repaint or rebuild whole chrome regions because one control hovered, dragged, focused, or committed a tiny value. Treat broad rebuild churn as a correctness bug, not a harmless Flutter detail.

Do:

- Keep hover, focus, popover-open state, slider drag drafts, color picker drag previews, and text-field drafts local to the widget that owns the interaction.
- Commit shared Riverpod state only when the editor state actually changes, such as mouse-up, submit, tool select, preset load, or an explicit command.
- Put `ref.watch(...select(...))` in the smallest widget that renders the selected field.
- Split panel roots from reactive leaves. A panel shell should not watch a whole controller just to pass values into every child.
- Use `ref.read(...)` for callbacks and commands.
- Add rebuild regression tests with `debugPrintRebuildDirtyWidgets` when fixing performance-sensitive editor chrome.

Avoid:

- Writing to global providers on every pointer-move, hover, drag tick, or temporary text edit.
- Passing a parent `WidgetRef` through descriptor/context/helper objects, because that makes child `watch` calls rebuild the parent panel.
- Watching entire state objects in root widgets when only one row, swatch, tab label, or indicator needs a field.
- Duplicating the same state into another provider just to dodge rebuilds.
- Treating `RepaintBoundary` as a rebuild fix. It can isolate paint; it does not stop dirty widgets caused by bad state ownership.

Before changing toolbar, properties, timeline, viewport chrome, dock tabs, or inspector-style panels, ask: "Which exact widget should rebuild for this state change?" If the answer is "the whole editor" or "the whole properties panel", the design is wrong.

## Windows MSVC Environment

Native Windows builds require the Visual Studio toolchain environment. In an interactive terminal, open it with:

```cmd
%comspec% /k "D:\VS2026\VC\Auxiliary\Build\vcvars64.bat"
```

For one-shot agent commands, do not use `/k` because it leaves the shell open. Use `cmd /c` plus `call`:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
```

CMake presets for the native engine live in `EngineCore/CMakePresets.json`, not the repository root. Commands such as `cmake --build --preset x64-debug` must run with working directory `EngineCore`, or they will fail with `File not found: .../CMakePresets.json`. From the repository root, either use explicit build paths as above or use:

```cmd
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests"
```

After activation, verify the MSVC tools are visible before diagnosing build failures:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && where cl && where lib && where link"
```

If CMake was configured before the MSVC environment was active, the cache can keep wrong tools from another environment, such as MSYS `ar.exe`, and static library links will fail with `invalid option -- /`. Reconfigure from a fresh cache before building:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
```

## Ownership Boundaries

Flutter owns:

- App shell and window layout.
- Editor panels, toolbar, media panel, timeline, viewport chrome, tabs, menus, dialogs, and inspector-style UI.
- Static composition icon rendering and visible raster-cel thumbnail refresh policy in the media panel.
- High-level editor state and commands.
- Input capture, hotkey routing, active-editor-window policy, and normalization before native dispatch.
- File picker UX and platform shell workflows.
- Native texture hosting and viewport layout.

C++ owns:

- Rendering and compositing.
- Brush engine internals and canvas render targets.
- GPU resources, effects, shaders, and preview/cache rendering.
- Performance-critical image/video/audio primitives.
- Native asset decoding/loading used by rendering.
- Engine-side save/load implementation behind explicit API calls.
- GL context resource lifecycle and context-loss recovery.

The Flutter/native boundary must stay small, explicit, and stable. Current production flow is:

```text
Flutter widgets
  -> Riverpod controllers/services
  -> lib/shared/engine EngineService
  -> MethodChannel: engine/lifecycle, engine/input
  -> EventChannel: engine/presentation_events
  -> windows/runner/engine_plugin.*
  -> EngineCore engine_api.h C ABI
  -> EngineInstance / Renderer / ProjectDocument / CompositionRenderer / brush systems
  -> engine_pump_presentation
  -> offscreen FBO + one-frame-behind PBO readback
  -> PixelBufferTexture
  -> Flutter Texture widget
```

Do not let random Flutter widgets call platform channels or native bindings directly. Do not let native code own Flutter editor UI policy.

## Generated And Build Files

Do not hand-edit:

- Dart `*.g.dart` files.
- Generated font/image/resource files.
- Flutter generated plugin files.
- Vendor dependency files.
- Build output under `build/`, `.dart_tool/`, `EngineCore/out/`, or generated platform build folders.

Regenerate instead.

## Early Development Compatibility Policy

AnimationAPP has no production userbase yet. Do not spend time building large legacy importers, format migration layers, or compatibility shims unless the user explicitly asks for them.

Treat project formats, generated code, and bridge payloads as actively evolving development contracts. Prefer regenerating data, deleting obsolete formats, and moving schemas toward the intended architecture over preserving old shapes for their own sake.

When changing formats, keep them versionable and expandable, but do not duplicate structures or copy data between nearly identical models just because names differ. Add separation only where it protects a real boundary such as Flutter UI state, native engine runtime state, disk persistence, platform glue, or hot-path performance.

## Architecture Change Policy

Before large architectural changes, identify:

- Which layer owns the responsibility.
- Which existing files/patterns already solve part of the problem.
- Whether the change affects Flutter, native engine, Windows host glue, or the bridge.
- How the change can be tested.
- What migration path avoids rewriting unrelated systems.

Prefer incremental migration. Keep current working integration intact while improving boundaries.

After each implementation phase, run a simplification check:

- Did total code get smaller or more local? If not, justify why.
- Did any new layer only pass data through? If yes, inline it.
- Did any widget/controller/service gain unrelated responsibilities? If yes, split before moving on.
- Did error handling become more honest, or did it just add silent fallbacks?
- Did tests cover the behavior that changed, not just that a widget still renders?
- Did the change preserve Flutter/native ownership boundaries?

## Product Direction

Prioritize:

- Fast viewport feedback.
- Dense but readable editor UI.
- Strong drawing workflow.
- Timeline/layer/keyframe fundamentals.
- Clean selection and transform workflows.
- GPU-first effects.
- Reliable preview/export pipeline.
- Cross-platform behavior, while recognizing Windows is the currently wired host path.
- Code that future agents can extend without inventing a second architecture.
