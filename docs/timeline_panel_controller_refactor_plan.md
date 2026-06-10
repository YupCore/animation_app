# Timeline Panel Controller Refactor Plan

Target file:

```text
lib/features/timeline/application/timeline_panel_controller.dart
```

Current observed size: about 4.2k LoC.

Primary goal:

```text
Keep behavior identical, reduce timeline_panel_controller.dart below 2k LoC first, then below ~1k if follow-up dedupe phases are completed.
```

Secondary goal:

```text
Make the work safe for agents by splitting into small scopes that can be reviewed and tested independently.
```

---

## 0. Non-negotiable constraints

### Do not split the provider first

Keep this public provider stable:

```dart
timelinePanelControllerProvider
```

Reason: the controller is called from timeline presentation, hotkeys, viewport, transform UI, graph controller, media panel, tests, and editor shell code. Splitting provider/state first would create a call-site migration mess.

### Do not touch generated code

Do not manually edit:

```text
lib/features/timeline/application/timeline_panel_controller.g.dart
lib/features/timeline/application/timeline_graph_controller.g.dart
```

Regenerate only if the source annotation/provider declaration changes. This refactor should not need that.

### Do not rename public methods in the first pass

Many methods that look removable are live public API. Before deleting or renaming any public method, run whole-repo grep.

Examples that are live:

```dart
togglePlayback()
revealAnimatedPropertiesForActiveLayer()
jumpToPreviousKeyframe()
jumpToNextKeyframe()
stepActiveFrame()
moveActiveLayerVisual()
createBlankFrameAtActiveFrame()
copySelectedCels()
pasteCelsAtActiveFrame()
deleteSelection()
toggleActiveLayerVisibility()
openPrecomposeDialog()
syncTransformToolTargetForActiveLayer()
commitExternalLayerTransform()
commitExternalCelTransform()
setTransformTarget()
applyLayerTransform()
setLayerProperties()
previewCelTransform()
setCelTransform()
refreshTimelineSnapshot()
setErrorMessage()
```

### Do not mix mechanical extraction with logic changes

Phase 1 must be a split-only refactor. No behavior changes, no “cleanup while here”, no API changes.

---

## 1. Source observations from live repo

These are the observations this plan is based on.

```text
docs/index.md
```

The live repo currently lists:

```text
lib/features/timeline/application/ (1)
  timeline_panel_controller.dart
```

So the application split folders/files do not already exist. Agents must create them.

```text
lib/features/timeline/application/timeline_panel_controller.dart
```

Current file owns these unrelated responsibilities:

```text
- provider lifecycle and presentation-event subscription
- timeline refresh and snapshot reconciliation
- layer creation/deletion/rename/move/select/visibility/precompose
- playback/scrub/native preview synchronization
- timeline zoom/view mode
- raster cel commands, copy/paste/move/delete, exposure options
- keyframe animation toggles and graph-channel snapshot restore
- layer and cel transform commits/previews
- onion skin settings
- native undo-token disposal
- several pure helper algorithms
```

```text
lib/features/timeline/application/timeline_graph_controller.dart
```

There is duplicated channel snapshot IO between graph controller and panel controller. The graph controller already has `TimelineGraphChannelSnapshot`, `_captureSnapshotsForProperties`, and `_applyChannelSnapshots`. The panel controller has parallel private versions: `_TimelineChannelSnapshot`, `_TimelineChannelAddress`, `_TimelineTangentWrite`, `_captureSnapshotsForProperties`, `_capturePropertyChannelSnapshots`, `_applyChannelSnapshots`.

```text
lib/features/timeline/domain/timeline_transform_scope.dart
```

There is already reusable transform-scope logic:

```dart
timelineActiveLayerForComposition(...)
timelineActiveLayerAcceptsBrushInput(...)
timelineActiveLayerAcceptsTransform(...)
timelineActiveDrawingId(...)
timelineActiveArtworkTransformAvailable(...)
```

Do not duplicate these again. The panel controller currently has overlapping active drawing/target logic.

```text
test/features/timeline/application/timeline_panel_controller_test.dart
```

The controller has wide coverage: refresh, keyframes, graph edits, playback/scrub, cels, transforms, layer frame ranges, and undo/redo. Keep this test file as the baseline safety net, but add smaller domain tests as helper algorithms are extracted.

---

## 2. Proposed final file layout

Create these files gradually. Do not create all at once unless the phase explicitly needs them.

```text
lib/features/timeline/application/
  timeline_panel_controller.dart
  timeline_panel_refresh_actions.dart
  timeline_panel_layer_actions.dart
  timeline_panel_transform_actions.dart
  timeline_panel_onion_actions.dart

  playback/
    timeline_panel_playback_actions.dart

  raster_cels/
    timeline_panel_raster_cel_actions.dart

  keyframes/
    timeline_panel_keyframe_actions.dart
    timeline_channel_snapshot_io.dart

  history/
    timeline_native_undo_token_history.dart

lib/features/timeline/domain/
  timeline_cel_editing.dart
  timeline_transform_editing.dart
  timeline_onion_skin_editing.dart
  timeline_layer_queries.dart
```

Expected final sizes after all phases:

```text
timeline_panel_controller.dart                       700-1200 LoC
timeline_panel_layer_actions.dart                    600-850 LoC
raster_cels/timeline_panel_raster_cel_actions.dart   500-750 LoC
keyframes/timeline_panel_keyframe_actions.dart       400-650 LoC
timeline_panel_transform_actions.dart                450-700 LoC
playback/timeline_panel_playback_actions.dart        350-500 LoC
timeline_panel_refresh_actions.dart                  250-400 LoC
timeline_panel_onion_actions.dart                    100-180 LoC
```

The largest *real* LoC reduction comes later from deduping graph snapshot IO and pure helper extraction. The first pass mostly makes the file survivable.

---

## 3. Phase tracker

| Phase | Scope | Status | Agent owner | Main file target | Risk |
|---|---|---:|---|---:|---|
| P0 | Baseline and call-site inventory | [ ] |  | 4224 LoC | Low |
| P1 | Split-only `part` files | [ ] |  | `< 2000 LoC` | Low |
| P2 | Public API/call-site hardening | [ ] |  | `< 1900 LoC` | Low |
| P3 | Shared graph channel snapshot IO | [ ] |  | `< 1700 LoC` | Medium |
| P4 | Pure raster cel editing helpers | [ ] |  | `< 1450 LoC` | Medium |
| P5 | Transform helper extraction | [ ] |  | `< 1250 LoC` | Medium |
| P6 | Onion settings helper extraction | [ ] |  | `< 1150 LoC` | Low |
| P7 | Native undo-token/history helpers | [ ] |  | `< 1050 LoC` | Medium |
| P8 | Layer creation/selection dedupe | [ ] |  | `< 1000 LoC` | Medium |
| P9 | Optional playback driver | [ ] |  | `< 900 LoC` | High |

---

## 4. Validation commands

Run these after every phase.

```bash
dart format lib/features/timeline test/features/timeline
flutter analyze
flutter test test/features/timeline/application/timeline_panel_controller_test.dart
flutter test test/features/timeline/presentation/timeline_panel_widget_test.dart
flutter test test/features/timeline/domain
```

Also run these when the phase touches relevant areas:

```bash
flutter test test/features/editor_shell/application/editor_hotkey_controller_test.dart
flutter test test/features/viewport/presentation/viewport_panel_widget_test.dart
flutter test test/features/right_panel/presentation/right_sidebar_properties_widget_test.dart
flutter test test/features/right_panel/presentation/right_media_panel_widget_test.dart
```

If time is limited, the minimum gate is:

```bash
flutter analyze
flutter test test/features/timeline/application/timeline_panel_controller_test.dart
```

---

## 5. Phase P0 — Baseline and inventory

### Goal

Freeze the current behavior and produce a call-site map before agents touch the file.

### Tasks

- [ ] Run:

```bash
wc -l lib/features/timeline/application/timeline_panel_controller.dart
```

- [ ] Run:

```bash
git grep -n "timelinePanelControllerProvider.notifier"
git grep -n "read(timelinePanelControllerProvider"
git grep -n "watch(timelinePanelControllerProvider"
```

- [ ] Save the output into a temporary working note, not necessarily committed:

```text
docs/refactor_notes/timeline_panel_controller_call_sites.md
```

- [ ] Run baseline tests from section 4.
- [ ] Confirm the current controller has only this part directive:

```dart
part 'timeline_panel_controller.g.dart';
```

### Exit criteria

- [ ] Call-site map exists.
- [ ] Agent has identified which public methods are externally called.

---

## 6. Phase P1 — Mechanical split with `part` files

### Goal

Reduce `timeline_panel_controller.dart` below 2k LoC with no behavior changes.

### Key rule

This phase is split-only. If an agent sees a bug, note it for later. Do not fix it here unless the code does not compile after moving.

### Add part declarations

In `timeline_panel_controller.dart`, immediately after:

```dart
part 'timeline_panel_controller.g.dart';
```

add:

```dart
part 'timeline_panel_refresh_actions.dart';
part 'timeline_panel_layer_actions.dart';
part 'playback/timeline_panel_playback_actions.dart';
part 'raster_cels/timeline_panel_raster_cel_actions.dart';
part 'keyframes/timeline_panel_keyframe_actions.dart';
part 'timeline_panel_transform_actions.dart';
part 'timeline_panel_onion_actions.dart';
```

Use extension blocks in part files:

```dart
part of 'timeline_panel_controller.dart';

extension TimelinePanelLayerActions on TimelinePanelController {
  // moved methods
}
```

For subdirectories:

```dart
part of '../timeline_panel_controller.dart';

extension TimelinePanelPlaybackActions on TimelinePanelController {
  // moved methods
}
```

### Suggested move map

Keep in `timeline_panel_controller.dart`:

```dart
imports
part declarations
_playbackTraceEnabled / debugSetPlaybackTraceEnabled / _envTruthy
TimelinePanelController fields
build()
_selectionState getter
possibly refreshActiveCompositionLayers()
possibly applyActiveCompositionLayers()
possibly clearLayers()
```

Move to `timeline_panel_layer_actions.dart`:

```dart
createRasterLayerAndEditName()
canCreateCompositionLayerFromMedia()
createCompositionLayerFromMedia()
renameLayer()
applyLayerName()
setLayerLabelSlot()
applyLayerLabelSlots()
deleteLayer()
deleteActiveLayer()
clearActiveLayer()
moveActiveLayerVisual()
moveLayerToIndex()
applyLayerMoveToIndex()
consumeInlineRenameRequest()
selectLayer()
toggleLayerMultiSelection()
selectLayerRangeTo()
openPrecomposeDialog()
closePrecomposeDialog()
precomposeSelectedLayers()
toggleLayerVisibility()
applyLayerVisibility()
toggleActiveLayerVisibility()
toggleLayerExpanded()
setViewMode()
_defaultLabelSlot()
_activeCompositionIdForLayer()
_layerById()
```

Move to `playback/timeline_panel_playback_actions.dart`:

```dart
setActiveFrame()
beginScrub()
scrubToFrame()
endScrub()
stepActiveFrame()
setPlaybackActive()
togglePlayback()
_commitActiveFrame()
_sendActiveFrameToEngine()
_requestPreviewFrameFromEngine()
_pumpScrubCommit()
_resumePlaybackAfterScrubIfIdle()
_syncNativePlaybackWithState()
_startNativePlayback()
_stopNativePlayback()
_handlePresentationEvent()
```

Move to `raster_cels/timeline_panel_raster_cel_actions.dart`:

```dart
createBlankFrameAtActiveFrame()
duplicateDrawingAtActiveFrame()
createFrameReferenceAt()
createFrameReferenceAtActiveFrame()
insertHoldFrameAtActiveFrame()
clearExposureAtActiveFrame()
deleteSelection()
selectCel()
copySelectedCels()
pasteCelsAtActiveFrame()
deleteSelectedCels()
moveSelectedCelsBy()
_runUndoableRasterCelBatchEdit()
setExposureCreationMode()
setFixedExposureLength()
resizeRasterExposureFrameRange()
_runUndoableActiveRasterFrameCommand()
_setActiveRasterExposureOptions()
applyRasterExposureOptions()
_resolveActiveDrawingIdFromState()
_clearSelectedCels()
_applyActiveRasterExposureOptions()
_effectiveCelSelection()
_sortCelsForTimeline()
_clipboardAnchorLayerId()
_buildPasteSpans()
_buildMoveSpans()
_deleteSpansForSelections()
_moveFrameDeltas()
_nearbyFrameDeltas()
_buildTargetSpans()
_celTargetsFit()
_layerIndexOf()
_layerAtIndex()
```

Move to `keyframes/timeline_panel_keyframe_actions.dart`:

```dart
revealAnimatedPropertiesForActiveLayer()
togglePropertyAnimationForLayer()
toggleAnimatedPropertyForLayer()
toggleSelectedPropertyKeyAtCurrentFrame()
togglePropertyKeyAtCurrentFrame()
jumpToPreviousKeyframe()
jumpToNextKeyframe()
jumpToPropertyKeyframe()
_keyframeSelectionsAtFrame()
_resolveGraphChannelForProperty()
_graphChannelExistsInState()
_captureSnapshotsForProperties()
_capturePropertyChannelSnapshots()
_applyChannelSnapshots()
_jumpToAdjacentKeyframe()
_propertyComponentValueAtActiveFrame()
_TimelineChannelSnapshot
_TimelineChannelAddress
_TimelineTangentWrite
_adjacentFrame()
```

Move to `timeline_panel_transform_actions.dart`:

```dart
setLayerProperties()
setTransformTarget()
syncTransformToolTargetForActiveLayer()
_recordLayerPropertiesChange()
_recordActiveCelTransformChange()
commitExternalLayerTransform()
commitExternalCelTransform()
applyCelTransform()
previewCelTransform()
setCelTransform()
applyLayerTransform()
resetActiveLayerProperties()
resetLayerProperties()
setActiveLayerFrameRange()
setLayerFrameRange()
applyLayerFrameRange()
_timelineCelTransformFromEngineTransform()
_normalizeLayerProperties()
_normalizeCelTransform()
_defaultLayerProperties()
_canTargetActiveCelFromState()
_hasLoadedActiveCelTransformForState()
_viewportTransformTarget()
_applyCelTransform()
_capitalizeOperation()
_defaultLayerAnchor()
_syncActiveSourceInstanceTransform()
```

Move to `timeline_panel_onion_actions.dart`:

```dart
openOnionSkinSettingsWindow()
closeOnionSkinSettingsWindow()
setOnionSkinEnabled()
setOnionSkinPreviousCount()
setOnionSkinNextCount()
setOnionSkinSampling()
applyOnionSkinSettings()
_setOnionSkinSettings()
applyOnionSkinSettingsSnapshot()
_normalizedRgba()
```

Move to `timeline_panel_refresh_actions.dart` if not kept in main:

```dart
refreshActiveCompositionLayers()
applyActiveCompositionLayers()
refreshTimelineSnapshot()
setErrorMessage()
clearSelectedCelsAndError()
_reconcileTimelineSubcontrollers()
clearLayers()
_refreshTimelineOnly()
_refreshLayersAndTimeline()
_animatedGroupsByLayerId()
_refreshLayersAndTimelineAfter()
_clampFrame()
_durationFramesFromLayers()
```

### Exit criteria

- [ ] `timeline_panel_controller.dart` is below 2k LoC.
- [ ] Public provider and public method names are unchanged.
- [ ] No generated files manually edited.
- [ ] Tests from section 4 pass.
- [ ] Git diff is mostly method moves.

---

## 7. Phase P2 — Public API/call-site hardening

### Goal

Prevent agents from deleting methods that look unused inside the timeline folder but are used by hotkeys, viewport, right panel, or graph controller.

### Tasks

- [ ] Add short comments above externally called public methods in part files.

Example:

```dart
// Called by editor hotkeys. Keep provider facade stable.
Future<void> stepActiveFrame(int delta) async { ... }
```

- [ ] Create optional reference doc:

```text
docs/refactor_notes/timeline_panel_controller_public_api.md
```

Group methods by owner:

```text
Hotkeys:
  togglePlayback
  revealAnimatedPropertiesForActiveLayer
  jumpToPreviousKeyframe
  jumpToNextKeyframe
  stepActiveFrame
  moveActiveLayerVisual
  createBlankFrameAtActiveFrame
  copySelectedCels
  pasteCelsAtActiveFrame
  deleteSelection
  toggleActiveLayerVisibility
  openPrecomposeDialog

Viewport:
  commitExternalLayerTransform
  commitExternalCelTransform

Right panel transform UI:
  setTransformTarget
  applyLayerTransform
  setLayerProperties
  previewCelTransform
  setCelTransform

Graph controller:
  refreshTimelineSnapshot
  setErrorMessage

Media panel:
  createFrameReferenceAtActiveFrame / createFrameReferenceAt
```

### Exit criteria

- [ ] Call-site doc or inline comments exist.
- [ ] No public method is deleted.
- [ ] Tests pass.

---

## 8. Phase P3 — Shared graph channel snapshot IO

### Goal

Remove duplicated channel snapshot restore logic between panel controller and graph controller.

### Current problem

The panel controller has private versions:

```dart
_TimelineChannelSnapshot
_TimelineChannelAddress
_TimelineTangentWrite
_captureSnapshotsForProperties()
_capturePropertyChannelSnapshots()
_applyChannelSnapshots()
```

The graph controller already has the public-ish domain type:

```dart
TimelineGraphChannelSnapshot
```

and similar private capture/apply logic.

### New file

Create:

```text
lib/features/timeline/application/keyframes/timeline_channel_snapshot_io.dart
```

Suggested API:

```dart
class TimelineChannelSnapshotIo {
  const TimelineChannelSnapshotIo({
    required this.engine,
    required this.readGroupsByLayerId,
    required this.refreshTimeline,
  });

  final EngineService engine;
  final Map<int, List<EngineAnimatedPropertyGroupSnapshot>> Function()
      readGroupsByLayerId;
  final Future<void> Function(int compositionId) refreshTimeline;

  List<TimelineGraphChannelSnapshot> captureProperties(
    Iterable<TimelineAnimatedPropertySelection> selections,
  );

  List<TimelineGraphChannelSnapshot> captureProperty({
    required int layerId,
    required TimelineAnimatedPropertyId propertyId,
  });

  Future<void> apply({
    required int compositionId,
    required List<TimelineGraphChannelSnapshot> desired,
    required Set<TimelineAnimatedPropertySelection> touchedProperties,
  });
}
```

Alternative simpler API:

```dart
List<TimelineGraphChannelSnapshot> captureTimelineChannelSnapshots(...)

Future<void> applyTimelineChannelSnapshots(...)
```

Either is acceptable. Prefer the class if it makes dependency passing cleaner.

### Required changes

- [ ] Panel keyframe actions should use `TimelineGraphChannelSnapshot`.
- [ ] Graph controller should use the same shared snapshot IO.
- [ ] Delete panel-private `_TimelineChannelSnapshot`.
- [ ] Delete panel-private `_TimelineChannelAddress`.
- [ ] Replace `_TimelineTangentWrite` with a shared record typedef or small shared value class.

Suggested record:

```dart
typedef TimelineTangentWrite = ({
  EngineAnimationTangentMode inTangentMode,
  EngineAnimationTangentMode outTangentMode,
  double inTangentSlope,
  double outTangentSlope,
});
```

### Risk

Medium. This touches undo/redo of keyframes, interpolation, tangents, and graph writes.

### Tests to run

```bash
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "togglePropertyAnimationForLayer and current-frame key toggles round-trip with undo"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "toggleAnimatedPropertyForLayer disables effect channel and undo restores"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "selected keyframes can move copy paste and delete as one property selection"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "graph presets and tangent edits update interpolation metadata"
```

Then run the full timeline controller test file.

### Exit criteria

- [ ] Both controllers use the same snapshot IO implementation.
- [ ] Panel-private snapshot/address classes are gone.
- [ ] Keyframe undo/redo tests pass.
- [ ] Graph interpolation/tangent tests pass.

---

## 9. Phase P4 — Pure raster cel editing helpers

### Goal

Move pure cel selection/paste/move/delete math out of controller and test it directly.

### New file

```text
lib/features/timeline/domain/timeline_cel_editing.dart
```

Move and make pure:

```dart
effectiveTimelineCelSelection(...)
sortTimelineCels(...)
timelineCelClipboardAnchorLayerId(...)
buildTimelinePasteSpans(...)
buildTimelineMoveSpans(...)
buildTimelineDeleteSpans(...)
moveFrameDeltas(...)
nearbyFrameDeltas(...)
buildTimelineTargetSpans(...)
timelineCelTargetsFit(...)
timelineLayerIndexOf(...)
timelineLayerAtIndex(...)
```

### Required API style

Do not read controller state inside these helpers. Pass all inputs explicitly.

Example:

```dart
List<EngineRasterCelEditSpan> buildTimelinePasteSpans({
  required List<TimelineCelSelection> clipboard,
  required int clipboardAnchorLayerId,
  required int activeLayerId,
  required int targetFrame,
  required int durationFrames,
  required List<EngineLayerSnapshot> layers,
  required Map<int, EngineRasterLayerTimelineSnapshot> timelinesByLayerId,
})
```

### Known micro-fix

This line is tautological in the current controller:

```dart
targetLayerId: moving ? targetLayer.id : targetLayer.id,
```

Replace with:

```dart
targetLayerId: targetLayer.id,
```

This is safe because both branches are identical.

### New tests

Create:

```text
test/features/timeline/domain/timeline_cel_editing_test.dart
```

Test at minimum:

- [ ] paste keeps relative layer/frame offsets from clipboard anchor
- [ ] paste searches nearby frames when initial target collides
- [ ] move ignores collision with its own moving source spans
- [ ] move refuses non-raster target layers
- [ ] move refuses out-of-layer frame range
- [ ] delete spans preserve source layer/start/length/payload
- [ ] sorting follows timeline layer order then start frame

### Risk

Medium. Collision behavior is easy to break and hard to notice visually.

### Exit criteria

- [ ] Controller cel action part delegates pure span math to domain helper.
- [ ] New domain tests pass.
- [ ] Existing cel copy/paste/move/delete tests pass.

---

## 10. Phase P5 — Transform helper extraction

### Goal

Reduce transform action complexity and reuse existing transform-scope helpers.

### Existing helper to reuse

```text
lib/features/timeline/domain/timeline_transform_scope.dart
```

Already has:

```dart
timelineActiveLayerForComposition(...)
timelineActiveLayerAcceptsBrushInput(...)
timelineActiveLayerAcceptsTransform(...)
timelineActiveDrawingId(...)
timelineActiveArtworkTransformAvailable(...)
```

### New file

```text
lib/features/timeline/domain/timeline_transform_editing.dart
```

Move pure helpers:

```dart
timelineCelTransformFromEngineTransform(...)
normalizeTimelineLayerProperties(...)
normalizeTimelineCelTransform(...)
defaultTimelineLayerPropertiesForLayer(...)
viewportTransformTargetForTimelineTarget(...)
capitalizeTimelineOperationLabel(...)
```

Be careful with `_defaultLayerAnchor(...)`: it reads project snapshot and composition dimensions. Either keep it in the controller action file or pass snapshot/compositions explicitly.

### Controller changes

- [ ] Replace `_resolveActiveDrawingIdFromState()` with `timelineActiveDrawingId(state)` where possible.
- [ ] Keep `commitExternalLayerTransform()` and `commitExternalCelTransform()` as public facade methods.
- [ ] Keep `setTransformTarget()` as public facade method.
- [ ] Do not import presentation/UI files into domain.
- [ ] Do not move `LayerTransformEditorValue` conversions into domain if it creates a UI dependency.

### Risk

Medium. Viewport drag commit depends on refresh + external commit behavior.

### Tests to run

```bash
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "setLayerProperties commits native command and refreshes state"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "applyLayerTransform preview sends native command without history"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "commitExternalLayerTransform records one history entry from native-updated layer state"
flutter test test/features/viewport/presentation/viewport_panel_widget_test.dart
flutter test test/features/right_panel/presentation/right_sidebar_properties_widget_test.dart
```

### Exit criteria

- [ ] Duplicate active drawing logic removed from controller.
- [ ] Transform normalization helpers are pure.
- [ ] External transform commit tests pass.
- [ ] Right panel transform UI tests pass.

---

## 11. Phase P6 — Onion skin helper extraction

### Goal

Move clamping and RGBA normalization out of the controller.

### New file

```text
lib/features/timeline/domain/timeline_onion_skin_editing.dart
```

Suggested API:

```dart
EngineOnionSkinSettingsSnapshot resolveTimelineOnionSkinSettings({
  required EngineOnionSkinSettingsSnapshot current,
  bool? enabled,
  int? previousCount,
  int? nextCount,
  EngineOnionSkinColorMode? colorMode,
  bool? opacityLevelsEnabled,
  double? opacityStart,
  double? opacityStep,
  List<double>? previousTintRgba,
  List<double>? nextTintRgba,
  EngineOnionSkinSampling? sampling,
})

List<double> normalizeTimelineRgba(
  List<double> rgba, {
  required List<double> fallback,
})
```

### New tests

Create:

```text
test/features/timeline/domain/timeline_onion_skin_editing_test.dart
```

Test:

- [ ] previous/next count clamp to `0..8`
- [ ] opacity values clamp to `0.0..1.0`
- [ ] invalid RGBA list falls back
- [ ] valid RGBA list is clamped and unmodifiable
- [ ] unspecified values preserve current settings

### Risk

Low.

### Exit criteria

- [ ] Controller onion action part calls pure resolver.
- [ ] New domain tests pass.
- [ ] Existing onion settings UI tests pass if present.

---

## 12. Phase P7 — Native undo-token/history helpers

### Goal

Remove repeated native undo-token release/dispose boilerplate.

### New file

```text
lib/features/timeline/application/history/timeline_native_undo_token_history.dart
```

Move:

```dart
_releaseNativeUndoTokenBestEffort(...)
```

into shared helper.

Suggested API:

```dart
void releaseNativeUndoTokenBestEffort(Ref ref, Uint8List? token);
```

Optional helper:

```dart
CallbackHistoryCommand nativeUndoTokenCommand({
  required String label,
  required Future<void> Function(Ref ref) undo,
  required Future<void> Function(Ref ref) redo,
  required Uint8List? Function() tokenForDispose,
})
```

Do not over-generalize. Current code has several different native undo patterns:

```text
- create/delete layer uses deleteLayerForUndo / restoreLayerFromUndoSnapshot
- raster frame/cel/exposure commands use undoFrameCreation / redoFrameCreation
- some commands invalidate projectFrameLibraryProvider
- some commands clear selection on undo/redo
```

### Tasks

- [ ] Move token release helper.
- [ ] Replace duplicated dispose blocks in:
  - layer creation
  - layer deletion
  - active raster frame command
  - raster cel batch edit
  - exposure range edit
- [ ] Only introduce higher-level helper if it reduces code without obscuring behavior.

### Risk

Medium. Token leaks or double-release bugs are possible.

### Tests to run

```bash
flutter test test/features/timeline/application/timeline_panel_controller_test.dart
```

Also inspect fake engine token-release assertions if present.

### Exit criteria

- [ ] All native undo token releases go through one helper.
- [ ] No duplicated inline try/catch release blocks remain in timeline panel action files.
- [ ] Undo/redo tests pass.

---

## 13. Phase P8 — Layer creation and selection dedupe

### Goal

Reduce repeated layer create/delete/select/refresh code after the split is already stable.

### Targets

Deduplicate:

```dart
createRasterLayerAndEditName()
createCompositionLayerFromMedia()
```

They both follow this shape:

```text
validate project/composition
native create layer
native set active layer
refresh layers/timeline
select/activate created layer
record undo/redo
```

Suggested private helper inside layer actions:

```dart
Future<int?> _createLayerWithUndo({
  required int compositionId,
  required String historyLabel,
  required String refreshAction,
  required Future<int> Function(EngineService engine, int compositionId) create,
  bool requestInlineRename = false,
})
```

Also consider small helpers:

```dart
EngineLayerSnapshot? _activeLayer()
bool _isLayerInActiveComposition(EngineLayerSnapshot layer)
void _clearTimelineSelection()
Future<bool> _refreshAfterLayerMutation(String action, int compositionId)
```

### Risk

Medium. Inline rename and undo snapshot behavior are easy to regress.

### Tests to run

```bash
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "applyActiveCompositionLayers clears inline rename across comps"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart
flutter test test/features/right_panel/presentation/right_media_panel_widget_test.dart
```

### Exit criteria

- [ ] Create raster layer and create composition layer share common implementation.
- [ ] Inline rename behavior preserved.
- [ ] Undo/redo behavior preserved.
- [ ] No public call sites changed.

---

## 14. Phase P9 — Optional playback driver

### Goal

Only do this after all previous phases. Playback/scrub is async and fragile.

### Current playback state

Fields in controller:

```dart
_presentationEventsSub
_engineService
_nativePlaybackCompositionId
_activeFrameCommitGeneration
_scrubActive
_scrubCommitInFlight
_resumePlaybackAfterScrub
_nativePlaybackStopFuture
_playbackResumeFrameGate
_queuedScrubFrame
_scrubRollbackFrame
```

Current methods:

```dart
setActiveFrame()
beginScrub()
scrubToFrame()
endScrub()
stepActiveFrame()
setPlaybackActive()
togglePlayback()
_commitActiveFrame()
_sendActiveFrameToEngine()
_requestPreviewFrameFromEngine()
_pumpScrubCommit()
_resumePlaybackAfterScrubIfIdle()
_syncNativePlaybackWithState()
_startNativePlayback()
_stopNativePlayback()
_handlePresentationEvent()
```

### First acceptable step

Keep them in:

```text
application/playback/timeline_panel_playback_actions.dart
```

Do not create a separate provider yet.

### Optional later driver

Only after tests are strong:

```dart
class TimelinePlaybackDriver {
  // owns native playback state machine
}
```

The controller would still be the public facade.

### Risk

High.

### Required tests

Run all playback/scrub tests, then the full controller test file:

```bash
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "setActiveFrame commits native scrub and updates state"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "setActiveFrame marks commit in flight until native scrub resolves"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "scrub coalesces preview requests to latest pending frame"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "scrub failure restores last committed frame"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "playback starts native pump and mirrors presentation events"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "presentation events do not drive frames after playback stops"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "scrubbing resumes prior playback and ignores stale playback publish"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart
```

### Exit criteria

- [ ] Playback behavior identical.
- [ ] Scrub latest-wins behavior preserved.
- [ ] Native playback stop/start gate preserved.
- [ ] Presentation events from stale compositions ignored.

---

## 15. Things that are safe to remove or simplify

### Safe tiny simplification

Current code:

```dart
targetLayerId: moving ? targetLayer.id : targetLayer.id,
```

Replace with:

```dart
targetLayerId: targetLayer.id,
```

### Remove only after P3

After shared graph snapshot IO lands, remove from panel controller:

```dart
_TimelineChannelSnapshot
_TimelineChannelAddress
_TimelineTangentWrite
```

Use:

```dart
TimelineGraphChannelSnapshot
TimelineGraphChannelAddress
TimelineTangentWrite // record typedef or shared value
```

### Do not remove without grep

These may look unused in the controller file, but are externally called:

```dart
moveActiveLayerVisual()
stepActiveFrame()
copySelectedCels()
pasteCelsAtActiveFrame()
deleteSelection()
toggleActiveLayerVisibility()
revealAnimatedPropertiesForActiveLayer()
jumpToPreviousKeyframe()
jumpToNextKeyframe()
syncTransformToolTargetForActiveLayer()
commitExternalLayerTransform()
commitExternalCelTransform()
previewCelTransform()
setCelTransform()
setActiveLayerFrameRange()
createFrameReferenceAtActiveFrame()
```

---

## 16. Suggested branch/PR slicing

Use small branches. Do not let one agent run the whole refactor in one pass.

```text
refactor/timeline-panel-p1-part-split
refactor/timeline-panel-p3-channel-snapshot-io
refactor/timeline-panel-p4-cel-domain-helpers
refactor/timeline-panel-p5-transform-helpers
refactor/timeline-panel-p6-onion-helpers
refactor/timeline-panel-p7-undo-token-helper
refactor/timeline-panel-p8-layer-dedupe
```

Recommended order:

```text
P0 -> P1 -> P2 -> P3 -> P4 -> P5 -> P6 -> P7 -> P8
```

Do not start P9 until everything else is stable.

## 17. Handoff checklist for every phase

Before coding:

- [ ] Read this plan.
- [ ] Read current `timeline_panel_controller.dart`.
- [ ] Read relevant adjacent files.
- [ ] Run grep for public methods touched in the phase.
- [ ] Run baseline test command if feasible.

During coding:

- [ ] Keep changes small.
- [ ] Do not rename public methods.
- [ ] Do not modify unrelated UI.
- [ ] Do not change generated files manually.
- [ ] Keep imports clean.

After coding:

- [ ] Run `dart format`.
- [ ] Run `flutter analyze`.
- [ ] Run phase-specific tests.
- [ ] Update this tracker if committed into repo.
- [ ] Mention any intentional behavior changes. There should usually be none.

---

## 18. Final target architecture

`TimelinePanelController` should end as a facade and state owner:

```dart
@Riverpod(keepAlive: true)
class TimelinePanelController extends _$TimelinePanelController {
  @override
  TimelinePanelState build() { ... }

  Future<void> refreshActiveCompositionLayers() async { ... }

  void applyActiveCompositionLayers(...) { ... }

  void clearLayers() { ... }

  TimelineSelectionState get _selectionState =>
      ref.read(timelineSelectionControllerProvider);
}
```

Implementation should live in action parts and domain helpers.

Graph editing should own graph-specific keyframe editing.

Pure algorithms should live in domain files with tests.

Native undo-token release should be centralized.

Playback should remain isolated until there is enough confidence to promote it into a separate driver.