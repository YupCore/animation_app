# Subplan 06: Brush Tip Preview And Tip Cache

## Scope

Render brush tip preview in engine, including size/shape/image/GIH tip behavior, with smart precompute/cache. Use ImGui/ImGuizmo only for native in-viewport/debug overlay where it fits; production controls stay Flutter.

## Current Anchors

- Brush settings and tip URIs exist in Dart/native.
- Native brush tip decode was split into CPU decode and context-owned GPU upload during streamline phase 06.
- ImGui and ImGuizmo are vendored.
- Right brush panel has tip shape controls.

## Proposed Additions And Why

- `BrushTipPreviewRequest` C ABI struct: size, shape, brush tip uri/hash, frame/layer index for GIH, output dimensions. Needed for versioned preview render command.
- `BrushTipPreviewResult` C ABI struct or texture/readback payload: needed to return preview pixels/texture id through current pixel-buffer architecture.
- `BrushTipPreviewCacheKey`: plain key from brush tip resource revision, size, shape params, output size, and selected GIH cell. Needed to avoid recomputing previews every slider frame.
- `BrushTipPreviewRenderer`: GL owner for preview framebuffer/shader. Justified by separate GPU target/lifetime from paint layer runtime.

Do not make this a generic thumbnail service yet.

## Preview Contract

Brush tip preview is request/response editor feedback, not a per-frame render path:

- Request input: brush size, shape, hardness/spike/superellipse params, tip resource uri/hash, GIH cell or animation frame, output pixel dimensions, background mode.
- Result output: small RGBA preview bytes first, or a texture id later only if measured byte transfer is too expensive.
- Cache key: brush tip resource revision, shape params, size, selected GIH cell, output size, preview background mode.
- Rebuild target: only the brush preview control/subsection should update during preview refresh.

Slider drags may request throttled previews, but committed brush settings remain the durable source of truth. Do not mutate project or paint payload state to render a preview.

## Phase 1: Preview Requirements And Cache Key

- Define exact preview dimensions and what settings affect preview.
- Use brush settings revision/hash instead of comparing entire settings each frame.
- Add CPU tests for key equality and invalidation.

Exit:

- Preview recompute conditions are explicit.

## Phase 2: Native Preview Renderer

- Add GL preview FBO and shader path using existing brush resource upload.
- Render ellipse/superellipse/spike/image/GIH cell tip at requested size.
- Ensure no heap allocation in per-frame preview render; allocation allowed on request/cache miss.
- Optional ImGui/ImGuizmo overlay can draw native debug preview inside viewport; production panel receives pixels/texture through bridge.

Exit:

- Native test/debug path can render nonblank preview.

## Phase 3: Bridge And Flutter Display

- Add explicit `EngineService.requestBrushTipPreview` or command.
- Return PNG/RGBA bytes for small preview first; direct texture can be deferred unless byte transfer is measured bad.
- Show preview in brush panel near tip controls.
- Debounce drag previews and cache final committed settings.

Exit:

- Brush panel preview updates when size/tip shape/tip image changes.

## Phase 4: GIH Tip Handling

- Support selected/animated GIH cell preview.
- Precompute per-cell metadata and optionally downscaled preview textures after loading brush tip resources.
- Do not decode the same GIH file on every settings change.

Exit:

- GIH brush previews are responsive and correct for cell selection/size.

## Validation

- Native CPU key tests.
- WGL preview render test: nonblank, correct dimensions, cache hit on identical request.
- Flutter widget test for preview request throttling with fake service.
