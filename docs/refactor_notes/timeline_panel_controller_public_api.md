# Timeline Panel Controller — Public API Reference (Phase P2)

Generated: 2026-06-10
Source: `lib/features/timeline/application/timeline_panel_controller.dart` (139 LoC facade) plus seven part files.

This doc groups every public method on `TimelinePanelController` by the
caller(s) outside the controller. The P0 inventory
(`docs/refactor_notes/timeline_panel_controller_call_sites.md`) is the
authoritative call-site index; this doc pairs that data with the
recommended inline comment label.

## Inline comment convention

Use the labels below verbatim when annotating a public method. Multi-owner
methods list owners in priority order (most-hot-path first).

```dart
// Called by <owner>. Keep provider facade stable.
```

Owners used in this doc:

- `editor hotkeys`
- `viewport`
- `right panel transform UI`
- `graph controller`
- `media panel`
- `timeline panel chrome`
- `onion settings window`
- `precompose dialog`
- `timeline selection controller`
- `track names panel`
- `tracks view`
- `range blocks (timeline area)`
- `scroller (timeline area)`
- `onion settings (timeline area)` (keyframe graph toolbar popovers etc.)
- `top menu`
- `project session`
- `tool coordinator`

## Editor hotkeys

`lib/features/editor_shell/application/editor_hotkey_controller.dart`

```dart
togglePlayback                       line 150
stepActiveFrame                      lines 156, 164, 173
jumpToPreviousKeyframe               line 321
jumpToNextKeyframe                   line 330
moveActiveLayerVisual                line 339
createBlankFrameAtActiveFrame        line 348
copySelectedCels                     line 357
pasteCelsAtActiveFrame               line 366
deleteSelection                      lines 375, 383
toggleActiveLayerVisibility          line 388
openPrecomposeDialog                 line 396
```

Internal helper also called by hotkey path: `clearLayers` (used to reset
state from hotkey chains).

## Viewport (commit/refresh + transform tool)

`lib/features/viewport/presentation/viewport_panel.dart`,
`lib/features/viewport/presentation/viewport_transform_controls.dart`

```dart
commitExternalLayerTransform         viewport_panel.dart (drag commit)
commitExternalCelTransform           viewport_panel.dart (cel drag commit)
syncTransformToolTargetForActiveLayer
                                     tool coordinator path
```

## Right panel transform UI

`lib/features/right_panel/presentation/transform_tool_properties_panel.dart`

```dart
setTransformTarget                   line 121
applyLayerTransform                  line 49
setLayerProperties                   line 68
previewCelTransform                  line 79
setCelTransform                      line 99, 136
```

## Graph controller

`lib/features/timeline/application/timeline_graph_controller.dart`

```dart
refreshTimelineSnapshot              line 399, 646, 662, 731, 777, 943
setErrorMessage                      line 827
applyActiveCompositionLayers         line 25 (provider watch) — state sync
revealAnimatedPropertiesForActiveLayer
                                     same family called from track names panel
                                     and graph toolbar
```

## Media panel + right-side media UI

`lib/features/right_panel/application/media_panel_controller.dart`,
`lib/features/right_panel/presentation/right_media_panel.dart`

```dart
createRasterLayerAndEditName         right_media_panel.dart:901
createCompositionLayerFromMedia      media_panel_controller.dart:462, 539
createFrameReferenceAtActiveFrame    media_panel_controller.dart:592
createFrameReferenceAt               media_panel_controller.dart
applyActiveCompositionLayers         media_panel_controller.dart (multi)
refreshActiveCompositionLayers       right_fx_panel.dart, top_menu_controller.dart
canCreateCompositionLayerFromMedia   media_panel_controller.dart
```

## Timeline panel chrome (toolbar, command strip, popovers)

`lib/features/timeline/presentation/timeline_panel.dart`,
`.../timeline_area/timeline_command_strip.dart`,
`.../timeline_area/timeline_command_popovers.dart`

```dart
clearLayers                          timeline_panel.dart:482
deleteSelection                      timeline_panel.dart:308, 503
setActiveFrame                       timeline_command_popovers.dart:341
openPrecomposeDialog                 timeline_command_popovers.dart:419
setViewMode                          timeline_panel.dart (UI controls)
```

## Precompose dialog

`lib/features/timeline/presentation/precompose_dialog.dart`

```dart
openPrecomposeDialog                 line 47
precomposeSelectedLayers             line 199, 227
closePrecomposeDialog                precompose dialog close path
```

## Onion skin settings window

`lib/features/timeline/presentation/onion_skin_settings_window.dart`

```dart
openOnionSkinSettingsWindow          line 48
closeOnionSkinSettingsWindow         line 299
setOnionSkinEnabled                  line 328
setOnionSkinPreviousCount            (onion settings window)
setOnionSkinNextCount                (onion settings window)
setOnionSkinSampling                 (onion settings window)
applyOnionSkinSettings               line 349
```

## Timeline selection controller

`lib/features/timeline/application/timeline_selection_controller.dart`

```dart
clearSelectedCelsAndError            line 68, 149
```

## Track names panel (layer table, left half of timeline)

`lib/features/timeline/presentation/track_names_panel.dart`

```dart
selectLayer                          (in-family callers)
toggleLayerMultiSelection            (in-family callers)
selectLayerRangeTo                   (in-family callers)
toggleLayerVisibility                (in-family callers)
toggleLayerExpanded                  (in-family callers)
renameLayer                          (in-family callers)
applyLayerName                       (in-family callers)
moveLayerToIndex                     (in-family callers)
applyLayerMoveToIndex                (in-family callers)
consumeInlineRenameRequest           (in-family callers)
setLayerLabelSlot                    (in-family callers)
applyLayerLabelSlots                 (in-family callers)
deleteLayer                          (in-family callers)
deleteActiveLayer                    (in-family callers)
clearActiveLayer                     (in-family callers)
setActiveLayerFrameRange             (in-family callers)
setLayerFrameRange                   (in-family callers)
resetActiveLayerProperties           (in-family callers)
resetLayerProperties                 (in-family callers)
setViewMode                          (in-family callers)
revealAnimatedPropertiesForActiveLayer
                                     (in-family callers)
```

These names are also called from `timeline_tracks_view.dart` and
`timeline_command_popovers.dart`. Whichever path called them last, they
must remain on the public surface.

## Range blocks (timeline area, frame strip right side)

`lib/features/timeline/presentation/timeline_area/timeline_range_blocks.dart`

```dart
setActiveFrame                       line 200
resizeRasterExposureFrameRange       (in-family callers)
duplicateDrawingAtActiveFrame        (in-family callers)
insertHoldFrameAtActiveFrame         (in-family callers)
clearExposureAtActiveFrame           (in-family callers)
```

## Scroller (timeline area, scroll + scrub)

`lib/features/timeline/presentation/timeline_area/timeline_scroller.dart`

```dart
beginScrub                           line 272
scrubToFrame                         line 308
endScrub                             line 317
```

## Right panel properties (non-transform sections)

`lib/features/right_panel/presentation/right_fx_panel.dart`

```dart
refreshActiveCompositionLayers       line 378
applyActiveCompositionLayers         line 583, 634
toggleAnimatedPropertyForLayer       (in-family callers)
togglePropertyKeyAtCurrentFrame      (in-family callers)
toggleSelectedPropertyKeyAtCurrentFrame
                                     (in-family callers)
togglePropertyAnimationForLayer      (in-family callers)
```

## Onion settings (timeline area, graph toolbar)

`lib/features/timeline/presentation/timeline_area/timeline_graph_toolbar.dart`,
`.../timeline_graph_panels.dart`,
`.../timeline_graph_keyframe_context_menu.dart`

```dart
jumpToPropertyKeyframe               (graph toolbar/popovers)
```

## Drop target

`lib/features/timeline/presentation/timeline_area/timeline_area_drop_target.dart`

```dart
setActiveFrame                       (drop target commit)
```

## Graph editor (graph mode timeline)

`lib/features/timeline/presentation/timeline_area/timeline_graph_editor.dart`

```dart
applyActiveCompositionLayers         (refresh from graph edits)
```

## Top menu (file/edit menus)

`lib/features/editor_shell/application/top_menu_controller.dart`

```dart
refreshActiveCompositionLayers       line 90
```

## Project session controller

`lib/features/editor_shell/application/editor_project_session_controller.dart`

```dart
clearLayers                          (project close path)
```

## Tool coordinator

`lib/features/editor_shell/application/editor_tool_coordinator.dart`

```dart
syncTransformToolTargetForActiveLayer line 32
```

## Footnote: methods that are public but only used by the controller or tests

These are still public so they are part of the stable API surface — they
are tested directly in `timeline_panel_controller_test.dart` and removing
them would break the test contract.

```dart
setPixelsPerFrame                     (state.pixelsPerFrame is read directly,
                                       not set via this method, by tests)
zoomTimelineBy                        (helper of setPixelsPerFrame, tested)
fitTimelineToWidth                    (tested in widget test)
setPlaybackActive                     (tested in controller test)
duplicateDrawingAtActiveFrame         (tested in controller test)
createFrameReferenceAt                (tested in controller test)
createFrameReferenceAtActiveFrame     (tested in controller test)
insertHoldFrameAtActiveFrame          (tested in controller test)
clearExposureAtActiveFrame            (tested in controller test)
deleteSelectedCels                    (tested in controller test)
moveSelectedCelsBy                    (tested in controller test)
selectCel                             (tested in widget test)
copySelectedCels                      (tested in widget test)
pasteCelsAtActiveFrame                (tested in widget test)
setExposureCreationMode               (tested in widget test)
setFixedExposureLength                (tested in widget test)
resizeRasterExposureFrameRange        (tested in widget test)
applyRasterExposureOptions            (tested in widget test)
deleteLayer                           (tested in controller test)
deleteActiveLayer                     (tested in controller test)
clearActiveLayer                      (tested in controller test)
applyLayerFrameRange                  (helper, tested indirectly)
applyLayerLabelSlots                  (helper, tested indirectly)
applyLayerMoveToIndex                 (helper, tested indirectly)
applyLayerName                        (helper, tested indirectly)
applyLayerTransform                   (helper, tested indirectly)
applyLayerVisibility                  (helper, tested indirectly)
applyCelTransform                     (helper, tested indirectly)
previewCelTransform                   (helper, tested indirectly)
applyOnionSkinSettingsSnapshot        (helper, tested indirectly)
precomposeSelectedLayers              (tested in controller test)
canCreateCompositionLayerFromMedia    (tested in controller test)
```

## How to use this doc

When reviewing a refactor PR that touches the part files:

1. Open the changed part file.
2. For each public method, confirm the inline comment matches one of the
   `Called by X` labels above.
3. If a public method loses its label, the method is at risk of being
   deleted by a future agent. Push back on the PR.
4. If a public method is renamed, search the rest of the repo with
   `git grep` for the old name before accepting the rename.
