# AnimationAPP Agent Guide

AnimationAPP is a cross-platform motion graphics, drawing, and video compositing editor. It should evolve like a serious creative tool: dense Flutter editor UI, fast native rendering, strong drawing workflows, clean timeline/layer fundamentals, and code that future agents can extend without chaos.

## Skill Use Requirement

Before planning large refactors or architecture work, inspect the skills available in the current agent environment and use the relevant ones. For this repo, Flutter/Riverpod work should use Flutter and Riverpod guidance; native rendering work should use C++/OpenGL guidance; design-heavy UI work should use frontend/design guidance when available.

## Current Project State

The project structure changes quickly. Do not rely on stale static structure text in this guide.

Since the project is moving fast, the latest rebuilt structure index is available at `docs/index.md`. Treat that generated index as the current project shape for planning and implementation work.

To refresh it manually after repository changes, run:

```bash
python tools/rebuild_project_structure.py
```

## Required Reading Before Large Changes

Read the relevant docs before significant changes:

- Flutter/UI architecture: `docs/flutter_guidance.md`
- Native engine and Flutter bridge: `docs/cpp_opengl_flutter_bridge.md`
- Shadcn Flutter reference: `llms/shadcdn_flutter/llms-full.txt` when touching shadcn-heavy UI

If a change touches both Flutter and C++, read both Flutter and native guidance first.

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

Treat project formats, protobuf schemas, generated code, and bridge payloads as actively evolving development contracts. Prefer regenerating data, deleting obsolete formats, and moving schemas toward the intended architecture over preserving old shapes for their own sake.

When changing formats, keep them versionable and expandable, but do not duplicate structures or copy data between nearly identical models just because names differ. Add separation only where it protects a real boundary such as Flutter UI state, native engine runtime state, disk persistence, platform glue, or hot-path performance.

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
