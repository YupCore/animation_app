# AnimationAPP Agent Guide

AnimationAPP is a cross-platform motion graphics, drawing, and video compositing editor. It should evolve like a serious creative tool: dense Flutter editor UI, fast native rendering, strong drawing workflows, clean timeline/layer fundamentals, and code that future agents can extend without chaos.

## Skill Use Requirement

Before planning large refactors or architecture work, inspect the skills available in the current agent environment and use the relevant ones. For this repo, Flutter/Riverpod work should use Flutter and Riverpod guidance; native rendering work should use C++/OpenGL guidance; design-heavy UI work should use frontend/design guidance when available.

## Current Project State

The current app is an integrated Flutter shell plus native C++ engine.

- Flutter app shell in `lib/`
  - Entry is `lib/main.dart` with `ProviderScope`.
  - App root is `lib/app.dart` with `ShadcnApp`, `shadcn_flutter`, and shared theme setup.
  - Feature folders currently include `editor_shell`, `toolbar`, `viewport`, `media`, and `timeline`.
  - Riverpod 3 codegen is used through `flutter_riverpod`, `riverpod_annotation`, `riverpod_generator`, and `riverpod_lint`.
  - Shared editor UI/theme primitives live under `lib/shared/ui` and `lib/shared/theme`.
  - Native engine access currently lives under `lib/shared/engine`, using Flutter `MethodChannel`s and an engine texture provider.

- Flutter Windows native host in `windows/`
  - `windows/CMakeLists.txt` builds `EngineCore` as an `ExternalProject`.
  - `windows/runner/engine_plugin.*` registers `engine/lifecycle` and `engine/input` method channels.
  - The Windows plugin owns a hidden WGL context, a render thread, and a Flutter `PixelBufferTexture`.
  - Flutter displays the native frame with `Texture(textureId: ...)` in the viewport.

- Native engine in `EngineCore/`
  - CMake C++17 shared library target named `AnimationAPP`.
  - Public C ABI is `EngineCore/include/engine_api.h`; implementation is `EngineCore/src/engine_api.cpp`.
  - Current modules include assets, brush engine, canvas, renderer, GL wrappers, IO, platform logging/time, and utilities.
  - Renderer currently renders to an offscreen FBO, reads pixels through `engine_render_frame`, and feeds Flutter through the Windows pixel-buffer texture path.
  - Brush/canvas rendering, brush presets/resources, asset loading, and GL resource/context-loss work are valuable engine code.
  - Tests live under `EngineCore/tests` and include core tests plus Windows WGL GL integration tests.

## Required Reading Before Large Changes

Read the relevant docs before significant changes:

- Flutter/UI architecture: `docs/flutter_guidance.md`
- Native engine and Flutter bridge: `docs/cpp_opengl_flutter_bridge.md`
- Quality gates: `docs/quality_gates.md`
- Shadcn Flutter reference: `llms/shadcdn_flutter/llms-full.txt` when touching shadcn-heavy UI

If a change touches both Flutter and C++, read both Flutter and native guidance first.

## Ownership Boundaries

Flutter owns:

- App shell and window layout.
- Editor panels, toolbar, media panel, timeline, viewport chrome, tabs, menus, dialogs, and inspector-style UI.
- High-level editor state and commands.
- Input capture and normalization before native dispatch.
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
  -> windows/runner/engine_plugin.*
  -> EngineCore engine_api.h C ABI
  -> C++ renderer/canvas/brush systems
  -> PixelBufferTexture
  -> Flutter Texture widget
```

Do not let random Flutter widgets call platform channels or native bindings directly. Do not let native code own Flutter editor UI policy.

## Flutter Rules

- Keep widgets small, declarative, and styled through shared theme tokens.
- Use Riverpod intentionally for shared/editor-significant state.
- Prefer `ConsumerWidget`/`ConsumerStatefulWidget` with `.select(...)` for narrow rebuilds.
- Use local widget state for hover/focus/popover/draft-only UI state.
- Keep business logic out of `build()` methods.
- Keep feature code under `lib/features/<feature>/`.
- Use `domain`, `application`, `data`, and `presentation` only when each layer has a real job.
- For pure UI-shell state, prefer `domain + application + presentation`.
- Add `data/repository` only for a real external boundary: native bridge, disk persistence, network, cache, background work, or nontrivial policy that benefits from isolated tests.
- Do not hand-edit generated `*.g.dart` files.
- Do not introduce another state management library.

## Native Rules

- Use modern C++17.
- Prefer RAII, explicit ownership, move-only GPU wrappers, and clear lifecycle paths.
- Keep C ABI types plain and stable; no STL or exceptions across the ABI.
- Keep engine/core logic separate from platform/window glue.
- Keep Windows plugin code in `windows/runner` as Flutter host glue, not engine logic.
- Keep renderer, canvas, brush, assets, GL resources, and interop responsibilities separate.
- Treat GL context loss as real from the start.
- Do not expose raw OpenGL handles or internal C++ object pointers to Dart.
- Do not bind brush/canvas/rendering code to Flutter, Windows, WGL, ImGui, or any single platform adapter unless that file is specifically adapter glue.
- Do not modify `EngineCore/vendor/` unless explicitly requested.

## ImGui Policy

Flutter owns production editor UI.

Current ImGui usage is native-side rendering plumbing for a full-viewport canvas blit and future in-viewport overlays/gizmos. Keep it scoped to:

- Canvas blit or temporary render tooling.
- Debug overlays.
- Transform gizmos, bounds overlays, brush cursor overlays, or similar in-viewport aids.
- Native-only diagnostic UI if a standalone harness is reintroduced later.

Do not build toolbar, timeline, media, inspector, project, export, or settings panels in ImGui when Flutter owns them.

## Validation

For Dart/Flutter:

```bash
flutter analyze
dart run build_runner build --delete-conflicting-outputs
flutter test -r compact
```

For native engine on Windows, prefer the existing presets:

```bash
cmake --preset x64-debug-tests -S EngineCore
cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests
cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests
ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure
```

For integrated Windows app changes:

```bash
flutter build windows --debug
```

If tools cannot be run, say exactly what was not run.

## Generated And Build Files

Do not hand-edit:

- Dart `*.g.dart` files.
- Generated font/image/resource files.
- Flutter generated plugin files.
- Vendor dependency files.
- Build output under `build/`, `.dart_tool/`, `EngineCore/out/`, or generated platform build folders.

Regenerate instead.

## Architecture Change Policy

Before large architectural changes, identify:

- Which layer owns the responsibility.
- Which existing files/patterns already solve part of the problem.
- Whether the change affects Flutter, native engine, Windows host glue, or the bridge.
- How the change can be tested.
- What migration path avoids rewriting unrelated systems.

Prefer incremental migration. Keep current working integration intact while improving boundaries.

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
