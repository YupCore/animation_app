# C++ / OpenGL / Flutter Bridge Guidance for AnimationAPP Agents

AnimationAPP's native side is the high-performance engine core. It handles rendering, compositing, brush/canvas internals, GPU resources, native asset loading, and other performance-critical systems.

The current native side is already integrated with the Flutter Windows host through a shared library, C ABI, method channels, a hidden WGL context, a render thread, and a Flutter pixel-buffer texture.

Current facts:

- `EngineCore` builds a C++17 shared library target named `AnimationAPP`.
- `EngineCore/include/engine_api.h` exposes the C ABI used by the Flutter host.
- `EngineCore/src/engine_api.cpp` owns the opaque `EngineHandle`, queues commands, drains them on render, and calls `Renderer`.
- `Renderer` renders to an offscreen FBO and exposes `readPixels`.
- `engine_render_frame` renders when dirty/active and copies pixels into a caller-provided buffer.
- `windows/runner/engine_plugin.*` creates a hidden WGL context, starts the render thread, registers a Flutter `PixelBufferTexture`, and forwards method-channel commands to the C ABI.
- `EngineCore/tests` has core tests and Windows GL integration tests.
- ImGui is still vendored, built, and will be used by `Renderer` for future overlays/gizmos. It is not the production editor UI.

Treat existing brush/canvas, GL wrappers, asset loading, compression, and context-loss work as valuable. Refactor toward clearer architecture instead of throwing it away.

## Minimum Useful Engine Rule

Native and bridge code must stay simple until real pressure proves otherwise. Do not respond to a small command by inventing a large engine framework.

Prefer:

- One typed C ABI function or command over a generic untyped command blob.
- One small owner class over a manager hierarchy.
- Plain structs with explicit lifetimes over clever shared ownership.
- A focused helper for repeated GL setup over a universal render framework.
- CPU-side pure functions for logic that can be tested without GL.

Avoid:

- Expanding `Renderer` because it is nearby.
- Adding host/plugin responsibilities to `EngineCore`.
- Adding engine responsibilities to `windows/runner`.
- Adding abstract interfaces with one implementation and no test seam.
- Adding global mutable state to dodge ownership decisions.
- Hiding errors behind catch-all success/fallback paths.

Before adding a native abstraction, answer:

1. What current duplication or complexity does it remove?
2. Which owner destroys it, recreates it, and tests it?
3. Does it keep the Flutter/native boundary smaller?
4. Can this be a smaller function or plain struct?

If these answers are weak, keep the code direct.

## Current Bridge Flow

```text
Flutter ViewportPanel / EngineService
  -> MethodChannel("engine/lifecycle")
  -> MethodChannel("engine/input")
  -> windows/runner/engine_plugin.*
  -> EngineCore engine_api.h C ABI
  -> EngineCore Renderer / Canvas / BrushEngine
  -> offscreen FBO
  -> engine_render_frame readback
  -> Windows PixelBufferTexture
  -> Flutter Texture widget
```

This is the production path today. Improve it incrementally without breaking the current Windows texture/readback bridge.

## Viewport Resize Contract (Critical)

`engine_resize(width, height)` is a viewport/output resize call, not a document/canvas resize call.

Rules:

- Resize of Flutter dock panel or app window must only change renderer viewport and presentation buffers.
- Do not call `Canvas::resize` from viewport resize handlers (`engine_resize`, `Renderer::setViewport`, or Windows plugin resize path).
- Canvas/document raster size is independent from viewport size and must remain stable across viewport resizes.
- Current default canvas size for early builds is `1920x1080` unless an explicit composition/document resize command is added.
- Repeated viewport resize must never re-sample committed stroke pixels into the document raster.
- During Windows pixel-buffer resize, keep previous presentation frame valid until a new resized frame is rendered; do not transiently return `nullptr` to Flutter texture callback solely due to resize.

Rules:

- No C++ exceptions across the C ABI.
- No STL types across the C ABI.
- No C++ object ownership transferred implicitly.
- Validate handles and pointer inputs.
- Keep structs plain, versionable, and easy to map from Dart/platform code.
- Keep memory ownership explicit.
- Do not expose raw GL handles to Dart unless a platform texture API specifically requires it.
- Do not add catch-all bridge commands when one explicit command is enough.
- Do not update Dart-visible state as successful until the native call actually succeeds.
- Keep bridge payloads versionable and typed. If a map/binary payload is necessary, centralize keys and validation.

## Ownership Boundaries

EngineCore owns:

- Renderer, canvas, brush engine, assets, GL wrappers, native IO, and engine API.
- Resource creation/destruction/recreation.
- Render timing decisions inside the engine frame call.
- Engine-side save/load once Flutter supplies a path.

Windows host glue owns:

- Flutter plugin registration.
- Method-channel argument parsing.
- Hidden WGL context creation/destruction.
- Render thread ownership.
- Pixel-buffer texture registration and presentation buffer lifetimes.
- Copying `AnimationAPP.dll` and engine assets into the app output.

Flutter owns:

- Editor UI.
- File picker UX.
- Input capture and normalization.
- Viewport layout and texture display.
- High-level commands and app state.

Keep these boundaries clear. Do not move engine logic into `windows/runner`, and do not move editor UI policy into `EngineCore`.

## Core Design Rules

- Separate durable CPU state from transient GPU state.
- Separate engine logic from platform glue.
- Separate renderer implementation from interop API.
- Separate editor commands from low-level rendering calls.
- Prefer small modules with clear dependencies.
- Prefer explicit ownership over global singletons.
- Use RAII for C++ ownership.
- Make GL resources context-loss-aware.
- Use move-only wrappers for unique GPU handles.
- Avoid raw owning pointers.
- Avoid hidden cross-system dependencies.
- Keep non-GL math/data logic unit-testable.
- Keep classes small enough that one responsibility is obvious from the header.
- Split monoliths only along real ownership lines: renderer orchestration, canvas state, brush engine, assets, command dispatch, platform glue.
- Do not split files just for neatness if the dependency graph becomes worse.

## Context Loss

Android/iOS can destroy surfaces and GL contexts. Desktop can also experience device resets. Windows currently uses a hidden WGL context controlled by the Flutter host plugin, so context ownership is already outside `Renderer`.

Agents must preserve this model:

- CPU-side descriptors define what GPU resources are.
- GPU handles are temporary.
- Render targets, textures, buffers, shaders, VAOs, and framebuffers can be recreated.
- Canvas/layer contents need backup/recovery strategy.
- ImGui resources and font atlases need recreation while ImGui remains in the render path.
- Flutter texture/external surface lifecycle must be respected.

For every new GPU resource, answer:

1. Who owns it?
2. How is it destroyed?
3. How is it recreated?
4. Does it need CPU backup data?
5. Is it safe if the GL context is lost?
6. Is it registered with the resource manager if needed?

## Renderer Boundaries

The renderer should not become a god object.

Avoid putting all of this into one `Renderer` class:

- App lifecycle.
- Flutter method-channel handling.
- Windows WGL context handling.
- Pixel-buffer presentation.
- ImGui panels.
- Brush settings UI.
- File dialogs.
- Canvas rendering.
- Timeline preview.
- Asset loading.
- Serialization.
- Native bridge command parsing.

Current `Renderer` still does canvas/FBO/ImGui blit/file-op flushing. Improve this gradually by extracting real responsibilities when you touch them.

Extraction rule: do not create `RendererManager`, `RenderService`, or another vague wrapper. Extract concrete responsibilities with concrete names and tests where possible.

Suggested direction:

```text
Renderer
  - Owns frame rendering orchestration.
  - Knows render targets and render passes.
  - Does not own editor UI panels.

Canvas
  - Owns canvas render targets and brush compositing.

BrushEngine
  - Converts stroke input into stamps/draw operations.

ViewportOverlayRenderer
  - Draws selection bounds/gizmos/brush cursor.

EngineCore API
  - Receives commands and drives engine services.

Windows EnginePlugin
  - Flutter host glue only: channels, WGL, texture, render thread.
```

## ImGui / ImGuizmo Policy

ImGui is currently native rendering plumbing, not production editor UI.

Allowed:

- Full-viewport canvas blit while that remains current implementation.
- Debug overlays.
- GPU/resource inspection.
- Temporary engine tooling.
- In-viewport gizmos or overlays where immediate mode helps.

Flutter owns:

- Main toolbar.
- Timeline panel.
- Media panel.
- Inspector panels.
- Project UI.
- Settings dialogs.
- Export UI.

Do not build full production panels in ImGui. Do not describe ImGui as the current editor shell.

## CMake Guidance

Current native CMake:

- Builds `AnimationAPP` as a shared library.
- Vendors json, zlib, libzip, libpng, glad, imgui, glm, stb, miniaudio, and tests dependencies.
- Uses `ENGINECORE_BUILD_TESTS` to include GoogleTest tests.
- Has `CMakePresets.json` for Windows and Android-oriented builds.
- Windows Flutter build uses `windows/CMakeLists.txt` `ExternalProject_Add` to build EngineCore with Ninja/MSVC, then imports `AnimationAPP.dll`.

Keep improving toward explicit targets only when needed:

```cmake
add_library(AnimationEngineCore STATIC ...)
add_library(AnimationEngineInterop SHARED ...)
add_executable(AnimationEngineStandalone ...)
```

Do not split targets just for neatness if the current change is unrelated. When splitting, keep Flutter Windows integration building at every step.

Keep:

```cmake
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
```

Do not modify vendor CMake unless necessary.

## Testing Direction

Design native systems so they can be tested without an OpenGL context where possible.

Good testable units:

- Brush dynamics.
- Stroke smoothing.
- Stamp spacing.
- Asset URI/path resolution.
- Parameter curves.
- Compression/serialization helpers.
- Timeline math.
- Keyframe interpolation.
- Blend mode CPU references.
- Command dispatch.
- Rect/transform math.

GL-dependent units can use the existing Windows WGL test harness under `EngineCore/tests`.

When adding code, ask whether it can be isolated from GL. If yes, keep it in a non-GL module.

## Performance Guidance

Rendering/editor code should be designed for desktop and mobile.

Prefer:

- Persistent GPU resources.
- Batched draw calls.
- Instancing where appropriate.
- Dirty rects when useful.
- GPU-side effects.
- Compact command data.
- Avoiding per-frame heap churn.
- Avoiding synchronous GPU readbacks in final hot paths.
- Avoiding shader compilation during interaction.
- Avoiding redundant state changes.

Be careful with:

- `glGet*` calls in frame loops.
- `glReadPixels`.
- Recreating textures/buffers every frame.
- Per-stamp CPU allocations.
- Large JSON parsing during interaction.
- Lock contention in render/presentation paths.

Current Windows pixel-buffer path uses readback; keep it correct first, then optimize behind the same semantic boundary.

## Serialization and Project State

Keep serialization separate from rendering.

Good model:

- Project/document/layer/effect state is durable and serializable.
- GPU resources are derived from project/assets and can be recreated.
- Editor session state is separate from saved project data.
- Brush presets are serializable data, not UI state.

Human-readable project metadata can use JSON. Compact caches/previews can use binary formats later. Do not serialize raw GL handles or runtime pointers.

## Error Handling

Inside C++:

- Use explicit return values for recoverable initialization/load failures.
- Use `[[nodiscard]]` on important status-returning functions.
- Log useful context.
- Avoid crashes on invalid user/project data.
- Keep C ABI error behavior explicit.

Across C ABI:

- No exceptions.
- Validate handles.
- Return status codes or expose `last_error` style APIs if needed.
- Keep memory ownership clear.
- Never turn an unknown native failure into silent success on the Dart side.
- Include enough context in failures to identify command, path/resource name, handle validity, and native subsystem.

## Validation

Native quick path on Windows:

```bash
cmake --preset x64-debug-tests -S EngineCore
cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests
cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests
ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure
```

Integrated Windows path:

```bash
flutter build windows --debug
```

If a build uses local machine-specific compiler paths from `CMakePresets.json`, say so when a command cannot run in another environment.

## Post-Implementation Simplification Check

After each native or bridge phase, check:

- Did any class gain unrelated lifecycle, IO, UI, GL, and command responsibilities? Split along ownership.
- Did I add an abstraction with only one implementation? Inline it unless it is a real test/platform seam.
- Did I add an untyped command map where a typed method or struct would work?
- Did I add a GL resource without clear create/destroy/recreate ownership?
- Did I add a bridge payload key in more than one place?
- Did any error path disappear into `false`, `nullptr`, or a generic status without context?
- Did this preserve the current Flutter texture/readback path?
- Can the new logic be tested without GL? If yes, is it isolated enough to test?

## What Agents Must Avoid

- Binding engine code permanently to Windows plugin types.
- Expanding `Renderer` with unrelated host/plugin responsibilities.
- Building production panels in ImGui when Flutter owns them.
- Exposing raw C++ classes directly to Dart.
- Exposing raw OpenGL handles casually.
- Adding global mutable state for convenience.
- Adding large untyped command blobs when typed commands are practical.
- Assuming GL resources survive app backgrounding.
- Mixing math, IO, GL, and platform code into functions that should be unit-testable.
- Future-proofing with manager hierarchies before the current code needs them.
- Hiding bridge/native failures behind silent fallbacks.

## Definition Of Good Native Work

Good native work in AnimationAPP is:

- Modular.
- C++17-clean.
- RAII-based.
- Context-loss-aware.
- Explicit about ownership.
- Minimal at the Flutter boundary.
- Correct with the current Windows texture/readback bridge.
- Structured so render/effect/brush systems can grow without rewriting unrelated code.
- Smaller, clearer, or better bounded than what it replaced.
