# Timeline Panel Controller — Call-Site Inventory (Phase P0)

Generated: 2026-06-10
Source target: `lib/features/timeline/application/timeline_panel_controller.dart`
Current size: 4243 LoC (single part directive only).

## 1. Part directives

The file currently contains exactly one `part` directive:

```dart
// lib/features/timeline/application/timeline_panel_controller.dart:28
part 'timeline_panel_controller.g.dart';
```

No other `part` files exist yet. Phase P1 will introduce the part-file split
described in the refactor plan.

## 2. Provider reference shape

Counts of provider access patterns across the repo (`*.dart`):

```text
.read(timelinePanelControllerProvider.notifier)   208
.read(timelinePanelControllerProvider)            170
.watch(timelinePanelControllerProvider)             4
   256  total notifier references (search hits)
   256  occurrences of ".notifier)" in grep
   382  total provider references (including `select(...)`)
```

The `select(...)` form is the dominant watching pattern. Direct
`ref.watch(timelinePanelControllerProvider)` (whole-state watches) is rare and
only appears in panels that legitimately need a large state slice.

## 3. Files that touch the provider

### 3.1 Production code (call-site owners)

```text
lib/features/editor_shell/application/editor_hotkey_controller.dart       14
lib/features/editor_shell/application/editor_project_session_controller.dart  1
lib/features/editor_shell/application/editor_tool_coordinator.dart         1
lib/features/editor_shell/application/top_menu_controller.dart             1
lib/features/right_panel/application/media_panel_controller.dart           6
lib/features/right_panel/presentation/right_fx_panel.dart                 12
lib/features/right_panel/presentation/right_media_panel.dart               2
lib/features/right_panel/presentation/transform_tool_properties_panel.dart 7
lib/features/timeline/application/timeline_graph_controller.dart          9
lib/features/timeline/application/timeline_panel_controller.dart          27
lib/features/timeline/application/timeline_selection_controller.dart       8
lib/features/timeline/presentation/onion_skin_settings_window.dart         8
lib/features/timeline/presentation/precompose_dialog.dart                  5
lib/features/timeline/presentation/timeline_area/timeline_area_drop_target.dart 2
lib/features/timeline/presentation/timeline_area/timeline_command_popovers.dart 5
lib/features/timeline/presentation/timeline_area/timeline_command_strip.dart   2
lib/features/timeline/presentation/timeline_area/timeline_graph_editor.dart    9
lib/features/timeline/presentation/timeline_area/timeline_graph_keyframe_context_menu.dart 2
lib/features/timeline/presentation/timeline_area/timeline_graph_panels.dart   1
lib/features/timeline/presentation/timeline_area/timeline_graph_toolbar.dart  4
lib/features/timeline/presentation/timeline_area/timeline_range_blocks.dart   6
lib/features/timeline/presentation/timeline_area/timeline_scroller.dart      12
lib/features/timeline/presentation/timeline_area/timeline_tracks_view.dart   24
lib/features/timeline/presentation/timeline_area/timeline_zoom_navigator.dart 2
lib/features/timeline/presentation/timeline_footer_bar.dart                  5
lib/features/timeline/presentation/timeline_panel.dart                       7
lib/features/timeline/presentation/track_names_panel.dart                   46
lib/features/viewport/presentation/viewport_panel.dart                      14
lib/features/viewport/presentation/viewport_transform_controls.dart          2
```

### 3.2 Test code (must keep coverage as refactor progresses)

```text
test/features/editor_shell/application/editor_hotkey_controller_test.dart        15
test/features/editor_shell/application/project_startup_controller_test.dart       3
test/features/right_panel/presentation/right_fx_panel_widget_test.dart           1
test/features/right_panel/presentation/right_media_import_widget_test.dart      2
test/features/right_panel/presentation/right_media_panel_widget_test.dart        5
test/features/right_panel/presentation/right_sidebar_properties_widget_test.dart 2
test/features/timeline/application/timeline_panel_controller_test.dart         159
test/features/timeline/presentation/timeline_graph_scroll_test.dart              8
test/features/timeline/presentation/timeline_panel_widget_test.dart             33
test/features/viewport/presentation/viewport_panel_widget_test.dart             18
```

## 4. Public methods called outside the controller

Confirmed live calls (not just internal) found by full-repo grep on
`*.dart` (excluding generated `.g.dart` and the controller's own source).

```text
Hotkeys / editor_shell:
  togglePlayback                    editor_hotkey_controller.dart:150
  stepActiveFrame                   editor_hotkey_controller.dart:156,164,173
  jumpToPreviousKeyframe            editor_hotkey_controller.dart:321
  jumpToNextKeyframe                editor_hotkey_controller.dart:330
  moveActiveLayerVisual             editor_hotkey_controller.dart:339
  createBlankFrameAtActiveFrame     editor_hotkey_controller.dart:348
  copySelectedCels                  editor_hotkey_controller.dart:357
  pasteCelsAtActiveFrame            editor_hotkey_controller.dart:366
  deleteSelection                   editor_hotkey_controller.dart:375,383
  toggleActiveLayerVisibility       editor_hotkey_controller.dart:388
  openPrecomposeDialog              editor_hotkey_controller.dart:396
  revealAnimatedPropertiesForActiveLayer
                                    (same family, called from track_names_panel
                                     and other panel sites; not hotkey-only)
  clearLayers                       timeline_panel.dart:482

Playback / scrub (timeline_area):
  beginScrub                        timeline_scroller.dart:272
  scrubToFrame                      timeline_scroller.dart:308
  endScrub                          timeline_scroller.dart:317
  setActiveFrame                    timeline_range_blocks.dart:200

Selection controllers:
  clearSelectedCelsAndError         timeline_selection_controller.dart:68,149

Graph controller:
  refreshTimelineSnapshot           timeline_graph_controller.dart (multi)
  setErrorMessage                   timeline_graph_controller.dart:827
  applyActiveCompositionLayers      timeline_graph_controller.dart (multi)

Onion settings window:
  setOnionSkinEnabled / PreviousCount / NextCount / Sampling / applyOnionSkinSettings
                                    onion_skin_settings_window.dart (multi)

Precompose dialog:
  openPrecomposeDialog              precompose_dialog.dart:47
  precomposeSelectedLayers          precompose_dialog.dart:199,227

Transform / viewport commit:
  commitExternalLayerTransform      viewport_panel.dart (drag commit)
  commitExternalCelTransform        viewport_panel.dart (cel drag commit)
  setTransformTarget                transform_tool_properties_panel.dart:121
  applyLayerTransform               transform_tool_properties_panel.dart
  setLayerProperties                transform_tool_properties_panel.dart
  previewCelTransform               transform_tool_properties_panel.dart
  setCelTransform                   transform_tool_properties_panel.dart
  syncTransformToolTargetForActiveLayer
                                    (tool coordinator paths)

Layer / media panel:
  createRasterLayerAndEditName      right_media_panel / media_panel_controller
  createCompositionLayerFromMedia   media_panel_controller.dart
  createFrameReferenceAtActiveFrame media_panel_controller.dart
  createFrameReferenceAt            media_panel_controller.dart
  applyActiveCompositionLayers      media_panel_controller.dart, right_fx_panel.dart
  refreshActiveCompositionLayers    right_fx_panel.dart, top_menu_controller.dart

Timeline panel chrome:
  deleteSelection                   timeline_panel.dart (delete action)
  clearLayers                       timeline_panel.dart:482

Selection / multi-select (track names, tracks view):
  selectLayer                       timeline_tracks_view.dart
  toggleLayerMultiSelection         timeline_tracks_view.dart
  selectLayerRangeTo                timeline_tracks_view.dart
  toggleLayerVisibility             track_names_panel.dart (family)
  toggleLayerExpanded               track_names_panel.dart
  renameLayer / applyLayerName      track_names_panel.dart
  moveLayerToIndex / applyLayerMoveToIndex
                                    track_names_panel.dart
  consumeInlineRenameRequest        track_names_panel.dart
  setLayerLabelSlot / applyLayerLabelSlots
                                    track_names_panel.dart

Graph / keyframe (graph editor + popovers):
  togglePropertyAnimationForLayer   right_fx_panel.dart
  toggleAnimatedPropertyForLayer    right_fx_panel.dart
  togglePropertyKeyAtCurrentFrame   right_fx_panel.dart
  toggleSelectedPropertyKeyAtCurrentFrame
                                    right_fx_panel.dart
  jumpToPropertyKeyframe            right_fx_panel.dart, timeline_graph_*
```

Methods called only from the controller itself or from tests (still
public-facing — the facade must keep them):

```text
  createBlankFrameAtActiveFrame
  duplicateDrawingAtActiveFrame
  insertHoldFrameAtActiveFrame
  clearExposureAtActiveFrame
  setExposureCreationMode
  setFixedExposureLength
  resizeRasterExposureFrameRange
  setActiveLayerFrameRange
  resetActiveLayerProperties
  resetLayerProperties
  setViewMode
  setPixelsPerFrame
  zoomTimelineBy
  fitTimelineToWidth
  setPlaybackActive
```

Methods confirmed to exist in the controller and identified in the
refactor plan as facade-required (do not delete or rename):

```text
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
  syncTransformToolTargetForActiveLayer
  commitExternalLayerTransform
  commitExternalCelTransform
  setTransformTarget
  applyLayerTransform
  setLayerProperties
  previewCelTransform
  setCelTransform
  refreshTimelineSnapshot
  setErrorMessage
```

## 5. Public state fields read by widgets

`TimelinePanelState` fields observed in `select(...)` or `.read(provider)` calls
(these define the stable state surface that widgets depend on — must not
change shape):

```text
  activeCompositionId
  activeLayerId
  selectedLayerIds
  expandedLayerIds
  selectedCels
  celClipboard
  celClipboardAnchorLayerId
  transformTarget
  activeCelDrawingId
  activeCelTransform
  viewMode
  activeFrame
  durationFrames
  fpsNumerator
  fpsDenominator
  onionSkin
  activeFrameCommitInFlight
  activeFrameCommitInFlightForPlayback
  pixelsPerFrame
  layers
  rasterLayerTimelinesByLayerId
  animatedPropertyGroupsByLayerId
  inlineRenameLayerId
  inlineRenameRequestId
  precomposeDialogOpen
  precomposeDialogRequestId
  onionSettingsOpen
  onionSettingsRequestId
  playbackActive
  previewBackPressureReason
  lastPresentedFrame
  previewRenderTimeUs
  previewReadbackTimeUs
  previewPublishTimeUs
  loading
  errorMessage
```

## 6. Provider declaration source

```text
lib/features/timeline/application/timeline_panel_controller.g.dart:13
  final timelinePanelControllerProvider = TimelinePanelControllerProvider._();
```

Generated file — must not be hand-edited. The refactor will not change
the provider declaration, so regeneration should not be required for
P1, P2, or P4–P8. P3 (shared channel snapshot IO) only changes private
types; the provider surface is preserved.

## 7. Implications for P1

* Provider name `timelinePanelControllerProvider` stays.
* The `TimelinePanelController` class stays the public type.
* Part files introduced in P1 can only host `extension` blocks, not
  classes. Methods that callers depend on (Section 4) must remain on
  the class via these extensions.
* The class field list (Section 5 of the controller itself —
  `_presentationEventsSub`, `_engineService`, etc.) is private; the
  split does not change it.
