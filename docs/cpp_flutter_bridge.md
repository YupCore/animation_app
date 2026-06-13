# C++ / Flutter Bridge Guidance for AnimationAPP Agents

AnimationAPP's Flutter/native bridge is the narrow contract between Dart editor code, Windows host glue, and `EngineCore`. It is not a place for generic command frameworks, hidden state sync, or fake future-proofing.

Read this when touching Dart-to-native communication, `EngineService`, method channels, `windows/runner/engine_plugin.*`, `EngineCore/include/engine_api.h`, or `EngineCore/src/engine_api.cpp`.

For native renderer, brush, GL, asset, serialization, or engine architecture work, read `docs/native_core.md`.

## Current Bridge Facts

- Flutter talks to native through `lib/shared/engine/EngineService`.
- Current channels are `MethodChannel("engine/lifecycle")`, `MethodChannel("engine/input")`, and `EventChannel("engine/presentation_events")`.
- The Windows host plugin parses method-channel calls in `windows/runner/engine_plugin.*`.
- The host owns a hidden WGL context, render thread, Flutter texture registration, and presentation buffer lifetimes.
- `EngineCore/include/engine_api.h` exposes the C ABI.
- `EngineCore/src/engine_api.cpp` validates the opaque engine handle and stays thin. ABI validation lives in `engine_api_validation`, binary `engineCommand` dispatch lives in `EngineCommandHandler`, and the opaque handle points to `EngineInstance`.
- The current viewport path renders into an offscreen FBO, pumps presentation through `engine_pump_presentation`, reads pixels through a one-frame-behind PBO path, then presents a `PixelBufferTexture` to Flutter.
- Legacy split viewport presentation ABI wrappers were removed; production uses `engine_resize` and `engine_pump_presentation`.
- Flutter-visible viewport camera snapshot and camera-state push APIs were removed; production camera flow is native command/context driven.
- Raster thumbnails are explicit one-shot requests for paint-layer cel payloads only. Composition thumbnail rendering was removed on purpose.
- Project lifecycle now crosses the bridge through `EngineCompositionSettings` / `EngineCompositionSettingsParams` for `createProject`, `createComposition`, `updateCompositionSettings`, `save`, and `load`. Lifecycle responses refresh `projectSnapshot`; they do not return a separate top-level project format settings object.
- Composition FPS is represented as `fpsNumerator` / `fpsDenominator` across Dart snapshots and native ABI params. UI may expose this as a simple FPS field, but bridge code must preserve the exact rational values supplied by Advanced Composition Settings.
- Brush settings and brush presets use the binary `engineCommand` method and `EngineResponse` payloads, not a direct `setBrushColor` method.
- Pointer input uses binary `pointerBatch` payloads encoded by `EnginePointerInputBatchV2`; `pointer` is stale wording.
- Presentation events include `contentRendered`, which is the Dart-side signal for "composition pixels changed". Overlay-only publishes may still occur, but they must not be treated as raster-thumbnail invalidation.
- Timeline playback cadence is native-owned now. Dart sends `setPreviewPlaybackActive(...)`, then mirrors published frames from `presentationEvents`. Do not reintroduce Dart timers, request-id polling, or refresh-derived playback cadence.

Current production flow:

```text
Flutter widget/controller
  -> lib/shared/engine EngineService
  -> MethodChannel("engine/lifecycle") or MethodChannel("engine/input")
  -> windows/runner/engine_plugin.*
  -> EventChannel("engine/presentation_events") back to Dart after publish
  -> EngineCore/include/engine_api.h C ABI
  -> EngineCore engine_api.cpp ABI translation
  -> engine_api_validation / EngineCommandHandler
  -> EngineInstance
  -> RendererProjectSession / Renderer / CompositionRenderer / BrushEngine
  -> offscreen FBO
  -> engine_pump_presentation
  -> one-frame-behind PBO readback publish
  -> Windows PixelBufferTexture
  -> Flutter Texture widget
```

Keep this path working while improving it. Do not redesign the whole bridge because one command was annoying.

## Coordinate Spaces

Use these names consistently:

- `flutterViewportLocal`: pointer coordinates in Flutter widget-local logical pixels.
- `canvasDocumentPixels`: composition/document raster coordinates (legacy compatibility lane).
- `engineOutputPixels`: native output/viewport pixel coordinates used for presentation buffers.
- `layerLocalPixels`: native-only active layer coordinates after viewport camera and layer transform mapping.
- `devicePixels`: platform window/device pixels after DPI scaling.

Current pointer contract:

- Flutter maps `flutterViewportLocal` into `engineOutputPixels` before posting pointer events.
- Flutter input mapping is limited to `logicalViewportToOutputPixel(...)` scaling using `viewportLogicalSize` and `outputPixelSize`.
- Pointer payloads include `coordinateSpace`, pointer id, timestamp, pressure, tilt/orientation fields, buttons, modifiers, and input flags.
- Native maps `coordinateSpace=engineOutputPixels` through viewport camera state into composition/layer space.
- `canvasDocumentPixels` remains accepted for compatibility tests and legacy tolerance only.
- `layerLocalPixels` is an internal native handoff into `PaintEditSession`; Flutter should not emit it.

Resize contract terms:

- `resizeOutput` means viewport/output resize only.
- Project/composition size changes go through explicit Composition Settings commands, not viewport resize.
- Do not treat these as synonyms.

## Minimum Useful Bridge Rule

The bridge should expose the smallest explicit operation that solves the current product need.

Prefer:

- One typed Dart method calling one explicit native command.
- Plain payload fields with validation at one boundary.
- A small C ABI struct when the payload needs versioning or many fields.
- A dedicated native function for a real engine command.
- Honest status/error propagation.
- Best-effort fire-and-forget only for input events that are intentionally lossy.

Avoid:

- Generic `executeCommand(String name, Map args)` APIs for ordinary commands.
- Command buses with one caller and one handler.
- JSON blobs crossing the bridge when typed channel fields or C structs are enough.
- Duplicating Dart state in native just because parsing is inconvenient.
- Silent fallbacks that pretend native failure was success.
- Adding a platform abstraction before there is more than one platform-specific implementation.
- Letting random widgets call method channels or native bindings directly.

Before adding a bridge abstraction, answer:

1. What current duplicated parsing, validation, or ownership confusion does it remove?
2. Which layer owns the data before and after the call?
3. How does failure get back to the caller?
4. Can this be one typed method and one C ABI function instead?

Weak answers mean the abstraction is probably ceremony.

## Ownership Boundaries

Flutter owns:

- Editor UI and high-level command intent.
- File picker UX and path selection.
- Input capture and normalization.
- Viewport layout, texture display, and editor overlays outside the native viewport.
- Dart-side app state, including whether a command is pending or failed.

Windows host glue owns:

- Flutter plugin registration.
- Method-channel argument parsing.
- Hidden WGL context creation/destruction.
- Render thread ownership.
- Cross-thread engine task and pointer input queues.
- Pixel-buffer texture registration.
- Presentation buffer allocation and lifetime.
- Copying `AnimationAPP.dll` and engine assets into the app output.

EngineCore bridge layer owns:

- C ABI entrypoints.
- Opaque engine handle validation.
- ABI payload validation and version checks.
- Translating ABI calls into `EngineInstance` operations.
- Native error/status reporting.

EngineCore renderer/core systems own:

- Rendering, compositing, canvas, brush, assets, and GPU resources.
- Project/session state through `RendererProjectSession`.
- Save/load implementation once Flutter supplies explicit paths.
- Native state needed to execute engine commands.

Do not move engine policy into `windows/runner`. Do not move Flutter UI policy into `EngineCore`. Do not make the bridge a second editor state model.

## C ABI Rules

- No C++ exceptions across the C ABI.
- No STL types across the C ABI.
- No raw C++ object ownership transferred implicitly.
- Opaque handles must be validated before use.
- Pointer inputs must be null-checked and size-checked.
- Structs must be plain, versionable, and documented near the ABI.
- Memory ownership must be explicit for every buffer/string.
- Return status codes for recoverable failure.
- Add `last_error` or explicit error-detail APIs when status codes are not enough.
- Do not expose raw GL handles to Dart unless a platform texture API specifically requires it.
- Keep ABI functions stable enough that host glue stays boring.

Bad bridge API:

```cpp
int engine_execute(EngineHandle* engine, const char* command_json);
```

Better bridge API:

```cpp
EngineStatus engine_create_project(
    void* engine,
    const EngineCompositionSettingsParams* params);
```

Use a struct when the payload is naturally grouped or likely to grow:

```cpp
struct EnginePointerEvent {
    uint32_t size;
    uint16_t version;
    uint16_t phase;
    uint16_t kind;
    uint16_t coordinate_space;
    uint32_t layout_padding0;
    int64_t pointer_id;
    double timestamp_seconds;
    float x;
    float y;
    float pressure;
    float tilt_x;
    float tilt_y;
    float orientation_radians;
    float tilt_radians;
    uint32_t buttons;
    uint32_t modifiers;
    uint32_t input_flags;
};
```

Version structs with `size` or `version` before the shape needs painful migration.

## Method Channel Rules

- Keep channel names stable and few.
- Keep method names explicit.
- Parse and validate arguments in one place in the host plugin.
- Fail with useful Flutter errors when arguments are wrong.
- Do not pass unvalidated maps deeper into native code.
- Do not update Dart-visible state until native success is known.
- Await save/load/resize calls when Dart state depends on success.
- Keep pointer/move input best-effort only when dropping redundant events is acceptable.
- Centralize payload keys if a map is unavoidable.

Debug category:

- Use `bridge.transport` for transport metrics and debug logging.
- Current metric hooks:
  - Dart: pointer events/sec and state-command bytes/sec (`lib/shared/engine/bridge_transport_metrics.dart`)
  - Windows host: input queue depth, readback ms, and buffer copy bytes/frame (`windows/runner/engine_plugin.cpp`)
  - Engine ABI: per-frame readback timing (`EngineCore/src/engine_api.cpp`)

Current lifecycle channel operations include:

- `init`
- `resize`
- `dispose`
- `createProject`
- `createComposition`
- `updateCompositionSettings`
- `getProjectSnapshot`
- `save`
- `load`
- `engineCommand`
- `setPreviewPlaybackActive`
- `requestRasterPayloadThumbnail`
- `releaseRasterPayloadThumbnail`

Current input channel operations include:

- `pointerBatch`

Current binary `engineCommand` command types include:

- `brushSettingsGet`
- `brushSettingsSet`
- `brushPresetList`
- `brushPresetLoad`

Current presentation event payload includes:

- `compositionId`
- `frameIndex`
- `renderTimeUs`
- `readbackTimeUs`
- `publishTimeUs`
- `contentRendered`
- `reason`

Thumbnail rules across the bridge:

- Dart requests raster payload thumbnails explicitly through `EngineService.requestRasterPayloadThumbnail(...)`.
- The Windows host renders the thumbnail once on the engine render thread, registers a texture, and returns it immediately.
- Dart releases the thumbnail explicitly with `releaseRasterPayloadThumbnail(...)`.
- The host no longer owns a live thumbnail dirty scheduler, cache key registry, or composition-thumbnail refresh loop.
- Flutter decides when visible raster thumbnails should refresh; the current policy keys that off presentation events where `contentRendered == true`.

Adding a method is fine when it represents a real product command. Do not invent a generic command router to avoid adding a clear method name.

## Viewport Resize Contract

`engine_resize(width, height)` is a viewport/output resize call. It is not a document/canvas resize call.

Rules:

- Flutter dock panel or app window resize changes renderer viewport and presentation buffers only.
- Do not resize `ProjectDocument`, `Composition`, `RasterLayer`, or `PaintLayerRuntime` from `engine_resize`, `Renderer::setViewport`, or the Windows plugin resize path.
- Composition/document raster size is independent from viewport/output size.
- Project documents do not contain a separate durable project-level format settings object. If code needs width, height, fps, duration, or background, it must read a composition snapshot or composition settings payload.
- New projects create their root/default composition through `EngineCompositionSettingsParams` / `EngineCompositionSettings`. Format/timeline values belong to compositions only.
- Repeated viewport resize must never re-sample committed stroke pixels into the document raster.
- During Windows pixel-buffer resize, keep the previous presentation frame valid until a new resized frame is rendered.
- Do not transiently return `nullptr` to Flutter's texture callback solely because resize is in progress.

If composition resize behavior changes, keep it behind explicit composition semantics. Do not overload viewport resize.

## Input Boundary

Flutter normalizes input before native receives it.

Preserve when available:

- Pointer id.
- Device kind.
- Viewport-local position.
- Buttons.
- Pressure.
- Tilt.
- Modifiers.
- Timestamp.
- Phase: down, move, up, cancel. Hover is not currently in the binary event enum.
- Coordinate space. Current production Flutter events use `engineOutputPixels`; native paint routing may convert to `layerLocalPixels`.
- Stylus orientation/tilt flags when Flutter provides stylus input.

Native should receive input data, not Flutter widget concepts. Do not leak `PointerEvent`, `BuildContext`, Riverpod providers, or UI-kit types across this boundary.

High-frequency input can be batched or coalesced. If batching is added, keep ordering and stroke lifecycle explicit. Do not hide dropped events behind a fake "reliable queue" name.

## Threading And Presentation

- The host render thread owns GL calls for the hidden WGL context.
- Engine commands crossing threads must use explicit queues, locks, or atomics with clear ownership.
- Do not block the UI thread on long native work.
- Do not perform file IO, shader compile, or large uploads from method-channel handlers when they can be queued.
- Presentation buffers must remain valid for Flutter texture callbacks.
- Render/readback paths must not race resize/dispose.
- Shutdown must stop render work before destroying context, texture, or engine handle.

If synchronization code needs a comment to explain the ownership, write the comment. If it needs a diagram to be understood, the design is probably too clever.

## Error Handling

Across the bridge:

- Invalid arguments should fail at the Dart/host boundary with method name and field name.
- Invalid handles should fail in C ABI with a clear status.
- Native load/save failures should include path and subsystem context.
- Shader/FBO/resource failures should stay native-diagnostic rich and surface enough summary to Dart.
- Unknown failures must not turn into `true`, `0`, or `nullptr` success.

Avoid:

- `catch (...) { return true; }`
- Returning `false` with no log or error detail.
- Swallowing native errors then updating Dart state as if the command succeeded.
- Mapping every native failure to one generic Flutter exception.

## Adding New Bridge Commands

Use this order:

1. Add the smallest semantic method to `EngineService`.
2. Add one explicit method-channel method and typed argument parsing.
3. Add or extend one C ABI function or versioned struct.
4. Queue/apply the command in `engine_api.cpp`.
5. Keep actual renderer/canvas/brush behavior in native core classes, not the bridge glue.
6. Add tests at the lowest useful layer.

Do not add a new `BridgeManager`, `CommandDispatcher`, or `EngineFacade` unless the current code already has repeated, confusing dispatch logic that the new type actually deletes.

## Future Communication Primitives

Future work may need binary payloads, shared memory, external textures, or platform texture APIs. Add them only for measured pressure:

- Pointer/event traffic too high for method channels.
- Pixel-buffer readback becomes the viewport bottleneck.
- Asset payloads become too large for method-channel maps.
- Cross-platform texture interop needs platform-specific implementations.

Keep semantics stable first. Optimize transport behind the same command meaning when possible.

## Validation

Bridge-only changes:

```bash
flutter analyze
flutter test -r compact test/shared/engine
flutter test -r compact test/features/viewport
```

Native ABI or Windows host changes:

```bash
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_render_contract_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_low_level_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"
flutter build windows --debug
```

If the Visual Studio environment is unavailable, say that. Do not guess at native build health.

## Post-Implementation Simplification Check

After bridge work, check:

- Did I add a generic command path where a typed method would work?
- Did I duplicate editor state on both Dart and native sides without a boundary reason?
- Did one layer start parsing another layer's private concepts?
- Did any failure become less visible?
- Did any new helper only forward one call?
- Did the current Windows texture/readback path still work?
- Did resize keep viewport and document size separate?
- Could the same behavior be clearer as one function or plain struct?

## Definition Of Good Bridge Work

Good bridge work in AnimationAPP is:

- Small.
- Typed.
- Explicit about ownership.
- Honest about errors.
- Boring in host glue.
- Stable at the C ABI.
- Narrow between Flutter and C++.
- Correct with the current Windows texture/readback path.
- Easy to extend without inventing a second architecture.
