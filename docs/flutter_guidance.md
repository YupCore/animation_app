# Flutter Guidance for AnimationAPP Agents

AnimationAPP's Flutter layer is the retained editor UI, input owner, and platform shell. It should stay lean, modular, professional, and easy to extend.

Flutter should not become the renderer. Flutter owns editor UI and high-level state, then drives the native engine through the existing bridge.

## Main Rules

- Keep widgets small.
- Keep build methods readable.
- Put shared editor widgets in `lib/shared/ui`.
- Put shared dimensions, colors, icons, and text styles in `lib/shared/theme`.
- Use Riverpod for editor-significant state.
- Use local widget state for short-lived visual state.
- Do not put business logic in widgets.
- Do not call method channels or native bindings from arbitrary widgets.
- Search existing feature files and `lib/shared` before adding helpers, widgets, or controller logic.
- Do not duplicate existing shared components, helpers, or logic in local files.
- If the same widget/helper/logic already exists elsewhere, reuse it, extend it, or move both callers to one canonical owner.
- Do not hand-edit generated Riverpod files.
- Do not add architecture layers just because future engine work might need them.
- Do not add repositories/services/controllers that only forward `copyWith` changes.
- Do not keep the same editor state in two providers unless there is a real boundary.
- Do not let UI-kit types leak into domain models just because it is convenient.
- Do not make tiny UI interactions dirty the whole editor shell. Hover, focus, drag previews, and text drafts must stay local unless they represent committed editor state.

## Minimum Useful Code Rule

AnimationAPP should be built from the minimum code needed to express the current behavior clearly. Future agents must resist the AI-code habit of turning a 50-line feature into a 300-line architecture exhibit.

Use this order:

1. Write the direct behavior.
2. Check whether the behavior already exists elsewhere in the repo and reuse that implementation if it does.
3. Extract repeated code only after duplication exists and the shared owner is clear.
4. Add safety checks where real bad input, async failure, or platform failure can happen.
5. Add a boundary only when it protects UI state, native bridge IO, persistence, platform glue, or hot-path performance.
6. Delete dead placeholders and fake abstractions before adding new files.

Good simplification:

- A toolbar controller owns toolbar transitions directly.
- A small parse helper validates color text.
- A bridge client only talks to the method channel and returns typed results.
- A widget emits callbacks and does not know another feature's controller.

Bad simplification:

- A generic form engine for six brush fields.
- A repository with no data source.
- A coordinator that only calls one method.
- A barrel file that hides imports and creates feature coupling.
- A catch-all `catch (_) { return oldState; }` with no error signal.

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

Avoid repository wrappers that only forward `copyWith` state transitions. Simple panel controllers such as media, timeline, viewport, and toolbar can own their shell state directly unless there is real IO, persistence, replaceable backing, or enough pure policy to justify a helper. If a repository has no external data source and no independent lifecycle, it is probably just ceremony.

### `domain/`

Use for:

- Enums.
- Value objects.
- Immutable state classes.
- Plain Dart models.
- Editor concepts that are not widget-specific.

Avoid importing UI packages here unless the model truly represents UI data that is already coupled to Flutter/shadcn types.

For editor domain state, prefer app-owned value objects over toolkit types. Example: store an `EditorColor` or ARGB value in domain, then convert to `ColorDerivative` in presentation.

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
void applyProjectSnapshot(EngineProjectSnapshot snapshot);
void setZoom(double zoom);
void applyBrushSettings(BrushSettings settings);
void saveWithDialog();
```

Keep file pickers, popovers, snackbars, and dialogs out of low-level bridge services. Application controllers can orchestrate UX; bridge services should execute explicit path/command calls.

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

Widgets must not update sibling feature controllers directly. If toolbar color affects brush settings, route that through a controller/orchestration path, not through toolbar presentation mutating right-panel state or brush presentation mutating toolbar state.

Widgets must also own rebuild cost honestly. Do not pass a parent `WidgetRef` through descriptor objects or helper contexts so child sections can call `watch`; those watches belong to the parent and will rebuild the parent. If a section needs provider state, make the section or a smaller row/control a `ConsumerWidget` or local `Consumer`.

For interactive drafts:

- Color picker drag previews stay in the picker until commit.
- Slider drag state may update the specific control or section that previews it, but must not dirty unrelated editor chrome.
- Text field drafts stay in `TextEditingController`/local widget state until parsed or committed.
- Hover/focus/open state stays local unless another feature genuinely needs it.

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

Avoid watching controller state in a panel root and passing slices down through many children when only a leaf needs them. This pattern turns every tiny state write into a panel rebuild. Prefer leaf-owned watches:

```dart
class ToolbarColorSection extends ConsumerWidget {
  const ToolbarColorSection({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ref.watch(
      toolbarControllerProvider.select((state) => (state.primary, state.secondary)),
    );
    return ColorSwatches(primary: colors.$1, secondary: colors.$2);
  }
}
```

Avoid parent-owned watches hidden behind helpers:

```dart
// Bad: section.build receives the parent panel ref, so this watch rebuilds
// the whole panel whenever the selected field changes.
Widget buildSection(WidgetRef parentRef) {
  final color = parentRef.watch(
    brushControllerProvider.select((state) => state.settings.color),
  );
  return ColorControls(color: color);
}
```

Use `ref.read(...)` in callbacks and commands, not as a build-time rebuild optimization. Use `ref.listen(...)` only for side effects such as dialogs, navigation, snackbars, logging, or platform calls triggered by state transitions.

Do not duplicate provider state for convenience. If one provider owns brush settings, another provider should not cache the same settings unless it is a derived view, a draft, or a clearly documented sync boundary.

High-frequency UI events are not automatically editor state. Pointer moves, hover transitions, drag previews, and keystroke drafts should not write to keep-alive providers unless another subsystem must observe every intermediate value. If native preview is needed later, add an explicit throttled preview path instead of mutating persistent UI state on every tick.

`RepaintBoundary` is not a rebuild fix. Use it to isolate paint after state ownership is correct. If `debugPrintRebuildDirtyWidgets` shows unrelated widgets rebuilding, fix the `watch`/state boundary first.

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

  void applyProjectSnapshot(EngineProjectSnapshot snapshot) {
    final active = snapshot.compositions.firstWhere(
      (composition) => composition.id == snapshot.activeCompositionId,
    );
    state = state.copyWith(
      activeCompositionId: active.id,
      compositionWidth: active.width,
      compositionHeight: active.height,
    );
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

Avoid a single `ConsumerWidget` root for a dense editor panel if the root watches multiple unrelated fields. Split by rebuild domain:

- Shell/root widget: layout, stable structure, callbacks.
- Small `ConsumerWidget` leaves: selected tool, active tab, current swatch, busy indicator, one brush subsection.
- Local `StatefulWidget`: hover, focus, draft input, open popover, animation controllers.

When a widget file grows too large, split by panel region:

```text
timeline_panel.dart
timeline_area.dart
track_names_panel.dart
timeline_ruler.dart
timeline_keyframe_lane.dart
```

Split files by responsibility, not by random private class count. A 300-line file with one coherent pure math module may be fine; a 300-line widget that owns layout, parsing, focus, state, and bridge calls is not.

## Shared UI Rules

Add a widget to `lib/shared/ui` only when it is part of the editor-wide design language or reused by multiple features.

Before building a new shared or feature-local widget/helper, check:

- `lib/shared/ui`
- `lib/shared/theme`
- sibling files in the current feature
- nearby feature panels that may already solve the same interaction or layout problem

Do not create a local variant just because the existing shared piece is in another file. Reuse the existing implementation or refactor it into a clearer canonical owner if multiple features need the same behavior.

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
- A shared helper that imports multiple features and becomes a secret dependency tunnel.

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


## Visual Flutter Skills

The following skills are part of the AnimationAPP Flutter guidance set. Use them as targeted working instructions instead of improvising visual Flutter architecture from memory.

Do not invoke every skill for every task. Pick the smallest relevant skill set for the current change. Adjacent skills can be combined when the task crosses boundaries, but avoid loading unrelated skills just because they exist.

Use these skills by intent:

- `/flutter-shadcn-visual-design-system`: Use before creating or restyling shadcn-heavy UI. Applies design tokens, visual hierarchy, spacing, density, color, typography, and component consistency. Use this when a feature must look like part of one coherent editor UI.
- `/flutter-shadcn-editor-layouts`: Use for editor shell, workspace, docked panels, split panes, viewport/timeline/property layout, tool rails, asset panels, and responsive collapse behavior. Prefer this over generic Flutter layout advice for editor surfaces.
- `/flutter-shadcn-component-composition`: Use when extracting widgets, moving code into `lib/shared/ui`, wrapping shadcn primitives, naming reusable components, or deciding whether a UI piece is feature-local or shared. This skill is the default guard against wrapper hell and generic `CommonWidget` abstractions.
- `/flutter-shadcn-forms-and-inspectors`: Use for property panels, inspectors, tool options, effect parameters, export/settings forms, numeric controls, sliders, reset-to-default controls, mixed multi-selection values, validation, and keyboard traversal.
- `/flutter-custom-painter`: Use for `CustomPainter`, `CustomPaint`, canvas drawing, hit testing of painted elements, repaint strategy, semantics for painted UI, coordinate transforms, and painter performance. Do not write nontrivial painter code without applying this skill.
- `/flutter-editor-virtualized-visuals`: Use for large or zoomable editor surfaces: timeline rows, frame/cel strips, waveform bars, graph/editor lanes, thumbnail grids, asset grids, visible-range math, overscan, LOD, cache/prefetch policy, and recycled interaction state.
- `/flutter-motion-and-microinteractions`: Use for editor motion polish and interaction feedback: hover, press, focus, selection, drag/drop, panel collapse, popovers, tool activation, timeline/canvas affordances, invalid/dirty state cues, and reduced-motion handling.
- `/flutter-visual-review-checklist`: Use after visual UI changes, before finalizing. It is a critic/review pass, not an implementation skill. It should report blockers, major issues, minor polish, and ordered fixes for shadcn consistency, layout, state coverage, accessibility, performance, motion, and ownership.

Recommended combinations:

- New editor panel: `/flutter-shadcn-editor-layouts`, `/flutter-shadcn-component-composition`, then `/flutter-visual-review-checklist`.
- New property/inspector UI: `/flutter-shadcn-forms-and-inspectors`, optionally `/flutter-shadcn-visual-design-system`, then `/flutter-visual-review-checklist`.
- Timeline, waveform, graph, or thumbnail surface: `/flutter-editor-virtualized-visuals` plus `/flutter-custom-painter`, then `/flutter-visual-review-checklist`.
- Visual restyle of existing UI: `/flutter-shadcn-visual-design-system`, optionally `/flutter-motion-and-microinteractions`, then `/flutter-visual-review-checklist`.
- Widget cleanup/refactor: `/flutter-shadcn-component-composition`, then `/flutter-visual-review-checklist` if the change affects visuals.

Skill usage rules:

- Prefer the most specific skill over broad guidance.
- Do not let a skill override project-specific bridge, Riverpod, viewport, timeline, hotkey, or native ownership rules in this file.
- If a skill and this guidance conflict, follow this file for AnimationAPP-specific architecture and use the skill for the narrower visual/UI procedure.
- When reviewing or implementing UI, explicitly mention which skill-guided constraints affected the result if they changed the design, extraction, painter strategy, virtualization strategy, or motion behavior.

## Current Native Bridge From Flutter

Current flow:

```text
Widget/controller
  -> EngineService in lib/shared/engine
  -> MethodChannel("engine/lifecycle") or MethodChannel("engine/input")
  -> windows/runner/engine_plugin.*
  -> EngineCore/include/engine_api.h
  -> C++ renderer/project/composition/brush code
```

Current Dart bridge files:

```text
lib/shared/engine/
  binary/binary_reader.dart
  binary/binary_writer.dart
  bridge_transport_metrics.dart
  brush_settings.dart
  brush_settings_service.dart
  engine_input.dart
  engine_composition_settings.dart
  engine_service.dart
  brush_settings/
```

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
- `requestRasterPayloadThumbnail`
- `releaseRasterPayloadThumbnail`

Current input channel operations include:

- `pointerBatch`

Current binary engine commands include:

- `brushSettingsGet`
- `brushSettingsSet`
- `brushPresetList`
- `brushPresetLoad`

Current state object is `EngineState` with `initialized`, `textureId`, `currentFilePath`, and `projectSnapshot`. `projectReady` is derived from a non-empty snapshot. Composition format data lives in `EngineCompositionSettings` and composition snapshots, never in a separate project-level settings object.

Current playback contract is intentionally narrow:

- Dart starts/stops preview playback with `EngineService.setPreviewPlaybackActive(...)`.
- Native owns playback cadence, dirty render decisions, and one-frame-behind PBO publication.
- Timeline UI mirrors published frames from `EngineService.presentationEvents`.
- Do not reintroduce Dart-owned playback timers, wall-clock catch-up math, request-id polling, or refresh-rate-derived cadence logic.

Current thumbnail contract is intentionally narrow:

- The media panel renders static composition icons, not live composition previews.
- Native thumbnails exist only for raster paint-layer payloads.
- `rasterPayloadThumbnailProvider` is keyed by `payloadId`, `outputSize`, and a Flutter-side content epoch.
- That epoch advances only on native presentation events where `contentRendered == true`.
- Overlay-only publishes must not cause raster thumbnail refreshes.

Keep this bridge narrow. If adding new native commands, prefer explicit typed methods on `EngineService` and explicit payload fields. Do not pass giant untyped command maps across the app.

Bridge services should be honest about failure:

- Await save/load/resize calls when state depends on success.
- Do not update Dart state until native success is known.
- Return typed failures or throw meaningful exceptions; do not hide everything behind `false`, `null`, or `statusCode: -1`.
- Keep high-frequency pointer posting explicitly best-effort if it is intentionally fire-and-forget.

## Viewport Hosting

Current viewport behavior:

- `ViewportPanel` owns layout-size detection because it must initialize/resize native presentation output.
- `ViewportPanel` syncs viewport/composition/DPR context to native with `setViewportCameraContext`.
- Camera mutations route to native typed commands (`panViewportBy`, `zoomViewportAt`, `resetViewportCamera`, `setViewportActualSize`) instead of Flutter-owned fit/manual/pan state mirroring.
- Flutter has no viewport camera snapshot/state-push parity API in production bridge paths.
- Flutter captures pointer events with `Listener`.
- Flutter normalizes pointer kind, pointer id, timestamp, pressure, tilt/orientation, buttons, and coordinates.
- `ViewportInputSession` posts output-space pointer events (`engineOutputPixels`) and owns active stroke pointer, pan pointer, space-pan state, and tool-switch stroke cancellation.
- `ViewportInputContext` naming stays explicit: `viewportLogicalSize` (Flutter widget logical size) and `outputPixelSize` (native output texture size in pixels).
- `engineServiceProvider.select((state) => state.textureId)` provides the texture id directly.
- `Texture(textureId: textureId)` displays the native frame.
- Empty project state shows viewport actions for open/new project while native output is initialized but no project/composition snapshot is loaded.

Viewport coordinate contract:

- Flutter pointer positions are top-left display coordinates.
- `ViewportInputSession` converts widget logical coordinates to native output pixels by scale only. It must not flip Y.
- Brush input, brush hover/preview intent, pan anchors, and cursor-anchored zoom all use the same top-left output-pixel coordinate space when crossing the Dart/native bridge.
- Middle-button pan and space-pan are drag gestures, not scroll gestures. A held pan pointer must block scroll-wheel zoom handling for that pointer sequence.
- Pointer signals for wheel zoom should be resolved through Flutter's `PointerSignalResolver` so nested scrollables and viewport zoom do not both consume the same signal.
- Do not compensate in Dart for OpenGL framebuffer origin. If brush input looks vertically flipped, investigate native presentation/readback/overlay conversion before adding `height - y` in Flutter.
- Do not create a second Flutter camera model to "fix" pan/zoom drift. Native camera commands own pan/zoom state; Flutter sends explicit logical anchors or output-pixel deltas.

Concrete failure to remember: viewport output once appeared partly correct because native presentation and readback had an accidental double flip. Adding a Dart-side Y flip made brush input and preview wrong while hiding the real native contract bug. Flutter's job is to send top-left display/output coordinates consistently, not to know how GL stores framebuffer rows.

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

## Media Panel Thumbnail Rules

The media panel should stay simple:

- Composition rows are metadata rows with static icons.
- Paint-layer cel rows may request raster-payload thumbnails.
- Thumbnail refresh policy belongs in Flutter, not in the Windows host plugin.
- Do not reintroduce generic thumbnail source enums, composition-preview invalidation logic, or host-global thumbnail dirty scheduling.
- If a visible cel preview needs refresh, prefer changing the Flutter provider key from real publish state instead of adding native cache invalidation plumbing.

## Input Guidance

Normalize input before sending it to native.

Preserve when available:

- Pointer id.
- Device kind.
- Output/viewport position in native output pixels from `logicalViewportToOutputPixel(...)` scaling only. Do not flip Y here.
- Buttons.
- Pressure.
- Tilt and stylus orientation.
- Modifiers when wired.
- Timestamp.
- Phase: down/move/up/cancel.
- Coordinate space.

High-frequency input such as brush strokes can be batched or coalesced if needed. Do not flood the native boundary with redundant events if it hurts responsiveness.

Viewport widgets may host input wiring, but long-lived session state such as active stroke pointer, pan pointer, and tool-switch cancellation belongs in the existing small testable `ViewportInputSession`, not inline in the widget.

When changing viewport input, add tests that assert the bridge-visible behavior, not just helper math. Useful regressions:

- Brush down/move/up forwards unflipped top-left output coordinates.
- A hover/preview at top display Y renders at top display Y after native readback.
- Middle-button pan changes the presented image in the same display direction as the drag.
- Scroll zoom is ignored while a pan pointer is active.
- Cursor-anchored zoom preserves the document point under the cursor.

## Composition Settings UI

`CompositionSettingsForm` is the shared form for New Project, New Composition, and Composition Settings. Do not create a separate "project format settings" path.

Current rules:

- A project is a container. Width, height, fps, duration, and background live on compositions only.
- File -> Composition Settings edits the default/root composition through `updateCompositionSettings`.
- New Project creates its root/default composition from submitted `EngineCompositionSettings` and opens it.
- New Composition asks for settings first, creates the composition, then opens it.
- Basic FPS is the user-friendly field. Advanced FPS exposes exact `fpsNumerator` and `fpsDenominator`.
- Keep Basic and Advanced FPS fields synchronized. Submitting must preserve exact Advanced values such as `24000/1001`.
- New compositions default to transparent background `(0, 0, 0, 0)` unless the caller intentionally supplies another color.

## Timeline Input And Zoom

The current timeline is split into:

- `TrackNamesPanel`: layer table, search, layer rows, column resize, inline rename, layer selection.
- `TimelineArea` / `TimelineScroller`: track grid, ruler, playhead, scrub surface, exposure/layer ranges.
- `TimelineZoomNavigator`: top visible-range navigator above the ruler.
- `TimelineFooterBar`: footer scrollbar plus mountain-style scale control.
- `timeline_zoom_geometry.dart`: shared math for visible frame ranges, pixels-per-frame conversion, scroll offsets, scrollbar geometry, and cursor-anchored zoom.

Rules:

- Put timeline zoom/scroll calculations in `timeline_zoom_geometry.dart` and test them there. Widget code should wire input and controllers, not invent separate math.
- The top navigator and footer controls both represent the same visible frame range. Keep them visually and mathematically synchronized.
- Ctrl+wheel zoom is cursor-anchored across the whole timeline panel, including layer names. It uses `PointerSignalResolver` to consume the wheel event so nested scroll views do not also scroll.
- Do not apply zoom now and scroll-correct on a later frame unless there is no synchronous alternative. Delayed correction causes visible jitter and can revive stale scroll bounds.
- Timeline scrub/playhead dragging lives in `TimelineScrubSurface`. Top navigator dragging must not scrub the playhead.
- Layer-name vertical scroll and track vertical scroll are synchronized by `TimelinePanel`; do not add independent unsynchronized scroll controllers.
- Horizontal timeline scrollbar is custom UI in the footer. Do not reintroduce `RawScrollbar` for the horizontal timeline path.

## Editor Hotkeys

AnimationAPP has an editor-wide hotkey system. Do not add one-off keyboard handlers for actions that should be reusable, rebindable, or scoped by editor window.

Current hotkey files:

```text
lib/features/editor_shell/
  application/editor_hotkey_controller.dart
  application/hotkey_preferences_store.dart
  domain/hotkey_models.dart
  application/active_editor_window_controller.dart
```

Use this path for new keyboard commands:

1. Add a `HotkeyCommandId` and default binding in `hotkey_models.dart`.
2. Add an INI name for persistence/rebinding.
3. Route execution in `EditorHotkeyController` to the existing feature controller or service.
4. If the command belongs to timeline, viewport, toolbar, media, fx, properties, or tools, gate it through `activeEditorWindowControllerProvider`.
5. Add tests for parsing/default merge behavior when the model changes, and widget/controller tests for dispatch behavior.

Hotkey rules:

- Global hotkeys belong at the editor shell focus boundary, not inside random panels.
- Scoped hotkeys must check the active editor window. Duplicate bindings are allowed when their scopes cannot conflict.
- Hotkeys must not fire while editable text fields have focus. Preserve the text-input guard when touching dispatch logic.
- Destructive commands such as delete must be scoped to the intended active window.
- User overrides live in `keybindings.ini`; on Windows this is `%APPDATA%\AnimationAPP\keybindings.ini`, with app-support fallback on other platforms.
- Missing or partially invalid keybinding files should recover as much as possible, merge with defaults, and re-save a canonical file.
- Widgets may still use local `KeyboardListener` handling for immediate low-level interaction state such as viewport pan/session keys, but editor commands should go through the hotkey controller.

## Timeline and Editor Performance

Timeline, viewport, toolbar, and graph/editor panels will become high-rebuild-pressure areas.

Agents should:

- Use `.select(...)`.
- Split widgets by region.
- Put watches at the lowest widget that needs the selected value.
- Keep transient interaction state local.
- Keep expensive calculations out of `build()`.
- Cache derived state in controllers/services when appropriate.
- Avoid rebuilding entire panels on tiny state changes.
- Avoid synchronous file/native work from UI callbacks.
- Treat "debug repaint rainbow lights up the whole editor" and `debugPrintRebuildDirtyWidgets` showing unrelated panels as bugs to investigate.
- Add targeted rebuild tests for regressions in toolbar, properties, timeline, viewport chrome, and dock/tab UI.

## Validation

Run when available:

```bash
flutter analyze
dart run build_runner build --delete-conflicting-outputs
flutter test -r compact
```

For targeted work, run the closest feature tests under `test/features/<feature>/`.

For rebuild-sensitive work, add or run a widget test that captures `debugPrintRebuildDirtyWidgets` and asserts unrelated widgets do not rebuild. Example scenarios:

- Toolbar hover must not rebuild properties/timeline/viewport panels.
- Color picker drag must not write shared toolbar or brush providers.
- A committed brush setting must rebuild only the relevant control/subsection and any intentional synced leaf.

If tools cannot be run, say so clearly.

## Post-Implementation Simplification Check

After each implementation phase, check:

- Did this add fewer lines than it removed? If not, is the extra code buying real safety or testability?
- Did I create a new layer that only forwards calls? Inline it.
- Did I add a generic helper before proving repeated code exists? Delete or narrow it.
- Did I search for an existing widget/helper/logic path before adding a new local one?
- If similar code already existed elsewhere, did I reuse it or collapse both call sites to one canonical implementation?
- Did I leave dead menu items, fake actions, placeholder models, or unused providers? Remove them.
- Did any domain file import `shadcn_flutter`, `flutter/widgets.dart`, or another UI package without a strong reason?
- Did any presentation file directly mutate another feature's controller?
- Did async errors become visible to controllers/tests?
- Did tests assert behavior, failure paths, and ownership boundaries?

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
- Silent fallback parsing for bridge payloads without surfacing diagnostics.
- Placeholder features that make menus/models look complete when behavior is missing.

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
- Smaller or more focused than what it replaced.
- Honest about errors instead of pretending failures did not happen.
