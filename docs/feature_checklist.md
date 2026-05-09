# Serious MVP checklist

## 0. Project + Composition Model

The user needs to create a project and precomps.

Minimum:

- [ ] Create Project
- [ ] Set Resolution
- [ ] Set Framerate
- [ ] Set Length
- [ ] Create a precomp out of other layers
- [ ] Precomp render cache

## 1. Timeline

The user needs to arrange things over time.

Minimum:

- [ ] Playhead
- [ ] Time ruler
- [ ] Layer strips/clips
- [ ] Trim start/end
- [ ] Move clips in time
- [ ] Scrub
- [ ] Play/pause
- [ ] Work area / preview range

Do **not** start with a full AE timeline. Just make clips/layers exist over time.

## 2. Layers

The app needs a stack of visual/audio elements.

Minimum:

- [ ] Add/remove layer
- [ ] Reorder layers
- [ ] Rename layer
- [ ] Visibility toggle
- [ ] Lock toggle
- [ ] Opacity
- [ ] Blend mode
- [ ] Basic transform per layer

Base layer types:

- [ ] Drawing layer
- [ ] Image layer
- [ ] Video layer
- [ ] Audio layer
- [ ] Text layer
- [ ] Shape layer

## 3. Keyframes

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

## 4. Graph / easing

The user needs motion that does not look robotic.

Minimum:

- [ ] Linear interpolation
- [ ] Hold interpolation
- [ ] Ease in
- [ ] Ease out
- [ ] Ease in-out
- [ ] Basic curve editor

You do not need a monster graph editor early. Just enough to edit easing handles.

## 5. Drawing layers

This is where your brush engine plugs in.

Minimum:

- [ ] Raster paint layer
- [ ] Brush tool
- [ ] Eraser tool
- [ ] Fill tool
- [ ] Brush presets
- [ ] Alpha lock / protect transparency
- [ ] Per-layer undo for strokes
- [ ] Save/load painted content

Since your brush engine is already powerful, the main job is making it behave well inside the timeline/layer system.

## 6. Masks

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

## 7. Selections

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

## 8. Onion skin

The user needs frame-by-frame animation.

Minimum:

- [ ] Previous frame overlay
- [ ] Next frame overlay
- [ ] Onion skin opacity
- [ ] Onion skin frame count
- [ ] Different tint for previous/next frames
- [ ] Frame exposure/hold system

Basic model:

Drawing Layer
Frame 0: drawing
Frame 4: drawing
Frame 8: drawing

Frames hold until the next drawing frame.

This gives you real cel animation without needing a huge system.

## 9. Blend modes

The user needs real compositing.

Minimum group:

- [ ] Normal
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

## 10. Effect stack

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

The important part is not the number of effects. The important part is the **effect stack architecture**.

## 11. Text / shapes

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

## 12. Audio waveform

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

## 13. Preview cache

The user needs playback that does not feel awful.

Minimum:

- [ ] Render current frame
- [ ] Cache rendered frames
- [ ] Invalidate cache when layer/effect/keyframe changes
- [ ] Preview at full/half/quarter resolution
- [ ] Show dropped frames or preview FPS
- [ ] Clear cache button

This can start simple:

Frame changed? Render it.
Frame already cached? Reuse it.
Layer changed? Invalidate affected frame range.

Do not over-engineer at first.

## 14. Export pipeline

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

Do it in this order:

1. Project + composition model
2. Layers
3. Timeline
4. Transforms
5. Keyframes
6. Drawing layers
7. Eraser/fill/selections
8. Onion skin
9. Blend modes
10. Masks
11. Text/shapes
12. Effect stack
13. Audio waveform
14. Preview cache
15. Export
16. Graph/easing polish
