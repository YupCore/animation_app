# Subplan 03: Raster Image Sequence And Media Panel

## Scope

Import image sequences as media assets and create read-only Raster Layer source layers. Media panel lists imported sequences and supports creating layers from them. Native decode should use stb_image for general formats.

## Current Anchors

- `stb_image` is vendored and already compiled in `EngineCore/src/third_party/stb_impl.cpp`.
- Existing import path decodes PNG/libpng into active paint payload. That is not the target for read-only media layers.
- `LayerKind::Image` exists; user-facing request calls this new layer kind "Raster Layer". Use product label Raster Layer while native can choose exact enum semantics.
- Media panel is a scaffold.

## Proposed Additions And Why

- `MediaAsset` native struct: durable imported media identity, path pattern, frame count, dimensions, fps interpretation, revision. Needed because imported media is project state separate from layer stack.
- `RasterSequenceLayer` or fields on existing `Layer` plus media asset id: needed so a layer can reference read-only media without editable paint payload.
- `ImageFrameDecodeResult` CPU struct: raw RGBA8 frame after stb decode. Needed to separate CPU IO/decode from GL upload and keep context ownership clear.
- `MediaRuntimeTable`: owns decoded/uploaded runtime textures for media assets. Justified by GPU lifetime, disk IO, and frame cache boundary. It must not become a generic asset manager.
- `engine_import_image_sequence`: explicit bridge command. Needed for user import.

Do not copy image sequence data into paint payloads. Do not add a cloud/media repository.

## Media Identity And Handoffs

Media assets are durable project data, while decoded frames and GL textures are runtime data:

- Durable media asset fields: id, display name, source path or path pattern, first frame number, frame count, dimensions, fps interpretation, source revision, missing/offline state.
- Raster source layer fields: layer id, media asset id, source frame offset, playback/range mapping, transform/opacity/effect stack inherited from normal layer behavior.
- Runtime fields: decoded frame pixels, upload texture/FBO, last-used frame, cache residency. These are not serialized.

Track 05 must include media asset id, source frame, source revision, quality/scale, and missing/offline state in source cache keys. Track 08 should keyframe raster layer transform/opacity/effects the same way as paint layers; it should not keyframe media file paths in this feature set.

## Phase 1: Native Media Data

- Add media asset list to `ProjectDocument` if absent.
- Add serializable fields on actual runtime project structs; no duplicate schema.
- Add `LayerKind::Image` or `LayerKind::RasterSource` usage for read-only raster layer. If renaming enum is too much churn, document `Image` as raster source layer for now.
- Add project IO round-trip tests for media asset metadata and layer reference.

Exit:

- Project file can save/load a media asset reference and raster source layer metadata.

## Phase 2: stb Image Decode

- Add CPU decode helper using `stbi_load` to RGBA8.
- Validate dimensions, channel count, file existence, and overflow.
- Keep decoded pixels in a plain vector result.
- Add tests with small fixture images.

Exit:

- Native can decode PNG/JPEG/etc. through stb without GL.

## Phase 3: Image Sequence Import

- From a selected file or directory, detect numeric sequence siblings by basename and frame number.
- Store absolute or project-relative paths according to current project IO policy. Start with absolute paths if project package relocation is out of scope; document deferred relink.
- Create media asset plus raster layer with frame range matching sequence frame count.
- Add media panel import command in Flutter using `file_picker`.

Exit:

- Import creates media asset, layer row, and media panel item.

## Phase 4: Runtime Upload And Rendering

- Add media runtime texture owner that uploads the requested source frame for active timeline frame.
- Add `CompositionRenderer` source resolve for raster media layers alongside paint payloads.
- Apply layer effects and composite the same way as paint source layers.
- Avoid decoding/uploading every frame if active frame did not change.

Exit:

- Scrubbing timeline displays imported sequence frames in viewport.

## Phase 5: Media Panel

- Replace scaffold with asset list, import button, sequence metadata, and "add to timeline" command.
- Keep file picker UX in Flutter, decode/import in native.
- Show missing/offline status from native summary if frame paths cannot be loaded.

Exit:

- Media tab is useful for imported sequences and layer creation.

## Validation

- Native decode tests.
- Native project IO tests for media metadata.
- WGL test: import 2-3 frame sequence, scrub, verify different source pixels.
- Flutter media panel widget tests with fake controller state.
