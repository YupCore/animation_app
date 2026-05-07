# Flutter Guidance for AnimationAPP Agents

AnimationAPP's Flutter layer is the retained editor UI, input owner, and platform shell. It should stay lean, modular, professional, and easy to extend.

Flutter should not become the renderer. Flutter owns editor UI and high-level state, then drives the native engine through the existing bridge.

## Current Flutter Shape

Current source facts:

- `lib/main.dart` wraps `AnimationApp` in `ProviderScope`.
- `lib/app.dart` uses `ShadcnApp`, `shadcn_flutter`, `GoogleFonts`, and dark zinc theme setup.
- Feature folders currently include:
  - `editor_shell/presentation`
  - `toolbar/{domain,application,data,presentation}`
  - `viewport/{domain,application,data,presentation}`
  - `media/{domain,application,data,presentation}`
  - `timeline/{domain,application,data,presentation}`
- Generated Riverpod providers use `@Riverpod(keepAlive: true)` and `*.g.dart` parts.
- Shared editor components live in `lib/shared/ui`.
- Shared color/dimension/type/icon tokens live in `lib/shared/theme`.
- Native bridge facade/state currently lives in `lib/shared/engine`.
- The viewport watches `engineTextureIdProvider` and renders `Texture(textureId: id)` when initialized.

Preserve this shape unless the change has a concrete reason and a migration path.

## Main Rules

- Keep widgets small.
- Keep build methods readable.
- Put shared editor widgets in `lib/shared/ui`.
- Put shared dimensions, colors, icons, and text styles in `lib/shared/theme`.
- Use Riverpod for editor-significant state.
- Use local widget state for short-lived visual state.
- Do not put business logic in widgets.
- Do not call method channels or native bindings from arbitrary widgets.
- Do not duplicate existing shared components.
- Do not hand-edit generated Riverpod files.
- Do not add architecture layers just because future engine work might need them.

## Feature Folder Pattern

Use layers only when they have a real job.

For simple UI-shell features, prefer:

```text
lib/features/<feature>/
  domain/
    <feature>_state.dart
    <feature>_models.dart
  application/
    <feature>_controller.dart
    <feature>_controller.g.dart
  presentation/
    <feature>_panel.dart
```

Add `data/` only for a real boundary:

- Native bridge adapter.
- Disk/project persistence.
- Network/API.
- Cache/background process.
- Complex policy that benefits from isolated tests.
- Replaceable implementation for tests or platform differences.

Avoid repository wrappers that only forward `copyWith` state transitions. Current simple panel controllers such as media, timeline, and viewport can own their shell state directly. Toolbar currently keeps a repository because color/tool behavior and history policy are nontrivial and tested separately.

### `domain/`

Use for:

- Enums.
- Value objects.
- Immutable state classes.
- Plain Dart models.
- Editor concepts that are not widget-specific.

Avoid importing UI packages here unless the model truly represents UI data that is already coupled to Flutter/shadcn types.

### `application/`

Use for:

- Riverpod controllers/notifiers.
- State transitions.
- Use-case orchestration.
- Calling services/repositories.
- Converting user intents into editor actions.

Controllers should expose semantic methods:

```dart
void selectTool(ToolId tool);
void setActiveTab(ViewportTabId tab);
void setZoom(double zoom);
void setBrushColor(ColorDerivative color, {bool commit});
void saveWithDialog();
```

### `data/`

Use for:

- Repositories with real policy or replaceable backing.
- Native engine bridge clients.
- Persistence adapters.
- In-memory/fake implementations for external boundaries.
- File/project loading services.

### `presentation/`

Use for:

- Widgets.
- Panels.
- Editor controls.
- Popovers.
- Feature-local private widgets.

Widgets should render state and emit callbacks.

## Riverpod Guidance

Use Riverpod when state is:

- Shared between widgets.
- Needed by multiple panels.
- Part of editor behavior.
- Connected to native rendering commands.
- Connected to project/document state.
- Persistent or serialized.
- Expensive enough that rebuild control matters.

Use local widget state for:

- Hover state.
- Focus state.
- Open/closed popovers.
- Temporary text field drafts.
- Tiny visual animations.
- One-widget-only toggles that do not affect editor behavior.

Prefer narrow watches:

```dart
final activeTab = ref.watch(
  viewportPanelControllerProvider.select((state) => state.activeTab),
);
```

Avoid broad watches when only one field is needed:

```dart
final viewportState = ref.watch(viewportPanelControllerProvider);
```

Use `ref.read(...)` in callbacks and commands, not as a build-time rebuild optimization. Use `ref.listen(...)` only for side effects such as dialogs, navigation, snackbars, logging, or platform calls triggered by state transitions.

## Riverpod Codegen

Current matched Riverpod stack is:

- `flutter_riverpod: ^3.0.3`
- `riverpod_annotation: ^3.0.3`
- `riverpod_generator: ^3.0.3`
- `riverpod_lint: ^3.0.3`

Treat these as one compatibility unit. If one moves across major lines, align the others and regenerate immediately.

Use generated providers for real controllers/services:

```dart
@Riverpod(keepAlive: true)
class ViewportPanelController extends _$ViewportPanelController {
  @override
  ViewportPanelState build() => ViewportPanelState.initial();

  void setActiveTab(ViewportTabId tab) {
    if (state.activeTab == tab) return;
    state = state.copyWith(activeTab: tab);
  }
}
```

After changing generated providers, run:

```bash
dart run build_runner build --delete-conflicting-outputs
```

Never edit `*.g.dart` files manually.

## Widget Composition

Prefer:

```dart
class TimelinePanel extends ConsumerWidget {
  const TimelinePanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final blendModes = ref.watch(
      timelinePanelControllerProvider.select((state) => state.blendModesByTrackId),
    );

    return Column(
      children: [
        const _TimelineHeader(),
        Expanded(child: TimelineArea(blendModes: blendModes)),
      ],
    );
  }
}
```

Avoid massive single-file widgets where toolbar, panel header, list rows, popovers, and business logic all live in one build method.

When a widget file grows too large, split by panel region:

```text
timeline_panel.dart
timeline_area.dart
track_names_panel.dart
timeline_ruler.dart
timeline_keyframe_lane.dart
```

## Shared UI Rules

Add a widget to `lib/shared/ui` only when it is part of the editor-wide design language or reused by multiple features.

Good shared widgets:

- `EditorPanelHeader`
- `EditorTabButton`
- `AppIconButton`
- `SectionLabel`
- `EditorIconSlot`

Bad shared widgets:

- A one-off toolbar control used only once.
- Feature-specific behavior hidden behind a generic name.
- A giant configurable component with unrelated options.

## Theme and Styling

Use existing theme files first:

- `app_colors.dart`
- `app_dimensions.dart`
- `app_typography.dart`
- `icons.dart`

Avoid raw colors:

```dart
color: const Color(0xFF1E1E1E)
```

Prefer theme tokens:

```dart
final colors = ColorScheme.of(context);
color: colors.viewport
```

Avoid random dimensions:

```dart
height: 37
```

Prefer named constants:

```dart
height: AppDims.editorTabBarHeight
```

When adding a token, name it by purpose, not by current value.

## Shadcn Flutter Rules

Shadcn Flutter is the default UI kit.

Before implementing a shadcn-heavy feature, inspect:

```text
llms/shadcdn_flutter/llms-full.txt
```

Do not assume Material APIs exist on shadcn widgets. Do not replace shadcn controls with Material controls unless there is a specific reason.

Material widgets are acceptable for:

- Flutter internals such as `Texture`.
- Platform integrations.
- Missing shadcn functionality.
- Temporary scaffolding with a clear migration path.

## Current Native Bridge From Flutter

Current flow:

```text
Widget/controller
  -> EngineService in lib/shared/engine
  -> MethodChannel("engine/lifecycle") or MethodChannel("engine/input")
  -> windows/runner/engine_plugin.*
  -> EngineCore/include/engine_api.h
  -> C++ renderer/canvas/brush code
```

Current Dart bridge files:

```text
lib/shared/engine/
  engine_input.dart
  engine_service.dart
  engine_texture_controller.dart
```

Current method-channel operations include:

- `init`
- `resize`
- `dispose`
- `setBrushColor`
- `save`
- `load`
- `pointer`

Current state object is `EngineState` with `initialized`, `textureId`, and `currentFilePath`.

Keep this bridge narrow. If adding new native commands, prefer explicit typed methods on `EngineService` and explicit payload fields. Do not pass giant untyped command maps across the app.

## Viewport Hosting

Current viewport behavior:

- `ViewportPanel` owns layout-size detection because it must initialize/resize the native texture.
- Flutter captures pointer events with `Listener`.
- Flutter normalizes pointer kind, local coordinates, pressure, tilt, and button.
- `engineTextureIdProvider` derives the texture id from `EngineService`.
- `Texture(textureId: textureId)` displays the native frame.

Flutter owns:

- Layout.
- Viewport size.
- Pointer routing.
- Keyboard/focus routing when added.
- Panel overlays outside the native viewport.

Native owns:

- Render target content.
- GPU compositing.
- Brush rendering.
- Effects.
- Preview rendering.
- In-viewport gizmos/overlays when needed.

Do not assume native owns the OS window in the integrated app. On Windows, native owns a hidden WGL context and offscreen buffers only.

## Input Guidance

Normalize input before sending it to native.

Preserve when available:

- Pointer id when added.
- Device kind.
- Viewport-local position.
- Buttons.
- Pressure.
- Tilt.
- Modifiers when added.
- Timestamp when added.
- Phase: down/move/up/cancel/hover when added.
- Device pixel ratio or viewport transform when added.

High-frequency input such as brush strokes can be batched or coalesced if needed. Do not flood the native boundary with redundant events if it hurts responsiveness.

## Timeline and Editor Performance

Timeline, viewport, toolbar, and graph/editor panels will become high-rebuild-pressure areas.

Agents should:

- Use `.select(...)`.
- Split widgets by region.
- Keep expensive calculations out of `build()`.
- Cache derived state in controllers/services when appropriate.
- Avoid rebuilding entire panels on tiny state changes.
- Avoid synchronous file/native work from UI callbacks.

## Validation

Run when available:

```bash
flutter analyze
dart run build_runner build --delete-conflicting-outputs
flutter test -r compact
```

For targeted work, run the closest feature tests under `test/features/<feature>/`.

If tools cannot be run, say so clearly.

## Things Agents Must Avoid

- Giant widgets with hidden business logic.
- Random method-channel or FFI calls from UI widgets.
- Hardcoded editor colors and dimensions.
- Hand-edited generated files.
- Introducing another state management library.
- Mixing Material and shadcn casually.
- Building a second native UI system for panels Flutter should own.
- Broad rewrites when a focused extraction solves the problem.
- Speculative `EngineBridge`, `ProjectStore`, undo, persistence, or command frameworks before current source needs them.

## Definition Of Good Flutter Work

Good Flutter work in AnimationAPP is:

- Small.
- Composable.
- Riverpod-aware.
- Shadcn-compatible.
- Styled through shared theme tokens.
- Clear about ownership boundaries.
- Easy to test.
- Easy for another agent to extend.
