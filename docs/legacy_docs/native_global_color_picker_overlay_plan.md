# Native Global Color Picker Overlay Plan

## Goal

Recreate the shadcn-style eyedropper feedback with native Win32 while keeping
the current Flutter picker contract intact:

```text
Flutter UI
  -> GlobalColorPickerClient
  -> MethodChannel("platform/color_picker")
  -> windows/runner/global_color_picker_plugin.*
  -> Win32 screen sampling + native overlay
  -> MethodResult int ARGB or null
```

The overlay should show, while picking:

- A pixelated circular magnifier near the cursor.
- A clear center sample marker.
- The currently sampled color as a swatch and `#RRGGBB` label under the circle.
- Left click to commit the center pixel.
- Esc or right click to cancel.

This is Windows host glue, not `EngineCore`. Do not move this into the native
renderer, OpenGL passes, or Flutter widgets.

## Current Starting Point

Existing files:

- `windows/runner/global_color_picker_plugin.cpp`
- `windows/runner/global_color_picker_plugin.h`
- `lib/features/editor_shell/application/global_color_picker_client.dart`
- `docs/global_color_picker_fix_plan.md`

Current native behavior:

- `pickGlobalColor` starts a worker thread.
- Worker polls cursor/buttons with `GetCursorPos` and `GetAsyncKeyState`.
- Exact color is sampled with `GetDC(nullptr)` + `GetPixel`.
- Completion posts back through `kCompleteMessage`.

Keep this completion path. The new overlay only adds live visual feedback and
should not change Dart return semantics.

## Ownership

Flutter owns:

- Commands that start/cancel picker mode.
- Applying the returned `EditorColor` to toolbar/brush/editor state.
- Existing busy-state handling and tests.

Windows runner owns:

- Overlay window creation/destruction.
- Global screen capture/sampling.
- Magnifier bitmap rendering.
- Mouse/keyboard polling while the picker is active.
- Returning success/cancel/error through the existing method channel result.

EngineCore owns nothing for this feature.

## Native API Shape

Add small private helpers inside `GlobalColorPickerPlugin` first. Extract a
separate file only if the `.cpp` becomes hard to read.

Suggested private data:

```cpp
struct ScreenSamplePatch {
  POINT center_screen_px;
  int width = 0;
  int height = 0;
  std::vector<uint32_t> bgra_top_down;
  uint32_t center_argb = 0;
};

struct PickerOverlayState {
  HWND hwnd = nullptr;
  SIZE size_px{};
  POINT top_left_screen_px{};
  bool visible = false;
};
```

Suggested private methods:

```cpp
bool CreateOverlayWindow();
void DestroyOverlayWindow();
void HideOverlayWindow();
bool UpdateOverlayAtCursor(POINT cursor_screen_px);
std::optional<ScreenSamplePatch> CaptureSamplePatch(POINT center_screen_px);
POINT ChooseOverlayTopLeft(POINT cursor_screen_px, SIZE overlay_size_px) const;
bool RenderOverlayBitmap(const ScreenSamplePatch& patch, HBITMAP* bitmap_out);
bool PresentOverlayBitmap(HBITMAP bitmap, POINT top_left, SIZE size);
```

Keep methods direct. Do not add a generic overlay manager.

## Overlay Window

Create one borderless popup while picker mode is active:

```cpp
CreateWindowExW(
  WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
  kOverlayClassName,
  L"",
  WS_POPUP,
  ...
)
```

Rules:

- Register a small window class once in the plugin process.
- Do not activate or focus the overlay.
- Do not parent it to the Flutter window; global picker must work outside the
  app bounds.
- Use `UpdateLayeredWindow` with a 32-bit premultiplied ARGB DIB for flicker-free
  updates.
- Use `ShowWindow(hwnd, SW_SHOWNOACTIVATE)` after the first valid bitmap.
- Destroy the window on success, cancel, error, plugin destruction, and worker
  shutdown.

Optional but useful:

- Add `WS_EX_TRANSPARENT` only if hit-testing ever interferes. The overlay should
  normally be offset from the cursor, so it should not need to rely on click-through
  behavior.

## Sampling Strategy

Use physical screen pixels consistently.

Capture order per frame:

1. Read cursor with `GetCursorPos`.
2. Hide or keep the overlay offset so it cannot overlap the sampling rect.
3. Capture the screen patch around the cursor.
4. Render the overlay bitmap from that patch.
5. Move/update the overlay.

Implementation:

- Use `GetDC(nullptr)` for the virtual desktop.
- Use `BitBlt` into a compatible memory DC and top-down 32-bit DIB.
- Capture a small odd-size patch, for example `17 x 17` or `19 x 19` pixels.
- Use the center pixel as the exact live/commit color.
- Convert Windows `COLORREF`/BGRA memory into app ARGB `0xFFRRGGBB`.

Avoid `GetPixel` for every displayed magnifier cell. One `BitBlt` per frame is
cleaner and gives the whole magnifier source in one capture.

Multi-monitor rules:

- Use virtual screen bounds from `SM_XVIRTUALSCREEN`, `SM_YVIRTUALSCREEN`,
  `SM_CXVIRTUALSCREEN`, and `SM_CYVIRTUALSCREEN`.
- Allow negative screen coordinates.
- Clamp capture rects against the virtual desktop.
- If the cursor is near an edge, fill missing patch pixels with transparent black
  or repeat edge pixels. Repeating edge pixels usually looks better.

## Drawing Strategy

Target visual, based on the current shadcn screenshot:

- Circular magnifier, about `96-120 px` diameter.
- Pixelated enlarged cells, not smooth interpolation.
- Thin light rim and subtle dark outside shadow.
- Center cell/marker visible over any sampled content.
- Bottom strip with swatch on the left and `#RRGGBB` text on the right.

Simple GDI path:

1. Create a top-down 32-bit DIB for the full overlay, for example `132 x 156`.
2. Clear it to transparent.
3. Manually write premultiplied BGRA pixels for the circular magnifier:
   - Each source patch pixel becomes an `N x N` block.
   - Clip blocks to a circle mask.
   - Use nearest-neighbor scaling by direct writes, not `StretchBlt`.
4. Draw grid lines by darkening every cell boundary inside the circle.
5. Draw rim and center marker:
   - Use GDI `Ellipse`/`FrameRgn`, or manual alpha pixels for crisper control.
6. Draw swatch rectangle under the circle.
7. Draw hex text with `DrawTextW` or `TextOutW`.

Text:

- Use `CreateFontW` with a small Segoe UI or app-compatible font.
- Label format: uppercase `#RRGGBB`.
- Draw a 1 px dark text shadow or choose text color from luminance so the label
  stays readable.

Premultiplied alpha:

- `UpdateLayeredWindow` expects premultiplied color channels for alpha blending.
- For semi-transparent pixels, store `rgb * alpha / 255`.
- Fully opaque sampled pixels can be copied directly.

## Positioning

Overlay must not cover the sampled pixels.

Preferred placement:

- Default: right and below cursor, with about `18 px` gap.
- If this would leave the virtual desktop, flip left/up.
- Keep the circle away from the cursor hot spot and sampling patch.

Use a pure helper:

```cpp
POINT ChooseOverlayTopLeft(POINT cursor, SIZE overlay, RECT virtual_bounds);
```

This helper is small enough to test manually or with a future native unit seam.
It must handle negative monitor coordinates.

## Worker Loop Changes

Current worker loop sleeps every `8 ms`. Keep polling simple, but avoid wasting
CPU:

- Update overlay only when cursor point changed, or every `16 ms` while active.
- Continue checking Esc/right/left states each loop.
- On left click, capture the latest center pixel again immediately before commit.
- On cancel/error, hide/destroy overlay before completing the Dart result.

Lifecycle:

```text
StartPicker
  -> create overlay window
  -> wait for initiating buttons to release
  -> loop:
       cursor = GetCursorPos
       UpdateOverlayAtCursor(cursor)
       if Esc/right: cancel
       if left: sample center, success
  -> destroy overlay
  -> post completion
```

Do not call Flutter APIs from the worker thread except through the existing posted
completion message path.

## DPI And Coordinates

Use screen pixel coordinates end to end:

- `GetCursorPos` gives screen coordinates.
- `GetDC(nullptr)` samples the screen in device pixels.
- `UpdateLayeredWindow` positions the layered window in screen coordinates.

Before implementation, check `windows/runner/runner.exe.manifest` and current
Flutter runner DPI behavior. If the process is per-monitor DPI aware, the above is
straightforward. If it is not, add the minimum required DPI-awareness fix in the
runner, not in Flutter UI.

Do not mix Flutter logical pixels with picker overlay coordinates.

## Failure Handling

The picker must always complete the pending Dart future.

Failure cases:

- Cannot register overlay window class.
- Cannot create layered overlay window.
- Cannot capture screen DC or DIB.
- `UpdateLayeredWindow` fails.
- Cursor position cannot be read.

Policy:

- If overlay creation fails but screen sampling still works, continue picker mode
  without overlay and log a visible debug line.
- If screen sampling fails at commit time, complete with `PICKER_FAILED`.
- On any terminal path, destroy GDI objects and overlay window before clearing state.
- Keep all existing `ANIMATIONAPP_INPUT_DEBUG` / bridge debug logging gates.

## Resource Cleanup

Every frame:

- Delete temporary `HBITMAP`.
- Delete compatible DCs.
- Release `GetDC(nullptr)` with `ReleaseDC(nullptr, dc)`.
- Restore selected GDI objects before deleting DC/bitmap.

Picker end:

- Destroy overlay HWND on worker thread or marshal destruction consistently to the
  thread that created it.
- Clear overlay state under the existing mutex if shared.
- Keep `StopPickerThread` able to tear down overlay during app shutdown.

Prefer creating and owning the overlay on the picker worker thread. It keeps window
and GDI lifetime local to the polling loop.

## Implementation Phases

### Phase 1: Overlay Skeleton

Tasks:

- Add overlay HWND state and window class registration.
- Create/destroy a transparent layered window during picker mode.
- Present a fixed test bitmap near the cursor.
- Confirm it appears topmost, does not focus, and disappears on cancel/success.

Validation:

- Manual picker start/cancel.
- `flutter build windows --debug`.

### Phase 2: Screen Patch Capture

Tasks:

- Replace `GetPixel`-only live path with `BitBlt` patch capture.
- Preserve exact center `0xFFRRGGBB` commit format.
- Handle virtual desktop edges and negative monitor coordinates.
- Keep existing `SampleScreenArgb` as a fallback or simplify it to use the same
  patch capture helper.

Validation:

- Pick known colors on primary monitor.
- Pick near monitor edges.
- Pick on secondary monitor, including negative-coordinate layouts if available.

### Phase 3: Pixelated Circle Rendering

Tasks:

- Render magnified source cells into a circular mask.
- Add rim, grid, center marker, swatch, and hex label.
- Use premultiplied alpha correctly for `UpdateLayeredWindow`.
- Clamp or flip placement so overlay never leaves the virtual desktop.

Validation:

- Visual match against the shadcn screenshot.
- Confirm sampled center color matches the hex label.
- Confirm overlay does not affect the sampled color.

### Phase 4: Interaction Polish

Tasks:

- Update at roughly 60 Hz only when needed.
- Re-sample immediately on left click before completing.
- Hide overlay before final sample if there is any chance it overlaps the capture
  rect.
- Keep Esc/right-click cancel responsive.
- Keep repeated toolbar click cancellation working.

Validation:

- Start picker, move across light/dark/high-contrast areas.
- Left-click commit updates toolbar and brush color.
- Esc, right-click, and toolbar re-click all cancel and clear Dart active state.

### Phase 5: Diagnostics And Cleanup

Tasks:

- Keep failure logs for overlay create, capture, present, completion post, and
  cleanup.
- Reduce high-frequency per-frame logs unless `ANIMATIONAPP_INPUT_DEBUG` is set
  and a failure happens.
- Re-read the final diff for fake abstractions. Inline helpers that only forward
  one call. And redundant functions that aren't actually used for anything.

Validation:

- `flutter analyze`
- `flutter test -r compact test/features/editor_shell/application/global_color_picker_client_test.dart`
- `flutter test -r compact test/features/editor_shell/application/editor_tool_coordinator_test.dart`
- `flutter test -r compact test/features/editor_shell/application/editor_color_coordinator_test.dart`
- `flutter build windows --debug`

## Manual Acceptance Checklist

- Overlay appears while native picker is waiting.
- Magnifier follows cursor without visible flicker.
- Circle shows blocky nearest-neighbor pixels, not blurry scaled pixels.
- Hex label changes live with cursor movement.
- Swatch matches label.
- Committed color equals the center pixel shown in the magnifier.
- Overlay never samples itself.
- Overlay stays on screen on all monitor edges.
- Picker works outside the Flutter app window.
- Esc/right-click cancel returns `null`.
- Left-click returns opaque ARGB to Dart.
- A failed overlay never leaves the Dart future pending.

## Non-Goals

- No OpenGL rendering for this overlay.
- No Flutter overlay following the mouse.
- No new picker method-channel API unless options are later needed.
- No cross-platform abstraction before a second host implements it.
- No changes to project/composition/native renderer state.
