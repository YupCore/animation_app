# AnimationAPP Agent Guide

## Project Scope

AnimationAPP is intended to become a cross-platform motion graphics and video editing application in the style of After Effects or Alight Motion. The target experience is a slick, professional, verbose creative tool that supports deep editing workflows across desktop and mobile.

The high-level architecture is:
- Avalonia 12 owns the cross-platform retained UI, AXAML views, view models, input routing, and platform shell.
- A fast native OpenGL renderer/compositor handles the viewport, timeline preview, visual effects, transforms, and heavy rendering work.
- Effects should stay on the GPU and in shaders whenever practical.
- Memory use should remain small and predictable, especially for mobile.
- Native code should expose a clear engine/core boundary that Avalonia can drive from managed UI code.

Do not treat the current codebase shape as the final architecture if it conflicts with this direction. Prefer changes that move the project toward the architecture above.

## Core Technologies

- UI: Avalonia 12 with AXAML and C#.
- Rendering: OpenGL 3.3 on desktop, GLES 3 on mobile.
- Avalonia/OpenGL bridge: Avalonia owns the GL context through `OpenGlControlBase`.
- Audio: SDL_mixer.
- In-viewport UI and tooling: ImGui and ImGuizmo for transform gizmos, scale/lattice tools, viewport overlays, and debug menus inside the viewport.
- Native support libraries: glad, glm, stb.
- Image and compression libraries: libpng and zlib.
- Serialization: nlohmann/json, using JSON for human-readable files and MessagePack for compact storage.

## Required MCP Servers and Skills

Use the available code-intelligence MCPs instead of guessing through large code areas manually:

- `clangd` local MCP: use for C++ symbol search, definitions, references, implementations, hover/type information, call hierarchy, and diagnostics.
- `sharplens` local MCP: use for C#/.NET solution analysis, symbol navigation, references, refactors, diagnostics, dependency graphs, and compile/error checks.
- Avalonia remote MCP: use to resolve current Avalonia API and documentation questions before writing or changing Avalonia, AXAML, styling, binding, rendering interop, platform, or windowing code.
- `@development-plugin-for-avalonia` local plugin: use its Avalonia skills when developing Avalonia or AXAML. Prefer the focused skill that matches the task, such as styling/resources, bindings/XAML, controls/windowing, platform services, rendering/graphics, bootstrap/lifetime, or design systems.
- Figma MCP: use when a request mentions Figma, design nodes, design-to-code, Code Connect, component mapping, or pushing/capturing designs in Figma.

## Avalonia and AXAML Guidance

- Avalonia is not WPF. Do not use WPF-only APIs or assumptions.
- Use `.axaml` files, Avalonia namespaces, Avalonia styling selectors, pseudo-classes, and resources.
- Prefer compiled bindings and set `x:DataType` on views where possible.
- Keep business logic out of code-behind. Use C# view models, commands, and services.
- Use the Avalonia MCP for API confirmation when uncertain.
- Use the Avalonia plugin skills for implementation guidance, especially around AXAML syntax, property system usage, styling, resources, custom controls, platform services, and OpenGL interop.

## OpenGL and Avalonia Integration Rules

Avalonia owns the OpenGL context through `OpenGlControlBase`. Native rendering must respect Avalonia's rendering lifecycle:

- Render only inside the OpenGL render callback.
- Use the framebuffer object provided by Avalonia; do not render to FBO 0.
- Do not swap buffers manually.
- Trigger redraws with `RequestNextFrameRendering()`.
- Treat Avalonia as the input owner. Pointer, keyboard, gesture, and platform input should flow from Avalonia into the native core through explicit interfaces.

OpenGL resources must always be treated as potentially destructible. Android can destroy GL resources when the app goes out of scope, sleeps, or loses its surface/context. Implement textures, buffers, shaders, framebuffers, pipelines, and cached GPU state so they can be recreated from CPU-side descriptors, source data, or asset references.

## C++ Development Guidance

- Keep native code focused on rendering, compositing, GPU effects, audio integration, serialization support, and performance-critical primitives.
- Use RAII for ownership, but design GL object wrappers with explicit context-loss/recreate behavior.
- Separate durable engine state from transient GPU resources.
- Keep shader/effect descriptions serializable and reconstructible.
- Avoid pushing UI policy into C++. Avalonia should own application UI, input routing, and platform surface behavior.
- Use `clangd` MCP for navigation, references, type checks, and diagnostics before broad C++ changes.
- Prefer small, well-bounded native APIs that are easy for C# to call and test.

## C# Development Guidance

- Keep C# responsible for Avalonia UI, view models, commands, app state orchestration, platform integration, and managed/native boundary wiring.
- Use the `sharplens` MCP for C# navigation, references, refactors, diagnostics, and compile/error analysis.
- Keep ViewModels testable and UI-framework-light where possible.
- Keep native interop isolated behind clear service abstractions.
- Use async patterns carefully so rendering and UI input stay responsive.
- Do not block the UI thread with native work, asset loading, serialization, or effect compilation.

## Product Direction

The finished application should feel like a serious creative editor rather than a demo shell. Prioritize dense but legible professional UI, deep inspection and editing controls, fast viewport feedback, GPU-first effects, reliable timeline preview, and cross-platform behavior from the beginning.
