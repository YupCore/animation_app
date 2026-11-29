# AnimationAPP

An experimental **After Effects + Adobe Animate** style motion graphics, compositing, and 2D frame-by-frame animation editor built with **Flutter (Dart)** and a **C++17 / OpenGL** native rendering engine.

---

## Highlights

- **After Effects-style Compositing & Timeline**
  - Multi-layer compositions supporting **Paint**, **Adjustment**, **Media/Video**, and masked layers with blend modes.
  - AE-inspired split timeline with layer controls, Dope Sheet / Graph views, cursor-anchored zoom, and transport/proxy/sampling controls.
  - Composition export dialog backed by native FFmpeg encoding.
- **2D Frame-by-Frame Animation & Brush Engine**
  - Cel-based paint layers with exposure holds (`Blank Cel`, `Copy Cel`, `Extend Hold`, `Clear`) and **onion skinning**.
  - Custom GPU brush engine with curve-mapped dynamics (size/opacity/input curves) and support for PNG textures and GIMP `.gih`/`.gbr` animated brush tips.
- **Chainable Layer Effects**
  - Stack, reorder, toggle, and reset GPU effects on layers and adjustment layers—just like After Effects.
  - Built-in effects include **VHS Glitch**, **Page Curl**, **Fast Blur**, **Soft Glow**, **Chromatic Aberration**, **Wave Ripple**, **Card Flip**, **Jiggle Border**, and **Invert**.
- **Desktop & Tablet-Focused UI**
  - Dense, dockable multi-panel workspace (`Tools`, `Viewport`, `Timeline`, `Tool Properties`, `Media`, `Effects`) built with `shadcn_flutter` and dockable/tabbed windows, plus a routed hotkey system (`keybindings.ini`).

---

## The JSON-Based Effect System

One of the core parts of `EngineCore` is a **declarative, data-driven effect package system**. Each effect lives in its own folder under `EngineCore/assets/effects/<effect_id>/` with an `effect.json` manifest, GLSL fragment shaders, and optional assets:

```text
EngineCore/assets/effects/app.effects.fast_blur/
├── effect.json
├── assets/
│   └── thumb.webp
└── shaders/
    └── blur.frag.glsl
```

An `effect.json` (`schemaVersion: 1`) describes everything needed to **generate the inspector UI** in Flutter and **compile/execute the GPU passes** in C++:

- **Metadata & Bounds:** `id`, `name`, `category`, `tags`, `timeDependent`, and `boundsExpansionPx` (for effects like blurs or curls that expand beyond layer bounds).
- **Typed Parameters (`parameterGroups`):** Supports `float`, `int`, `bool`, `enum`, `color`, `vec2`, `angle`, and `percent` with `min`, `max`, `step`, `default`, `choices`, and `animatable` flags. The Flutter `Effects` panel builds controls directly from this schema.
- **Scratch Buffers (`scratch`):** Declarative intermediate render targets (`rgba8`, `rgba16f`, `r8`, `r16f`, scale factors, clear color) for multi-pass effects like separable blur.
- **Multi-Pass Pipeline (`implementation.operations`):** Ordered `draw` / `clear` / `copy` operations that bind `input`, `backdrop`, `mask`, or `scratch.<id>` textures, wire `$parameterId` uniforms into GLSL shaders, and support conditional shader specialization.

Adding a new effect requires **zero hardcoded UI or C++ per-effect boilerplate**—just drop in a package folder with `effect.json` and its GLSL shader(s).

---

## Tech Stack

| Layer | Technologies |
| --- | --- |
| **Editor UI & State** | Dart, Flutter, `flutter_riverpod` (+ `riverpod_generator`), `shadcn_flutter`, `docking`, `tabbed_view`, `file_picker` |
| **Native Engine (`EngineCore`)** | C++17, OpenGL (GLAD), GLSL, GLM, `nlohmann/json`, LZ4 |
| **Media & Assets** | FFmpeg (LGPL — probe, decode, export), NanoVG, `stb_image`, `stb_truetype`, `miniaudio` |
| **Flutter ↔ Native Bridge** | C ABI (`engine_api.h`), Windows `MethodChannel` / `EventChannel`, offscreen FBO + PBO readback to Flutter `PixelBufferTexture` |
| **Testing** | `flutter_test`, GoogleTest (`EngineCore/tests`) |

---

## Repository Structure

```text
├── lib/                    # Flutter editor shell, toolbar, viewport, timeline, right_panel, export, engine bridge
├── EngineCore/             # C++17 native engine (renderer, brush engine, JSON effect executor, FFmpeg IO, tests)
│   ├── assets/effects/     # Built-in JSON effect packages & GLSL shaders
│   ├── assets/shaders/     # Core compositing, brush, masking, and presentation shaders
│   └── vendor/             # FFmpeg (win64-lgpl), GLAD, GLM, nlohmann/json, LZ4, NanoVG, miniaudio, googletest
├── windows/                # Windows Flutter runner & native plugin glue
├── third_party/            # Local forks/overrides for docking, tabbed_view, multi_split_view
├── test/                   # Flutter widget & controller tests
└── docs/                   # Architecture & bridge notes
```

---

## Building

**Requirements**

- **Windows 11 /w Developer Mode ON**
- **VS2026(with C++)**
- **Flutter SDK(3.44.8>=)**
- **CMake**
- **Ninja**

- **Riverpod codegen** (when modifying `@riverpod` providers):
  ```bash
  dart run build_runner build --delete-conflicting-outputs
  ```
- **Flutter app (Windows):**
  ```bash
  flutter pub get
  flutter run -d windows
  ```
  *(CMake builds `EngineCore` as part of the Windows runner and copies the vendored FFmpeg runtime DLLs.)*
