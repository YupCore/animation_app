# Serious MVP checklist

This is both product direction and a current-state inventory. Checked items are wired enough to use or test in the current app; unchecked items are future work. When a system is partly present but not user-complete, leave it unchecked and note the partial state.

Current wired slice:

- Project creation, save/load, root/default compositions, and composition-only format settings.
- Shared New Project/New Composition/Composition Settings form with exact FPS numerator/denominator support in the Advanced tab.
- Raster paint layers and composition/precomp layers with layer selection, Ctrl+click individual multi-select, Shift+click range select, rename, reorder, delete, visibility, frame exposure commands, onion controls, precompose-selected-layers, and native save/load of raster payloads.
- Timeline playhead, scrubbing, playback, layer rows/tracks, layer search, AE-style ruler labels, top zoom navigator, footer scrollbar, mountain scale control, and cursor-anchored Ctrl+wheel zoom.
- Editor-wide hotkey dispatcher with active-window scoping, editable-text guards, and `%APPDATA%\AnimationAPP\keybindings.ini` defaults/repair behavior.
- Native rendering through the Windows Flutter texture path, brush settings/presets, frame cache, onion skin rendering, effect-stack/runtime architecture, and brush preset/cache paths under `%APPDATA%\AnimationAPP\`.

## 0. Project + Composition Model

The user needs to create a project and precomps.

Minimum:

- [x] Create Project
- [x] Save Project
- [x] Load Project
- [x] Set Resolution
- [x] Set Framerate
- [x] Set exact fractional framerate
- [x] Set Length
- [x] Set transparent/background color
- [x] Create/open a new composition
- [x] Edit root/default composition settings
- [x] Edit non-root composition settings
- [x] Place a composition as a precomp layer in another composition
- [x] Precompose selected existing layers into a new composition
- [ ] Precomp render cache
- [ ] Recent projects

## 1. Editor Shell + Input

The user needs predictable focus, shortcuts, and window behavior.

Minimum:

- [x] Docked editor shell
- [x] Active editor window concept
- [x] Active-window visual feedback
- [x] Editor-wide hotkey dispatcher
- [x] Scoped timeline/viewport hotkeys
- [x] Ignore hotkeys while editable text has focus
- [x] Load/merge/repair `keybindings.ini`
- [x] Quit/save/new/project-settings/new-paint-layer hotkeys
- [x] Tool shortcuts
- [x] Viewport zoom/brush size/brush hardness/brush opacity shortcuts
- [x] Timeline layer toggle shortcuts
- [x] Timeline precompose shortcut (`Ctrl+Shift+C`)
- [ ] User-facing keybinding editor
- [ ] Command palette
- [ ] Workspace/layout presets

## 2. Timeline

The user needs to arrange things over time.

Minimum:

- [x] Playhead
- [x] Time ruler
- [x] Frame ruler
- [x] Layer rows
- [x] Layer strips/clips
- [x] Trim start/end
- [ ] Move clips in time
- [x] Scrub
- [x] Drag playhead with mouse
- [x] Play/pause
- [x] Space play/pause scoped to timeline/viewport
- [x] Layer search
- [x] Horizontal timeline gutter before frame 0
- [x] AE-style top visible-range navigator
- [x] AE-style footer scrollbar
- [x] Mountain scale control
- [x] Ctrl+wheel cursor-anchored zoom
- [ ] Work area / preview range
- [ ] Timeline virtualization for very long projects

## 3. Layers

The app needs a stack of visual/audio elements.

Minimum:

- [x] Add/remove layer
- [x] Reorder layers
- [x] Rename layer
- [x] Select/clear selected layer
- [x] Multi-select layers with Ctrl+click individual toggle and Shift+click range selection
- [x] Visibility toggle
- [x] Parent column placeholder
- [ ] Lock toggle
- [ ] Opacity
- [ ] Blend mode UI beyond Normal
- [x] Basic transform per layer
- [ ] Layer parenting
- [ ] Solo/shy switches

Base layer types:

- [x] Drawing layer
- [ ] Image layer
- [ ] Video layer
- [ ] Audio layer
- [ ] Text layer
- [ ] Shape layer
- [x] Composition/precomp layer

Current transform scope:

- Viewport transform tool supports Rect/Translate/Rotate/Scale on one active layer.
- Content-bounds mode uses active-frame alpha bounds for raster layers and source-bounds fallback when unavailable.
- Composition-layer content bounds currently use source-bounds fallback.
- Transform interaction is technically wired and test-covered, but a dedicated UI/UX polish pass is still pending (visual clarity, handle feel, and overall interaction quality).

## 4. Keyframes

The user needs to animate properties.

Minimum:

- [ ] Keyframe position
- [ ] Keyframe scale
- [ ] Keyframe rotation
- [ ] Keyframe opacity
- [ ] Keyframe effect parameters
- [ ] Add/remove/move keyframes
- [ ] Copy/paste keyframes

This is enough to make motion graphics possible.

## 5. Graph / easing

The user needs motion that does not look robotic.

Minimum:

- [ ] Linear interpolation
- [ ] Hold interpolation
- [ ] Ease in
- [ ] Ease out
- [ ] Ease in-out
- [ ] Basic curve editor

You do not need a monster graph editor early. Just enough to edit easing handles.

## 6. Drawing layers

This is where the brush engine plugs in.

Minimum:

- [x] Raster paint layer
- [x] Brush tool
- [x] Eraser tool shortcut and tool route
- [x] Eraser behavior polish
- [ ] Fill tool
- [x] Brush settings bridge
- [x] Brush presets
- [x] Brush preset/cache storage under app data
- [ ] Alpha lock / protect transparency
- [x] Per-layer undo for strokes
- [x] Save/load painted content
- [x] Brush cursor/preview polish

Since the brush engine is already powerful, the main job is making it behave well inside the timeline/layer system.

## 7. Masks

The user needs to hide/reveal parts of layers.

Minimum:

- [ ] Add mask to layer
- [ ] Raster mask
- [ ] Vector/path mask
- [ ] Invert mask
- [ ] Mask feather
- [ ] Mask opacity
- [ ] Animate mask path or mask transform

Masks are non-negotiable for serious compositing.

## 8. Selections

The user needs local editing.

Minimum:

- [ ] Rectangle select
- [ ] Lasso select
- [ ] Magic wand / color select
- [ ] Invert selection
- [ ] Clear selection
- [ ] Transform selected pixels
- [ ] Cut/copy/paste selection
- [ ] Paint only inside selection

For v1, lasso + rectangle + transform selection is already enough.

## 9. Onion Skin

The user needs frame-by-frame animation.

Minimum:

- [x] Previous frame overlay
- [x] Next frame overlay
- [x] Onion skin enable/disable
- [x] Onion skin opacity in native/settings snapshot
- [x] Onion skin frame count
- [x] Onion skin sampling mode in native/settings snapshot
- [x] Different tint for previous/next frames in native/settings snapshot
- [x] Frame exposure/hold system

Basic model:

Drawing Layer
Frame 0: drawing
Frame 4: drawing
Frame 8: drawing

Frames hold until the next drawing frame.

This gives real cel animation without needing a huge system.

## 10. Blend Modes

The user needs real compositing.

Minimum group:

- [x] Normal
- [ ] Multiply
- [ ] Screen
- [ ] Overlay
- [ ] Soft Light
- [ ] Hard Light
- [ ] Add / Linear Dodge
- [ ] Color Dodge
- [ ] Color Burn
- [ ] Difference
- [ ] Exclusion
- [ ] Hue
- [ ] Saturation
- [ ] Color
- [ ] Luminosity
- [ ] Erase / Alpha erase

You can add the full Photoshop list gradually. Start with the modes people actually use constantly.

## 11. Effect Stack

The user needs non-destructive effects.

Minimum:

- [ ] Add effect to layer
- [ ] Remove effect
- [ ] Reorder effects
- [ ] Enable/disable effect
- [ ] Animate effect parameters
- [ ] Save effect settings in project

Base effects:

- [ ] Blur
- [ ] Glow
- [ ] Drop shadow
- [ ] Stroke/outline
- [ ] Hue/saturation
- [ ] Brightness/contrast
- [ ] Curves or levels
- [ ] Noise/grain
- [ ] Transform effect

Partial native state:

- [x] Native effect-stack/runtime architecture exists
- [x] Native effect edit participates in frame-cache render keys
- [ ] Flutter effect stack UI

The important part is not the number of effects. The important part is the **effect stack architecture**.

## 12. Text / Shapes

The user needs basic motion-graphics objects.

Text minimum:

- [ ] Add text
- [ ] Change font
- [ ] Change size
- [ ] Fill color
- [ ] Stroke/outline
- [ ] Alignment
- [ ] Animate transform/opacity
- [ ] Apply effects

Shape minimum:

- [ ] Rectangle
- [ ] Rounded rectangle
- [ ] Ellipse
- [ ] Line
- [ ] Polygon/star
- [ ] Fill
- [ ] Stroke
- [ ] Animate transform/opacity
- [ ] Basic path editing

For v1, text and shapes do not need to be insanely advanced. They just need to exist and be animatable.

## 13. Audio Waveform

The user needs timing.

Minimum:

- [ ] Import audio
- [ ] Display waveform
- [ ] Trim audio
- [ ] Move audio in timeline
- [ ] Volume control
- [ ] Mute/solo
- [ ] Playback sync with timeline
- [ ] Export audio with video

You do not need fancy audio editing. You need waveform + sync.

## 14. Preview Cache

The user needs playback that does not feel awful.

Minimum:

- [x] Render current frame
- [x] Cache rendered frames
- [x] Reuse cached frame when render key is unchanged
- [x] Invalidate cache for raster/effect render-key changes
- [ ] Invalidate cache for keyframe changes
- [ ] Preview at full/half/quarter resolution
- [ ] Show dropped frames or preview FPS
- [ ] Clear cache button

This can start simple:

Frame changed? Render it.
Frame already cached? Reuse it.
Layer changed? Invalidate affected frame range.

Do not over-engineer at first.

## 15. Export Pipeline

The user needs to get the result out.

Minimum:

- [ ] Export MP4
- [ ] Export PNG sequence
- [ ] Export still image
- [ ] Export with transparency where possible
- [ ] Choose resolution
- [ ] Choose FPS
- [ ] Choose bitrate/quality
- [ ] Progress bar
- [ ] Cancel export
- [ ] Export presets

Base presets:

- [ ] 1080p landscape
- [ ] 1080x1920 vertical
- [ ] 1080x1080 square
- [ ] 4K, maybe Pro-only later
- [ ] Custom

## Suggested Build Order From Here

1. Finish layer transforms and transform-property storage.
2. Add transform keyframes.
3. Add timeline clip move-in-time behavior.
4. Add real layer blend modes.
5. Finish drawing workflow gaps: eraser polish, fill, stroke undo, brush cursor.
6. Add masks and selections.
7. Add text/shapes.
8. Build effect stack UI on top of the native effect architecture.
9. Add audio waveform and playback sync.
10. Improve preview cache controls and diagnostics.
11. Add export.
12. Add graph/easing polish.
