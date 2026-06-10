# Timeline Graph Controller Refactor Plan

Target file:

```text
lib/features/timeline/application/timeline_graph_controller.dart
```

Current observed size: about 1.4k LoC.

This is a follow-up plan for after the `timeline_panel_controller.dart` refactor.

Primary goal:

```text
Keep graph behavior identical, reduce timeline_graph_controller.dart to a small provider/facade, and move graph-edit construction plus pure keyframe math into focused helpers with tests.
```

Expected target:

```text
timeline_graph_controller.dart: 300-500 LoC
```

Realistic net deletion:

```text
150-350 LoC
```

Most lines are real graph-edit behavior. The correct win is separation and testability, not blind deletion.

---

## 0. Preconditions

Before starting this plan, complete the relevant phases of the panel-controller plan:

```text
timeline_panel_controller_refactor_plan.md
```

Minimum required before this graph plan:

```text
Panel P1: mechanical split complete
Panel P3: shared graph channel snapshot IO complete
```

If Panel P3 is not complete, do this plan’s G2 phase before any deeper graph work.

---

## 1. Current responsibilities in `timeline_graph_controller.dart`

The graph controller currently mixes:

```text
- graph provider declarations
- active graph curve resolution
- graph view/focus/visibility state
- graph state reconciliation
- public graph edit facade methods
- add-key-at-playhead behavior
- keyframe clipboard creation
- operation-to-write-batch construction
- native keyframe writeback
- undo/redo command recording
- channel snapshot capture/clone/writeback
- interpolation preset math
- interpolation mode mutation
- tangent mutation
- paste translation
- selection/focus restoration
- small layer/property lookup helpers
```

That is too much for one application controller, but it is smaller and less chaotic than `timeline_panel_controller.dart`.

---

## 2. Public API that must stay stable initially

Do not rename or delete these public/top-level APIs in the first pass:

```dart
timelineGraphCurveStyleResolverProvider
timelineActiveGraphCurveProvider
resolveTimelineActiveGraphCurve(...)

TimelineGraphController.setGraphViewState(...)
TimelineGraphController.setFocusedCurve(...)
TimelineGraphController.setCurveVisibility(...)
TimelineGraphController.revealAllCurves()
TimelineGraphController.reconcileState()
TimelineGraphController.applyGraphPreset(...)
TimelineGraphController.addKeyframeAtPlayhead()
TimelineGraphController.copySelectedKeyframesToClipboard()
TimelineGraphController.buildClipboardFromSelection(...)
TimelineGraphController.applyGraphEdit(...)
```

Known live call sites include graph toolbar, graph editor, graph panels, tracks view, selection controller, panel controller, context menu, and tests.

---

## 3. Reuse from panel refactor

### Shared channel snapshot/writeback

The panel refactor should create something equivalent to:

```text
lib/features/timeline/application/keyframes/timeline_channel_snapshot_io.dart
```

The graph refactor should use that. Do not keep a separate graph-local `_applyChannelSnapshots`.

Current duplicate logic includes:

```dart
_applyChannelSnapshots(...)
_captureSnapshotsForProperties(...)
_capturePropertyChannelSnapshots(...)
_cloneChannelSnapshots(...)
_copyKeyframe(...)
_TimelineTangentWrite
```

After shared IO:

```text
TimelineGraphController should not know how to individually call:
- deletePropertyKeyframes
- setPropertyKeyframe
- setKeyframeInterpolation
- setKeyframeTangents
```

It should request writeback through a shared writer.

### Existing domain types

Reuse these types. Do not duplicate them:

```dart
TimelineGraphWriteBatch
TimelineGraphChannelSnapshot
TimelineGraphEditTransaction
TimelineGraphEditOperation
TimelineGraphMoveOperation
TimelineGraphInterpolationPresetOperation
TimelineGraphInterpolationModeOperation
TimelineGraphTangentWriteOperation
TimelineGraphDeleteOperation
TimelineGraphPasteOperation
```

They already live in:

```text
lib/features/timeline/domain/timeline_graph_edit.dart
```

### Avoid bloating `timeline_virtualization.dart`

`timeline_virtualization.dart` already owns many timeline row/property types and `timelineEvaluateChannelValueAtFrame(...)`. Do not dump more graph-edit math into it. Create graph-specific domain files instead.

---

## 4. Proposed final file layout

```text
lib/features/timeline/application/
  timeline_graph_controller.dart
  timeline_graph_view_actions.dart

  keyframes/
    timeline_graph_edit_actions.dart
    timeline_graph_batch_builder.dart
    timeline_channel_snapshot_io.dart        # from panel refactor / shared

lib/features/timeline/domain/
  timeline_graph_focus.dart
  timeline_graph_keyframe_editing.dart
  timeline_graph_clipboard.dart
```

Optional later:

```text
lib/features/timeline/application/keyframes/timeline_graph_write_commit.dart
```

Only add this if commit/undo logic still feels too large after batch builder extraction.

---

## 5. Phase tracker

| Phase | Scope | Status | Agent owner | Main file target | Risk |
|---|---|---:|---|---:|---|
| G0 | Baseline and call-site inventory | [ ] |  | ~1412 LoC | Low |
| G1 | Split-only `part` files | [ ] |  | `< 900 LoC` | Low |
| G2 | Adopt shared channel snapshot IO | [ ] |  | `< 800 LoC` | Medium |
| G3 | Extract pure keyframe math | [ ] |  | `< 650 LoC` | Medium |
| G4 | Extract graph clipboard helpers | [ ] |  | `< 600 LoC` | Low |
| G5 | Extract batch builder | [ ] |  | `< 450 LoC` | Medium/High |
| G6 | Extract focus/reconcile helpers | [ ] |  | `< 400 LoC` | Low/Medium |
| G7 | Optional graph controller tests | [ ] |  | n/a | Medium |

---

## 6. Validation commands

Run before and after each phase:

```bash
dart format lib/features/timeline test/features/timeline
flutter analyze
flutter test test/features/timeline/application/timeline_panel_controller_test.dart
flutter test test/features/timeline/presentation/timeline_panel_widget_test.dart
```

Run graph-specific UI tests if they exist in your branch:

```bash
flutter test test/features/timeline/presentation/timeline_graph_scroll_test.dart
```

Recommended new domain tests after G3/G4/G5:

```bash
flutter test test/features/timeline/domain/timeline_graph_keyframe_editing_test.dart
flutter test test/features/timeline/domain/timeline_graph_clipboard_test.dart
flutter test test/features/timeline/domain/timeline_graph_batch_builder_test.dart
```

If those files do not exist yet, create them in the corresponding phases.

---

## 7. Phase G0 — Baseline and call-site inventory

### Goal

Freeze current behavior and identify public API consumers.

### Tasks

- [ ] Run:

```bash
wc -l lib/features/timeline/application/timeline_graph_controller.dart
```

- [ ] Run:

```bash
git grep -n "timelineGraphControllerProvider.notifier"
git grep -n "timelineActiveGraphCurveProvider"
git grep -n "resolveTimelineActiveGraphCurve"
git grep -n "TimelineGraphEditTransaction"
git grep -n "applyGraphEdit"
git grep -n "addKeyframeAtPlayhead"
git grep -n "applyGraphPreset"
```

- [ ] Save temporary notes:

```text
docs/refactor_notes/timeline_graph_controller_call_sites.md
```

- [ ] Run validation tests.

### Exit criteria

- [ ] Baseline tests pass.
- [ ] Call-site map exists.
- [ ] Agent has confirmed public methods to preserve.

---

## 8. Phase G1 — Mechanical `part` split

### Goal

Make the file manageable without behavior changes.

### Key rule

Split only. Do not extract pure helpers yet. Do not “fix” graph behavior in this phase.

### Add part declarations

In `timeline_graph_controller.dart`, after:

```dart
part 'timeline_graph_controller.g.dart';
```

add:

```dart
part 'timeline_graph_view_actions.dart';
part 'keyframes/timeline_graph_edit_actions.dart';
part 'keyframes/timeline_graph_batch_builders.dart';
part 'keyframes/timeline_graph_channel_actions.dart';
part 'keyframes/timeline_graph_clipboard_actions.dart';
```

Use extension parts:

```dart
part of 'timeline_graph_controller.dart';

extension TimelineGraphViewActions on TimelineGraphController {
  // moved methods
}
```

For subdirectories:

```dart
part of '../timeline_graph_controller.dart';

extension TimelineGraphEditActions on TimelineGraphController {
  // moved methods
}
```

### Suggested move map

Keep in `timeline_graph_controller.dart`:

```dart
imports
part declarations
timelineGraphCurveStyleResolverProvider
timelineActiveGraphCurveProvider
resolveTimelineActiveGraphCurve(...) // move later, not during G1
class TimelineGraphController {
  build()
  _document getter
  _selection getter
}
```

Move to `timeline_graph_view_actions.dart`:

```dart
setGraphViewState()
setFocusedCurve()
setCurveVisibility()
revealAllCurves()
reconcileState()
_reconcileGraphState()
_resolveFocusAfterEdit()
```

Move to `keyframes/timeline_graph_edit_actions.dart`:

```dart
applyGraphPreset()
addKeyframeAtPlayhead()
applyGraphEdit()
_commitWriteBatch()
```

Move to `keyframes/timeline_graph_batch_builders.dart`:

```dart
_buildMoveBatch()
_buildInterpolationPresetBatch()
_buildInterpolationModeBatch()
_buildTangentWriteBatch()
_buildDeleteBatch()
_buildPasteBatch()
_TimelineClipboardWrite
```

Move to `keyframes/timeline_graph_channel_actions.dart`:

```dart
_applyChannelSnapshots()
_captureSnapshotsForProperties()
_capturePropertyChannelSnapshots()
_cloneChannelSnapshots()
_copyKeyframe()
_channelKeyframesValid()
_TimelineTangentWrite
```

Move to `keyframes/timeline_graph_clipboard_actions.dart`:

```dart
copySelectedKeyframesToClipboard()
buildClipboardFromSelection()
_clipboardFromSelectedKeyframes()
_captureSelectedKeyChannelSnapshots()
_selectedKeyframesByProperty()
_selectionAnchorFrom()
_graphPropertiesFromKeyframeSelections()
_shiftSelectionAnchor()
_layerById()
```

### Exit criteria

- [ ] `timeline_graph_controller.dart` is below 900 LoC.
- [ ] No public API renamed.
- [ ] No generated files manually edited.
- [ ] Tests pass.
- [ ] Diff is mostly method moves.

---

## 9. Phase G2 — Adopt shared channel snapshot IO

### Goal

Remove graph-local native writeback/capture logic and use the shared helper created during the panel refactor.

### Current graph-local code to replace

```dart
_applyChannelSnapshots(...)
_captureSnapshotsForProperties(...)
_capturePropertyChannelSnapshots(...)
_TimelineTangentWrite
```

Partially keep or move:

```dart
_cloneChannelSnapshots(...)
_copyKeyframe(...)
```

Those are useful for pure edit builders, but should probably live in domain after G3.

### Expected shared helper

Prefer an API similar to:

```dart
final io = TimelineChannelSnapshotIo(
  engine: ref.read(engineServiceProvider.notifier),
  readGroupsByLayerId: () =>
      ref.read(timelinePanelControllerProvider).animatedPropertyGroupsByLayerId,
  refreshTimeline: (compositionId) => ref
      .read(timelinePanelControllerProvider.notifier)
      .refreshTimelineSnapshot(compositionId),
);

final before = io.captureProperties(batch.touchedProperties);
await io.apply(
  compositionId: compositionId,
  desired: batch.desired,
  touchedProperties: batch.touchedProperties,
);
```

### Required changes

- [ ] Graph `_commitWriteBatch` uses shared IO for capture/apply.
- [ ] `addKeyframeAtPlayhead` and batch builders use shared IO capture or a thin wrapper.
- [ ] Remove graph-local `_applyChannelSnapshots`.
- [ ] Remove graph-local `_captureSnapshotsForProperties`.
- [ ] Remove graph-local `_capturePropertyChannelSnapshots`.
- [ ] Remove `_TimelineTangentWrite`.
- [ ] Confirm panel controller and graph controller use identical writeback behavior.

### Risk

Medium. This affects keyframe graph edits, undo/redo, interpolation, tangents, paste, and delete.

### Tests

```bash
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "selected keyframes can move copy paste and delete as one property selection"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart --plain-name "graph presets and tangent edits update interpolation metadata"
flutter test test/features/timeline/application/timeline_panel_controller_test.dart
```

### Exit criteria

- [ ] No graph-local native keyframe writeback code remains.
- [ ] Graph and panel share channel snapshot/writeback implementation.
- [ ] Graph edit undo/redo tests pass.

---

## 10. Phase G3 — Extract pure keyframe math

### Goal

Move mutation of keyframe lists into a domain helper with direct tests.

### New file

```text
lib/features/timeline/domain/timeline_graph_keyframe_editing.dart
```

Move/convert:

```dart
cloneTimelineGraphChannelSnapshots(...)
copyTimelineKeyframe(...)
timelineGraphChannelKeyframesValid(...)
applyTimelineGraphInterpolationPresetToChannel(...)
setTimelineGraphInterpolationModeOnChannel(...)
timelineGraphSegmentSlope(...)
timelineGraphAutoKeySlope(...)
replaceTimelineGraphKeyframeTangents(...)
insertOrReplaceTimelineGraphKeyframe(...)
moveTimelineGraphSelectedKeyframes(...)
deleteTimelineGraphSelectedKeyframes(...)
```

Do not make this file depend on Riverpod or controllers.

### Suggested APIs

```dart
EngineAnimationKeyframeSnapshot copyTimelineKeyframe(
  EngineAnimationKeyframeSnapshot keyframe,
);

List<TimelineGraphChannelSnapshot> cloneTimelineGraphChannelSnapshots(
  List<TimelineGraphChannelSnapshot> snapshots,
);

bool timelineGraphChannelKeyframesValid({
  required List<EngineAnimationKeyframeSnapshot> keyframes,
  required int durationFrames,
});

List<EngineAnimationKeyframeSnapshot>
applyTimelineGraphInterpolationPresetToChannel(
  List<EngineAnimationKeyframeSnapshot> keyframes, {
  required Set<int> selectedTimeUnits,
  required TimelineGraphPreset preset,
});

List<EngineAnimationKeyframeSnapshot>
setTimelineGraphInterpolationModeOnChannel(
  List<EngineAnimationKeyframeSnapshot> keyframes, {
  required Set<int> selectedTimeUnits,
  required EngineAnimationInterpolationMode interpolation,
});
```

Optional but useful:

```dart
TimelineGraphChannelSnapshot updateTimelineGraphChannel(
  TimelineGraphChannelSnapshot channel,
  List<EngineAnimationKeyframeSnapshot> keyframes,
);
```

### New tests

Create:

```text
test/features/timeline/domain/timeline_graph_keyframe_editing_test.dart
```

Minimum tests:

- [ ] clone produces independent mutable/unshared keyframe lists
- [ ] valid channel rejects negative time
- [ ] valid channel rejects duplicate or unsorted time
- [ ] valid channel rejects non-finite values/tangents
- [ ] hold preset sets hold interpolation and zero slopes
- [ ] linear preset sets linear interpolation and zero slopes
- [ ] autoBezier preset computes auto slopes
- [ ] continuousBezier preset uses continuous tangent mode
- [ ] manual interpolation mode changes tangent mode only for bezier modes
- [ ] segment slope handles null/zero delta safely

### Risk

Medium. Interpolation/tangent math regressions are subtle.

### Exit criteria

- [ ] Controller no longer contains interpolation preset math.
- [ ] Controller no longer contains `_copyKeyframe`.
- [ ] Domain tests pass.
- [ ] Existing graph edit tests pass.

---

## 11. Phase G4 — Extract graph clipboard helpers

### Goal

Move selected-keyframe clipboard creation and property grouping out of the controller.

### New file

```text
lib/features/timeline/domain/timeline_graph_clipboard.dart
```

Move/convert:

```dart
clipboardFromTimelineGraphSelection(...)
captureSelectedTimelineGraphChannels(...)
selectedTimelineKeyframesByProperty(...)
graphPropertiesFromTimelineKeyframeSelections(...)
shiftTimelineKeyframeSelectionAnchor(...)
```

Keep controller-specific dependency on `selectionAnchorFrom` as an injected callback if needed.

### Suggested APIs

```dart
Map<TimelineAnimatedPropertySelection, Set<int>>
timelineSelectedKeyframesByProperty(
  Set<TimelineKeyframeSelection> selection,
);

List<TimelineClipboardKeyframe> timelineGraphClipboardFromChannels(
  List<TimelineGraphChannelSnapshot> selectedChannels,
);

Set<TimelineAnimatedPropertySelection>
timelineGraphPropertiesFromKeyframeSelections(
  Set<TimelineKeyframeSelection> selection, {
  TimelineAnimatedPropertySelection? fallback,
});
```

The capture part may stay application-level because it needs current channel snapshots. But formatting selected snapshots into clipboard objects should be pure.

### New tests

Create:

```text
test/features/timeline/domain/timeline_graph_clipboard_test.dart
```

Minimum tests:

- [ ] groups selected keys by layer/property
- [ ] clipboard sorts by time
- [ ] fallback property is included when selection is empty
- [ ] selected channel capture preserves component index
- [ ] shifted anchor respects time delta

### Risk

Low.

### Exit criteria

- [ ] Controller no longer owns pure clipboard formatting.
- [ ] New clipboard tests pass.
- [ ] Existing copy/paste graph tests pass.

---

## 12. Phase G5 — Extract graph batch builder

### Goal

Move operation-to-batch construction out of the controller. This is the highest-value refactor.

### Current methods to extract

```dart
_buildMoveBatch(...)
_buildInterpolationPresetBatch(...)
_buildInterpolationModeBatch(...)
_buildTangentWriteBatch(...)
_buildDeleteBatch(...)
_buildPasteBatch(...)
```

### New file

```text
lib/features/timeline/application/keyframes/timeline_graph_batch_builder.dart
```

or, if made fully pure:

```text
lib/features/timeline/domain/timeline_graph_batch_builder.dart
```

Application-level is safer initially because batch building currently reports errors through the panel controller and needs document/layer lookup. Domain-level is better long-term.

### Suggested result type

Avoid using `null + side-effect error` inside builder. Make the result explicit.

```dart
sealed class TimelineGraphBatchBuildResult {
  const TimelineGraphBatchBuildResult();
}

final class TimelineGraphBatchBuilt extends TimelineGraphBatchBuildResult {
  const TimelineGraphBatchBuilt(this.batch);
  final TimelineGraphWriteBatch batch;
}

final class TimelineGraphBatchSkipped extends TimelineGraphBatchBuildResult {
  const TimelineGraphBatchSkipped();
}

final class TimelineGraphBatchFailed extends TimelineGraphBatchBuildResult {
  const TimelineGraphBatchFailed(this.message);
  final String message;
}
```

### Suggested builder context

```dart
class TimelineGraphBatchBuildContext {
  const TimelineGraphBatchBuildContext({
    required this.document,
    required this.selection,
    required this.captureProperties,
    required this.selectionAnchorFrom,
  });

  final TimelinePanelState document;
  final TimelineSelectionState selection;
  final List<TimelineGraphChannelSnapshot> Function(
    Set<TimelineAnimatedPropertySelection> properties,
  ) captureProperties;
  final TimelineKeyframeSelection? Function(
    Set<TimelineKeyframeSelection> selection,
  ) selectionAnchorFrom;
}
```

### Suggested builder

```dart
class TimelineGraphBatchBuilder {
  const TimelineGraphBatchBuilder();

  TimelineGraphBatchBuildResult build(
    TimelineGraphEditTransaction transaction,
    TimelineGraphBatchBuildContext context,
  );
}
```

### Controller after extraction

`applyGraphEdit` should become roughly:

```dart
Future<void> applyGraphEdit(TimelineGraphEditTransaction transaction) async {
  final compositionId = _document.activeCompositionId;
  if (compositionId == null || compositionId <= 0) {
    return;
  }

  final result = _batchBuilder.build(
    transaction,
    TimelineGraphBatchBuildContext(...),
  );

  switch (result) {
    case TimelineGraphBatchSkipped():
      return;
    case TimelineGraphBatchFailed(:final message):
      ref.read(timelinePanelControllerProvider.notifier).setErrorMessage(message);
      return;
    case TimelineGraphBatchBuilt(:final batch):
      await _commitWriteBatch(...);
  }
}
```

### Risk

Medium/High. This phase changes structure around every graph edit operation.

### Tests

Create:

```text
test/features/timeline/domain/timeline_graph_batch_builder_test.dart
```

Minimum cases:

- [ ] move with zero deltas skips
- [ ] move shifts selected keyframes by time delta
- [ ] move applies per-channel value delta
- [ ] move rejects duplicate/invalid target keyframes
- [ ] interpolation preset mutates selected keys only
- [ ] interpolation mode mutates selected keys only
- [ ] tangent write updates exactly one keyframe
- [ ] delete removes selected time units and clears selection
- [ ] paste translates clipboard relative to source anchor
- [ ] paste rejects locked/missing target layer
- [ ] paste rejects out-of-range target time
- [ ] paste builds next selection and primary property correctly

Also run:

```bash
flutter test test/features/timeline/application/timeline_panel_controller_test.dart
```

### Exit criteria

- [ ] `_build*Batch` methods are gone from controller.
- [ ] Builder is tested directly.
- [ ] `applyGraphEdit` is a facade/commit wrapper.
- [ ] Graph edit tests pass.

---

## 13. Phase G6 — Extract focus/reconcile helpers

### Goal

Move pure graph focus resolution and visibility reconciliation out of controller.

### New file

```text
lib/features/timeline/domain/timeline_graph_focus.dart
```

Move/convert:

```dart
resolveTimelineActiveGraphCurve(...)
resolveTimelineGraphFocusAfterEdit(...)
reconcileTimelineGraphState(...)
```

Suggested APIs:

```dart
TimelineGraphChannelAddress? resolveTimelineActiveGraphCurve({
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId,
  required TimelineSelectionState selection,
  required TimelineGraphState graphState,
});

TimelineGraphState reconcileTimelineGraphState({
  required TimelineGraphState graphState,
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId,
  required TimelineSelectionState selection,
});

TimelineGraphChannelAddress? resolveTimelineGraphFocusAfterEdit({
  required TimelineGraphChannelAddress? preferred,
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId,
  required TimelineSelectionState selection,
  required TimelineGraphState graphState,
});
```

The existing top-level `resolveTimelineActiveGraphCurve` can stay exported from the controller file for API compatibility by delegating:

```dart
TimelineGraphChannelAddress? resolveTimelineActiveGraphCurve(...) {
  return resolveTimelineActiveGraphCurveFromState(...);
}
```

or update imports in call sites in a separate small commit.

### Risk

Low/Medium. The logic is small but affects graph focus/visibility UX.

### Tests

Create:

```text
test/features/timeline/domain/timeline_graph_focus_test.dart
```

Minimum tests:

- [ ] focused curve is kept if it still exists
- [ ] primary property fallback resolves first channel
- [ ] selected keyframe fallback resolves first selected key’s property
- [ ] hidden channels that no longer exist are removed
- [ ] focus is recomputed when focused curve disappears

### Exit criteria

- [ ] Controller view/reconcile methods are thin.
- [ ] Focus resolver has direct tests.
- [ ] Existing UI graph tests pass.

---

## 14. Phase G7 — Optional dedicated graph controller tests

### Goal

Stop relying only on panel-controller tests for graph controller behavior.

### New file

```text
test/features/timeline/application/timeline_graph_controller_test.dart
```

Keep this smaller than `timeline_panel_controller_test.dart`. Do not duplicate all integration coverage.

Recommended cases:

- [ ] `setGraphViewState` updates view/selectedOnly/snap flags
- [ ] `setFocusedCurve` rejects nonexistent channel and falls back
- [ ] `setCurveVisibility` hides/unhides channel and reconciles stale entries
- [ ] `revealAllCurves` clears hidden set
- [ ] `addKeyframeAtPlayhead` creates key at active curve using evaluated value
- [ ] `copySelectedKeyframesToClipboard` writes sorted clipboard
- [ ] `applyGraphEdit` records undo/redo around a built batch

### Risk

Medium because fake engine setup may be annoying. Do it only after domain extractions reduce required mocking.

### Exit criteria

- [ ] A small dedicated graph controller test file exists.
- [ ] It covers facade behavior but not all pure math.
- [ ] Domain tests cover operation math.

---

## 15. Things not to do

### Do not split the graph provider into multiple providers yet

Keep:

```dart
timelineGraphControllerProvider
```

stable. UI code watches graph state and reads the notifier directly.

### Do not move graph UI behavior into the controller

The graph editor/toolbar are already separate. Keep viewport gestures, graph painting, popovers, and UI-only interaction in presentation files.

### Do not let the batch builder call Riverpod

Batch builders should receive inputs and return results. Controller commits and reports errors.

### Do not reimplement channel writeback

Use the shared channel snapshot IO from the panel refactor. A second writeback implementation will drift again.

### Do not create “graph services” that just hide the same controller state

If a helper still reads `ref`, `state`, and `_document` everywhere, it is not a real extraction. Either make it a `part` extension for organization, or make it a pure helper with explicit inputs.

---

Recommended order:

```text
G0 -> G1 -> G2 -> G3 -> G4 -> G5 -> G6 -> G7
```

If the panel refactor already completed shared snapshot IO and graph adoption, skip G2.


## 16. Handoff checklist

Before coding:

- [ ] Read this plan.
- [ ] Read `timeline_graph_controller.dart`.
- [ ] Read `timeline_graph_edit.dart`.
- [ ] Read `timeline_graph_state.dart`.
- [ ] Read `timeline_selection_controller.dart`.
- [ ] Read the shared `timeline_channel_snapshot_io.dart` from the panel refactor if it exists.
- [ ] Run call-site grep from G0.

During coding:

- [ ] Keep provider API stable.
- [ ] Keep generated files untouched.
- [ ] Do not mix phases.
- [ ] Prefer explicit result types over side-effect error reporting in new helpers.
- [ ] Keep controller as facade/state owner.

After coding:

- [ ] Run `dart format`.
- [ ] Run `flutter analyze`.
- [ ] Run phase-specific tests.
- [ ] Run existing timeline controller tests.
- [ ] Update tracker status if this file is committed into repo.

---

## 17. Expected final architecture

`timeline_graph_controller.dart` should be mostly this:

```dart
@Riverpod(keepAlive: true)
TimelineGraphCurveStyleResolver timelineGraphCurveStyleResolver(Ref ref) { ... }

@Riverpod(keepAlive: true)
TimelineGraphChannelAddress? timelineActiveGraphCurve(Ref ref) { ... }

@Riverpod(keepAlive: true)
class TimelineGraphController extends _$TimelineGraphController {
  @override
  TimelineGraphState build() => TimelineGraphState.initial();

  void setGraphViewState(...) { ... }
  void setFocusedCurve(...) { ... }
  void setCurveVisibility(...) { ... }
  void revealAllCurves() { ... }
  void reconcileState() { ... }

  Future<void> applyGraphPreset(...) { ... }
  Future<void> addKeyframeAtPlayhead() { ... }
  Future<void> copySelectedKeyframesToClipboard() { ... }
  Future<void> applyGraphEdit(...) { ... }

  TimelinePanelState get _document => ref.read(timelinePanelControllerProvider);
  TimelineSelectionState get _selection =>
      ref.read(timelineSelectionControllerProvider);
}
```

Everything else should live in:

```text
- shared channel snapshot IO
- pure keyframe editing helpers
- clipboard helpers
- batch builder
- focus/reconcile helpers
```

---

## 18. Expected outcome

After G1:

```text
timeline_graph_controller.dart < 900 LoC
behavior unchanged
```

After G2-G6:

```text
timeline_graph_controller.dart 300-500 LoC
graph edit math directly tested
channel writeback shared with panel controller
batch building no longer buried inside Riverpod controller
focus/reconcile logic testable
```

The important long-term result is not just a smaller file. It is that graph edits become safe for agents to modify without touching native writeback, Riverpod state, UI gestures, and undo/redo all at once.
