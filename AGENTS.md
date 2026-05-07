# AnimationAPP Agent Guide

## Project Scope

AnimationAPP is intended to become a cross-platform motion graphics and video editing application in the style of After Effects or Alight Motion. The target experience is a slick, professional, verbose creative tool that supports deep editing workflows across desktop and mobile.

The high-level architecture is:
- Flutter owns the cross-platform retained UI, widget tree, state management, input routing, and platform shell.
- A fast native OpenGL renderer/compositor handles the viewport, timeline preview, visual effects, transforms, and heavy rendering work.
- Effects should stay on the GPU and in shaders whenever practical.
- Memory use should remain small and predictable, especially for mobile.
- Native code should expose a clear engine/core boundary that Flutter can drive from Dart code.

Do not treat the current codebase shape as the final architecture if it conflicts with this direction. Prefer changes that move the project toward the architecture above.

## Core Technologies

- UI: Flutter with Dart.
- Rendering: OpenGL 3.3 on desktop, GLES 3 on mobile.
- Flutter/OpenGL bridge: Flutter owns presentation; native rendering should be surfaced through platform texture/external view integration and explicit frame invalidation.
- Audio: miniaudio.
- In-viewport UI and tooling: ImGui and ImGuizmo for transform gizmos, scale/lattice tools, viewport overlays, and debug menus inside the viewport.
- Native support libraries: glad, glm, stb.
- Image and compression libraries: libpng and zlib.
- Serialization: nlohmann/json, using JSON for human-readable files and MessagePack for compact storage.

## LLM Docs Folder

- The repository includes an `@llms` (`llms/`) folder for LLM-centered project guidance.
- Current contents are the `shadcdn_flutter` guidance at `llms/shadcdn_flutter/llms-full.txt`.
- Treat this folder as expandable. Additional model-facing docs may be added over time and should be checked before making major UI, architecture, or workflow changes.

## Required MCP Servers and Skills

Use the available code-intelligence MCPs instead of guessing through large code areas manually:

- `clangd` local MCP: use for C++ symbol search, definitions, references, implementations, hover/type information, call hierarchy, and diagnostics.
- `dart-mcp-server`: run via `dart mcp-server` over stdio. Use it as the primary Dart/Flutter MCP for tools and resources (and roots when available).
- If the MCP client claims roots support but does not set roots correctly, run the Dart MCP server with `--force-roots-fallback`.
- Use Dart MCP tools to analyze/fix code errors, resolve symbols and docs/signatures, manage `pubspec.yaml` dependencies, run tests, format code, inspect running apps, and search pub.dev packages.
- Dart and Flutter analysis tooling: use for Dart symbol navigation, references, refactors, diagnostics, and compile/error checks.
- Flutter API and docs references: use to resolve current Flutter framework, rendering, input, platform-channel, plugin, and widget behavior questions before changing UI or integration code.
- Flutter-focused implementation guidance: prefer focused guidance for widgets, state, theming, rendering interop, platform services, and app lifecycle.
- Figma MCP: use when a request mentions Figma, design nodes, design-to-code, Code Connect, component mapping, or pushing/capturing designs in Figma.

## Flutter and Dart Guidance

- Flutter is not other UI stacks. Do not import framework-specific assumptions from elsewhere.
- Use Dart/Flutter project structure, widgets, themes, and composition patterns.
- Prefer clear unidirectional data flow and testable state orchestration.
- Keep business logic out of widget build methods; use controllers/services/view models as appropriate.
- Confirm Flutter API behavior when uncertain.
- Prefer reusable widgets and explicit separation between UI, orchestration, and native interop boundaries.

## OpenGL and Flutter Integration Rules

Flutter owns app lifecycle, input, and frame presentation. Native rendering must respect Flutter embedding and texture lifecycle:

- Render only when the native surface/context is valid and attached.
- Render to the framebuffer/target associated with the Flutter-managed texture or external surface; do not assume default framebuffer semantics.
- Do not manually perform window-level swaps that conflict with Flutter-managed presentation.
- Trigger redraws through explicit invalidation signaling from native to Flutter and Flutter to native as needed.
- Treat Flutter as the input owner. Pointer, keyboard, gesture, and platform input should flow from Flutter into the native core through explicit interfaces.

OpenGL resources must always be treated as potentially destructible. Android and iOS can destroy GL resources when the app goes out of scope, sleeps, or loses its surface/context. Implement textures, buffers, shaders, framebuffers, pipelines, and cached GPU state so they can be recreated from CPU-side descriptors, source data, or asset references.

## C++ Development Guidance

- Keep native code focused on rendering, compositing, GPU effects, audio integration, serialization support, and performance-critical primitives.
- Use RAII for ownership, but design GL object wrappers with explicit context-loss/recreate behavior.
- Separate durable engine state from transient GPU resources.
- Keep shader/effect descriptions serializable and reconstructible.
- Avoid pushing UI policy into C++. Flutter should own application UI, input routing, and platform surface behavior.
- Use `clangd` MCP for navigation, references, type checks, and diagnostics before broad C++ changes.
- Prefer small, well-bounded native APIs that are easy for Dart-side services to call and test.

## Dart/Flutter Development Guidance

- Keep Dart responsible for Flutter UI, app state orchestration, commands/actions, platform integration, and managed/native boundary wiring.
- Use analyzer/tests for Dart navigation, refactors, diagnostics, and compile/error analysis.
- Keep state holders testable and UI-framework-light where possible.
- Keep native interop isolated behind clear service abstractions and platform-channel boundaries.
- Use async patterns carefully so rendering and UI input stay responsive.
- Do not block the UI thread with native work, asset loading, serialization, or effect compilation.

## Product Direction

The finished application should feel like a serious creative editor rather than a demo shell. Prioritize dense but legible professional UI, deep inspection and editing controls, fast viewport feedback, GPU-first effects, reliable timeline preview, and cross-platform behavior from the beginning.

