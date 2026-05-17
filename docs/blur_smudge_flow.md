# Blur And Smudge Brush Flow

Concrete map of the current working flow from Flutter brush settings through C++ stamp packing and GLSL. Use this when checking refactor branches where `Canvas` was split or removed.

## Short Summary

Blur and smudge are not post-processing effects in the current code. They are brush tools implemented as canvas-sampling brush variants.

- Flutter switches active brush settings to `BrushType.smudge` or `BrushType.blur`.
- Flutter sends the whole `BrushSettings` binary payload to the engine.
- C++ stores settings on the active `Canvas`.
- Pointer input routes to the active raster layer `Canvas`.
- `Canvas` samples strokes into packed stamp words.
- `RasterPaintPass` renders one live-canvas-sampling stamp at a time.
- `brush.frag` samples `uCanvasState` from the live destination texture and writes premultiplied color into scratch.
- `composite.frag` composites scratch back over the live canvas.
- MyPaint classic smudge has one extra 256x1 ping-pong smudge-state texture updated by `smudge_state.frag`.

The important invariant: blur and smudge must see already-updated live canvas content during the stroke. They cannot be rendered as a normal batched coverage pass against only the clean stroke-start canvas.

## Flutter Tool Selection

Relevant files:

- `lib/features/toolbar/domain/toolbar_models.dart`
- `lib/features/editor_shell/application/editor_tool_coordinator.dart`
- `lib/features/right_panel/application/right_panel_brush_controller.dart`
- `lib/features/right_panel/presentation/smudge_tool_properties_panel.dart`
- `lib/features/right_panel/presentation/blur_tool_properties_panel.dart`

Tool IDs:

- `ToolId.handMovingRight` is the smudge tool.
- `ToolId.droplet` is the blur tool.
- `ToolId.brush` is regular paint.

`EditorToolCoordinator.selectTool()` does two things:

1. Updates toolbar selected tool.
2. Activates matching brush settings slot:
   - `activateSmudgeTool()` for `ToolId.handMovingRight`
   - `activateBlurTool()` for `ToolId.droplet`
   - `activatePaintTool()` for `ToolId.brush`

The controller keeps separate cached settings:

- `_paintToolSettings`
- `_smudgeToolSettings`
- `_blurToolSettings`

Default smudge settings set:

- `type: BrushType.smudge`
- transparent brush color
- size `42`
- spacing `0.025`
- hardness `0.75`
- smudge mode `SmudgeMode.smear`
- pickup `0.9`
- length `0.45`
- radius `0.5`
- color blend `1.0`

Default blur settings set:

- `type: BrushType.blur`
- transparent brush color
- size `42`
- spacing `0.025`
- hardness `0.65`
- blur strength `0.75`
- blur radius `0.45`

Smudge panel edits:

- `settings.size`
- `settings.smudge.mode`
- `settings.smudge.pickup`
- `settings.smudge.length`
- `settings.smudge.radius`
- `settings.smudge.colorBlend`
- `settings.smudge.transparency`
- `settings.smudge.bucket`

Blur panel edits:

- `settings.size`
- `settings.blur.strength`
- `settings.blur.radius`
- `settings.hardness`
- `settings.spacing`

`brushPanelUpdate()` applies immediately. `brushPanelUpdateDebounced()` updates state immediately but delays engine apply by 75 ms.

## Dart Settings Payload

Relevant files:

- `lib/shared/engine/brush_settings/brush_enums.dart`
- `lib/shared/engine/brush_settings/brush_dynamics.dart`
- `lib/shared/engine/brush_settings/brush_settings.dart`
- `lib/shared/engine/brush_settings_service.dart`
- `lib/shared/engine/engine_service.dart`

Dart enum values must match C++ enum order:

- `BrushType.standard = 0`
- `BrushType.texture = 1`
- `BrushType.smudge = 2`
- `BrushType.blur = 3`

Smudge mode values must also match:

- `smear = 0`
- `dull = 1`
- `blender = 2`
- `kritaSmear = 3`
- `kritaDull = 4`
- `myPaintClassic = 5`

`BrushSettings.writeTo()` writes all fields directly into `BinaryWriter`. Smudge is written before blur:

1. common brush fields
2. masking
3. color dynamics
4. color mix
5. `smudge.writeTo(writer)`
6. `blur.writeTo(writer)`
7. airbrush
8. precision
9. color
10. smoothing and fade

`SmudgeSettings.writeTo()` writes:

1. mode `u32`
2. pickup `ParameterSettings`
3. length `ParameterSettings`
4. radius `ParameterSettings`
5. colorBlend `ParameterSettings`
6. transparency `ParameterSettings`
7. bucket `ParameterSettings`

`BlurSettings.writeTo()` writes:

1. strength `ParameterSettings`
2. radius `ParameterSettings`

`BrushSettingsBridgeClient.apply()` serializes settings, then calls `EngineService.setBrushSettingsCommand(payload)`.

`EngineService` sends that payload through the `engine/lifecycle` MethodChannel command bridge as `EngineCommandType.brushSettingsSet`.

## Pointer Input Path

Relevant files:

- `lib/features/viewport/application/viewport_input_session.dart`
- `lib/shared/engine/engine_input.dart`
- `windows/runner/engine_plugin.cpp`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/src/rendering/renderer.cpp`

Only these selected tools forward viewport pointer input to native brush painting:

- `ToolId.brush`
- `ToolId.handMovingRight`
- `ToolId.droplet`

Pointer events are encoded as `EnginePointerInputBatchV2` with `EnginePointerEvent` records. Dart sends them to MethodChannel `engine/input`, method `pointerBatch`.

Windows host flow:

1. `EnginePlugin::HandleInputCall()` decodes `pointerBatch`.
2. It enqueues `EnginePointerEvent`.
3. Render thread `DrainInputEvents()` calls `engine_post_movement(engine_, &event)`.
4. `engine_post_movement()` validates event and calls `Renderer::handlePointer()`.
5. `Renderer::routePointerToActiveRasterLayer()` finds active editable raster runtime and active `Canvas`.
6. Down calls `Canvas::beginStroke()`.
7. Move calls `Canvas::continueStroke()`.
8. Up/cancel ends or cancels the stroke.

The current code still routes active raster layer painting through `Canvas`. Any branch removing `Canvas` must preserve these responsibilities somewhere else.

## C++ Settings Decode And Storage

Relevant files:

- `EngineCore/include/brush_engine/brush.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/src/rendering/canvas.cpp`

Native enum order:

- `BrushType::Standard = 0`
- `BrushType::Texture = 1`
- `BrushType::Smudge = 2`
- `BrushType::Blur = 3`

Native smudge mode order:

- `Smear = 0`
- `Dull = 1`
- `Blender = 2`
- `KritaSmear = 3`
- `KritaDull = 4`
- `MyPaintClassic = 5`

`BrushSettings::serialize()` reads/writes the same field order as Dart. `SmudgeSettings::serialize()` and `BlurSettings::serialize()` serialize the runtime structs directly, not DTO mirror structs.

Command bridge:

1. `HandleEngineCommand()` receives `ENGINE_COMMAND_BRUSH_SETTINGS_SET`.
2. `DecodePayload()` decodes into `AnimationAPP::BrushSettings`.
3. `canvas->applyBrushSettings(settings)` stores and prepares resources.

## Canvas Stroke Setup

Relevant files:

- `EngineCore/src/rendering/canvas.cpp`
- `EngineCore/src/rendering/raster_paint_targets.cpp`
- `EngineCore/include/rendering/render_target_desc.h`

`Canvas::usesColorScratch()` returns true for:

- `BrushType::Smudge`
- `BrushType::Blur`
- non-default color dynamics
- non-default color mix

For blur and smudge this forces scratch to `GL_RGBA16F`. The shader writes premultiplied color and alpha into scratch.

`Canvas::samplesCanvasColor()` returns true for:

- `BrushType::Smudge`
- `BrushType::Blur`
- non-default color mix

For blur and smudge this enables per-stamp live canvas sampling.

`Canvas::beginStroke()`:

1. Calls `resetStroke()`.
2. Calls `ensureScratchFormat(usesColorScratch())`.
3. If type is smudge and mode is `MyPaintClassic`, allocates/clears smudge-state targets.
4. Copies `clean_source` into `work_dest`.
5. Starts stroke state.
6. Disables force-fade rerender for blur/smudge because they depend on live canvas sampling.

Smudge-state targets are only for MyPaint classic smudge:

- two `256 x 1` `GL_RGBA16F` framebuffers
- `smudge_state_read`
- `smudge_state_write`
- ping-pong via `swapSmudgePingPong()`

## Stamp Sampling And Packing

Relevant files:

- `EngineCore/src/brush_engine/stroke_pipeline.cpp`
- `EngineCore/src/brush_engine/stamp_packing.cpp`
- `EngineCore/include/brush_engine/stroke_pipeline.h`

`Canvas::update()` samples stroke segments with `sample_stroke_segment_catmull_rom()`. That calls `emit_brush_stamp()`.

For each stamp, `emit_brush_stamp()` computes normal brush values: size, opacity, flow, ratio, rotation, scatter, mask, layer, color.

When scratch stores color, it also computes canvas-sampling fields.

For blur:

- `smudgePickup = settings.blur.strength.compute(...)`
- `smudgeRadius = settings.blur.radius.compute(...)`
- length remains `0`
- colorBlend remains `1`
- transparency and bucket remain `0`

For smudge:

- `smudgePickup = settings.smudge.pickup.compute(...)`
- `smudgeLength = settings.smudge.length.compute(...)`
- `smudgeRadius = settings.smudge.radius.compute(...)`
- `smudgeColorBlend = settings.smudge.colorBlend.compute(...)`
- `smudgeTransparency = settings.smudge.transparency.compute(...)`
- `smudgeBucket = settings.smudge.bucket.compute(...)`

For smudge and blur, stroke state also tracks previous dab position:

- `previousDabOffset = previousSmudgeDabPos - finalPos`
- then `previousSmudgeDabPos = finalPos`

For the first smudge stamp only, pickup is forced to `0` so the first dab does not drag uninitialized previous color. Blur does not get this first-stamp pickup suppression.

`append_packed_stamp()` writes 14 `uint32_t` words:

0. position.x as float bits
1. position.y as float bits
2. size as float bits
3. rotation and mask rotation
4. opacity and flow
5. aspect and mask scale
6. layer, mask layer, seed, flips
7. paint color RGBA8
8. mix and darken
9. smudge pickup and length
10. smudge radius and colorBlend
11. stroke direction
12. previous dab offset normalized by stamp size
13. smudge transparency and bucket

Blur reuses the smudge-packed fields. In shader terms:

- blur strength is `vSmudgePickupLength.x`
- blur radius is `vSmudgeRadiusBlend.x`

## Per-Stamp Live Rendering

Relevant files:

- `EngineCore/src/rendering/canvas.cpp`
- `EngineCore/src/rendering/raster_paint_pass.cpp`
- `EngineCore/src/rendering/brush_program_set.cpp`

For `samplesCanvasColor()`, `Canvas::update()` does not batch all stamps together. It loops over stamps:

1. Reads one stamp from `m_instanceData`.
2. Computes a stamp scissor rect.
3. Clears scratch only inside that rect.
4. For MyPaint classic smudge, updates the smudge-state bucket before drawing the stamp.
5. Calls `updateUBO()`.
6. Calls `RasterPaintPass::renderBrushInstances()` for exactly one stamp.
7. Calls `compositeScratchOverLive()` for blur/smudge.

This per-stamp order is critical. Each later stamp samples `work_dest`, which already includes earlier stamps in the same stroke.

`RasterPaintPass::renderBrushInstances()`:

- binds brush settings UBO at binding `0`
- chooses shader variant through `BrushProgramSet::currentBrushProgram()`
- binds `work_dest` color texture to texture unit `6` when the brush samples canvas
- binds MyPaint smudge state texture to texture unit `7` when needed
- uploads packed words into the color mesh
- draws instanced quad(s) into scratch

Shader variant selection:

- `BrushType::Blur` -> `BrushShaderVariant::Blur`
- `BrushType::Smudge` plus mode -> one of:
  - `SmudgeSmear`
  - `SmudgeDull`
  - `SmudgeBlender`
  - `SmudgeKritaSmear`
  - `SmudgeKritaDull`
  - `SmudgeMyPaintClassic`

Shader static defines are injected before compilation:

- `BRUSH_OUTPUT_COLOR = 1`
- `BRUSH_SAMPLES_CANVAS = 1`
- `BRUSH_TOOL = 1` for smudge
- `BRUSH_TOOL = 2` for blur
- `BRUSH_SMUDGE_MODE = 0..5` for smudge variants
- `BRUSH_CANVAS_LINEAR = 1`

Static sampler bindings:

- `uCanvasState` -> texture unit `6`
- `uSmudgeState` -> texture unit `7`

## GLSL Brush Logic

Relevant files:

- `EngineCore/assets/shaders/brush.vert`
- `EngineCore/assets/shaders/brush.frag`
- `EngineCore/assets/shaders/composite.frag`
- `EngineCore/assets/shaders/smudge_state.frag`

### Vertex Shader

`brush.vert` unpacks the 14-word stamp layout.

Important varyings:

- `vPaintColor`
- `vMixDarken`
- `vSmudgePickupLength`
- `vSmudgeRadiusBlend`
- `vStrokeDirection`
- `vPreviousDabOffset`
- `vSmudgeAlphaBucket`
- `vInstanceSize`
- `vInstanceCenter`

`vPreviousDabOffset` is unpacked from normalized snorm16 and multiplied by `aInstanceSize`.

### Fragment Coverage

`brush.frag` first computes brush coverage from texture or procedural dab shape. It applies flow and opacity:

```glsl
coverage *= vFlow * vOpacity;
```

If coverage is zero, fragment is discarded.

### Smudge Fragment Logic

Smudge starts from:

- current canvas color sampled from `uCanvasState`
- paint color, usually transparent for the tool default
- pickup, length, radius, colorBlend
- stroke direction or previous dab offset depending mode

Modes:

- Smear: samples behind the fragment along stroke direction.
- Dull: samples a local footprint near dab center.
- Blender: short trail plus side samples.
- Krita smear: samples using previous dab offset.
- Krita dull: local weighted average.
- MyPaint classic: samples carried bucket color from `uSmudgeState`.

The final smudge strength for normal modes is:

```glsl
smudgeStrength = clamp(pickup * colorRate, 0.0, 1.0);
```

If paint alpha is effectively zero, smudge base color is current canvas color. This is why the Flutter default transparent color works for tool-style smudging.

Smudge output is premultiplied:

```glsl
FragColor = vec4(paintColor * alphaOut, alphaOut);
```

### Blur Fragment Logic

Blur uses:

- `vSmudgePickupLength.x` as strength
- `vSmudgeRadiusBlend.x` as radius
- current canvas color from `uCanvasState`

`sampleBlurColor()` performs a 5x5 weighted blur around `gl_FragCoord` using weights summing to `256`. Radius is:

```glsl
radiusPx = max(1.0, radiusFactor * vInstanceSize * 0.5);
stepUv = radiusPx * 0.5 * uCanvasTexelSize;
```

`applyBlurTool()`:

1. Samples blurred color and alpha.
2. If blurred result is identical to canvas, returns alpha `0`.
3. Otherwise returns `mix(canvasColor, blurred.rgb, strength)` and blurred alpha.

Main shader then multiplies current brush coverage by returned blur alpha. Blur deliberately skips `applyDarkenMix()`.

### Composite

For blur and smudge, `Canvas::update()` calls `compositeScratchOverLive()`.

That pass:

- binds `work_dest`
- enables premultiplied alpha blending:
  - `GL_ONE`
  - `GL_ONE_MINUS_SRC_ALPHA`
- sets `uOutputScratchOnly = 1`
- draws scratch over the existing live work texture

This differs from normal `compositeToCanvas()`, which composites scratch against `clean_source`.

## MyPaint Classic Smudge State

Relevant files:

- `EngineCore/src/rendering/raster_paint_pass.cpp`
- `EngineCore/assets/shaders/smudge_state.frag`

Before drawing a MyPaint classic smudge stamp, `Canvas::update()` calls `updateMyPaintSmudgeBucket()`.

This function reads stamp words:

- stamp center
- stamp size
- smudge length from word `9`
- smudge radius from word `10`
- transparency and bucket from word `13`

It draws `smudge_state.frag` into the write smudge state target.

`smudge_state.frag`:

1. Preserves every bucket except `uBucketIndex`.
2. Samples the live canvas at stamp center and four radius offsets.
3. Applies transparency gate.
4. Mixes sampled color with previous bucket by `uSmudgeLength`.
5. Writes new bucket color and alpha.

After the fullscreen draw, C++ swaps smudge-state read/write. The brush shader then samples `uSmudgeState` at the bucket index for the stamp.

## Refactor Branch Break Checklist

Check these paths first when blur/smudge break after architecture changes:

1. Tool activation still sends `BrushType::smudge` and `BrushType::blur`, not just a UI tool ID.
2. Dart and C++ serialization field order still matches exactly, especially smudge before blur.
3. Dart/C++ enum numeric values still match for `BrushType` and `SmudgeMode`.
4. Active paint target still routes pointer events to the same runtime surface that owns the brush settings.
5. Replacement for `Canvas::usesColorScratch()` still forces RGBA scratch for blur and smudge.
6. Replacement for `Canvas::samplesCanvasColor()` still detects blur and smudge.
7. Begin-stroke still copies clean/base canvas into live work canvas before first dab.
8. Blur/smudge still render one stamp at a time with scratch clear and live composite after each stamp.
9. `uCanvasState` still binds to the live work texture, not the clean stroke-start texture and not the final composition output.
10. Blur/smudge still call the live composite path equivalent to `compositeScratchOverLive()`, not the normal clean-source composite path.
11. Shader variant selection still maps blur to `BRUSH_TOOL = 2` and smudge to `BRUSH_TOOL = 1`.
12. Static sampler binding still maps `uCanvasState` to texture unit `6`.
13. Packed stamp words `9`, `10`, `12`, and `13` are still generated and matched by vertex attributes.
14. First smudge stamp still has pickup forced to zero; blur should not be suppressed that way.
15. MyPaint classic still allocates, clears, updates, binds, and swaps the 256x1 smudge-state ping-pong textures.
16. GL state after each pass restores expected blend mode. Brush scratch draw uses additive blend; live composite uses premultiplied over.
17. Dirty/scissor rects still cover blur sample radius. Current code uses `stampSize * 0.5 + 10`.
18. If the new architecture has effect stacks, make sure blur/smudge are not routed through that post-effect path. Current blur/smudge are brush strokes, not layer effects.

## Minimal Smoke Tests

Manual checks for a refactor branch:

1. Paint an opaque colored stroke.
2. Select blur tool, draw across the edge. Expected: edge softens under stroke path, no black/transparent paint appears.
3. Select smudge tool with transparent tool color. Expected: pixels drag along stroke direction.
4. Set smudge mode to Krita smear. Expected: previous-dab offset visibly drags pixels, especially on sharp color edges.
5. Set smudge mode to MyPaint classic with one bucket. Expected: carried color persists between dabs and changes as the stroke moves.
6. Draw a long blur stroke over a high-contrast line. Expected: later dabs see already-blurred pixels, producing progressive blur. If every dab samples only the original line, live-canvas sampling path is broken.
