## Media Decoding Pipeline Analysis -- Performance Report

### 1. Key Files and Functions

| File | Path | Purpose |
|------|------|---------|
| **MediaDecodeSession header** | `D:\source\animation_app\EngineCore\include\io\media_decode_session.h` | Public API: `decodeFrameAtSeconds`, `decodeFrameAtIndex` |
| **MediaDecodeSession impl** | `D:\source\animation_app\EngineCore\src\io\media_decode_session.cpp` | Full decode pipeline: FFmpeg demux, decode, HW transfer, swscale conversion |
| **MediaDecoder** | `D:\source\animation_app\EngineCore\src\io\media_decoder.cpp` | Single-frame still image decode (not the video path) |
| **FFmpeg utils** | `D:\source\animation_app\EngineCore\src\io\ffmpeg_utils.h` | `init_once()`, error string helper |
| **MediaSourceResolver** | `D:\source\animation_app\EngineCore\src\rendering\media\media_source_resolver.cpp` | Caller of `MediaDecodeSession`, bridges decode to GL upload |
| **MediaFrameUploadCache** | `D:\source\animation_app\EngineCore\src\rendering\media\media_frame_upload_cache.cpp` | Uploads RGBA pixels to OpenGL texture |
| **MediaFrameUploadCache header** | `D:\source\animation_app\EngineCore\include\rendering\media\media_frame_upload_cache.h` | Upload cache key, alpha mode enum |
| **MediaSourceResolver header** | `D:\source\animation_app\EngineCore\include\rendering\media\media_source_resolver.h` | Session pool, resolve API |
| **HW context headers** | `D:\source\animation_app\EngineCore\vendor\ffmpeg-win64-lgpl\include\libavutil\hwcontext_d3d11va.h` | D3D11VA device/frames context structs |
| **D3D11VA codec header** | `D:\source\animation_app\EngineCore\vendor\ffmpeg-win64-lgpl\include\libavcodec\d3d11va.h` | D3D11VA decoder structures |

---

### 2. Complete Decode Flow (decodeFrameAtSeconds to final texture)

The full path for a single video frame request:

```
MediaSourceResolver::resolveCurrentFramebuffer()          [line 565, media_source_resolver.cpp]
  |
  +--> m_upload_cache.find(upload_key)                    [line 592] -- cache hit? return early
  |
  +--> session->decodeFrameAtSeconds(seconds, &image)     [line 621]
  |      |
  |      +--> Impl::decodeFrameAtSecondsInternal()        [line 718, media_decode_session.cpp]
  |             |
  |             +--> [CACHING] Check current_frame cache   [lines 733-778]
  |             |     If requested frame matches current or pending, return cached RGBA image
  |             |
  |             +--> shouldSeek() / seekToSeconds()        [lines 780-783, 934-962]
  |             |     av_seek_frame() + avcodec_flush_buffers()
  |             |
  |             +--> readNextDecodedFrame()                [lines 964-1040]
  |             |     avcodec_receive_frame() loop
  |             |     av_read_frame() + avcodec_send_packet() loop
  |             |
  |             +--> [HW TRANSFER] convertFrameToRgba()    [lines 1060-1138]
  |                    |
  |                    +--> av_hwframe_transfer_data()     [line 1069]  **GPU->CPU COPY**
  |                    |     D3D11 texture -> CPU YUV buffer
  |                    |
  |                    +--> ensureSwsContext()             [lines 1140-1175]
  |                    |     sws_getCachedContext() with SWS_BILINEAR
  |                    |
  |                    +--> sws_scale()                    [line 1105]  **CPU PIXEL CONVERSION**
  |                    |     YUV (NV12/P010) -> RGBA
  |                    |
  |                    +--> Alpha fill loop                [lines 1129-1133]
  |                    |     Sets alpha=255 for opaque formats
  |                    |
  |                    +--> av_frame_unref(x2)             [lines 1135-1136]
  |
  +--> m_upload_cache.upload(key, image, &fb)             [line 653]
         |
         +--> [VERTICAL FLIP] row-by-row copy            [lines 88-97, media_frame_upload_cache.cpp]
         |     std::copy_n() per row, top-to-bottom -> bottom-to-top
         |
         +--> [ALPHA FILL] Opaque mode alpha=255         [lines 98-102]
         |     Another pass over all pixels if alpha_mode == Opaque
         |
         +--> texture->update(pixels)                    [line 103]
               glTexImage2D / glTexSubImage2D upload to GPU
```

---

### 3. Performance Issues Identified

#### ISSUE #1 (CRITICAL): Mandatory swscale conversion even when HW decode produces RGBA-compatible format
**File:** `D:\source\animation_app\EngineCore\src\io\media_decode_session.cpp`, lines 1060-1137

The `convertFrameToRgba()` function **always** runs `sws_scale()` after the HW frame transfer. The logic is:

1. If HW backend: call `av_hwframe_transfer_data()` to get a CPU-side frame (line 1069)
2. **Always** call `sws_scale()` to convert to `AV_PIX_FMT_RGBA` (line 1105)

The HW transfer produces a frame in the codec's **software surface format** (typically `NV12` / `AV_PIX_FMT_NV12` or `P010` / `AV_PIX_FMT_P010` for H.264/H.265). The swscale call then performs a **full CPU-side YUV-to-RGBA conversion** on every single frame. This is the single most expensive operation in the pipeline for HW-decoded frames.

For 1080p NV12->RGBA, `sws_scale` with `SWS_BILINEAR` must:
- Convert YUV 4:2:0 planar subsampled data to full-resolution RGBA
- Process 1920x1080 pixels = ~8.3MB of output
- This is a pure CPU operation and easily takes 10-30ms depending on CPU

**There is no code path that avoids swscale.** Even if the decoded frame were already RGBA (e.g., for some codecs or future HW backends), the code still runs swscale.

#### ISSUE #2 (CRITICAL): Redundant vertical flip in the upload cache
**File:** `D:\source\animation_app\EngineCore\src\rendering\media\media_frame_upload_cache.cpp`, lines 83-97

```cpp
if (m_flip_scratch.size() != expected_size) {
    m_flip_scratch.resize(expected_size);
}
const std::size_t row_bytes = static_cast<std::size_t>(image.width) * 4u;
for (int y = 0; y < image.height; ++y) {
    const std::size_t src_offset = static_cast<std::size_t>(y) * row_bytes;
    const std::size_t dst_offset = static_cast<std::size_t>(image.height - 1 - y) * row_bytes;
    std::copy_n(
        image.pixels.data() + src_offset,
        static_cast<std::ptrdiff_t>(row_bytes),
        m_flip_scratch.data() + dst_offset);
}
```

Every decoded frame is **copied byte-by-byte** into a flip scratch buffer to reverse row order. For 1080p, this is copying ~8.3MB. This is a pure memcpy that could be done by passing inverted strides to `glTexSubImage2D` (OpenGL supports negative stride via `GL_UNPACK_ROW_LENGTH` + pointer offset), or the flip could be baked into the swscale output by using negative destination strides.

The flip could also be avoided entirely if `sws_scale` were called with negative output stride (passing a pointer to the end of the buffer), converting and flipping in a single pass.

#### ISSUE #3 (HIGH): Second alpha fill pass in upload cache for Opaque mode
**File:** `D:\source\animation_app\EngineCore\src\rendering\media\media_frame_upload_cache.cpp`, lines 98-102

```cpp
if (key.alpha_mode == MediaAlphaMode::Opaque) {
    for (std::size_t i = 3u; i < m_flip_scratch.size(); i += 4u) {
        m_flip_scratch[i] = 255u;
    }
}
```

After the swscale conversion already runs an alpha fill loop (lines 1129-1133 in `media_decode_session.cpp`), the upload cache runs **another** alpha fill loop on the flipped buffer. For 1080p, this iterates over ~2M pixels writing `255` to every 4th byte.

The `convertFrameToRgba()` alpha fill at line 1129 only runs when the source format lacks alpha. But the upload cache runs its alpha fill unconditionally when `alpha_mode == MediaAlphaMode::Opaque`. This means:
- If source has alpha: swscale preserves it, then upload cache overwrites all alpha to 255 (correct but redundant iteration)
- If source lacks alpha: swscale sets alpha to 255, flip copies it, then upload cache sets it to 255 again (triple work)

#### ISSUE #4 (HIGH): AVFrame refcount dance creates unnecessary overhead
**File:** `D:\source\animation_app\EngineCore\src\io\media_decode_session.cpp`, lines 830-841

```cpp
av_frame_unref(candidate_frame.frame);
const int ref_ret = av_frame_ref(candidate_frame.frame, frame);
av_frame_unref(decode_frame.frame);
```

In the decode loop, for every candidate frame, the code:
1. Unrefs the candidate frame
2. Refs the decoded frame into the candidate
3. Unrefs the decode frame

This is an `av_frame_ref` + `av_frame_unref` pair per candidate frame. The `av_frame_ref` copies buffer references (not pixel data), but it still involves atomic refcount operations. A simpler approach would be `av_frame_move_ref()` which is zero-overhead, or simply swapping pointers.

Additionally, inside `convertFrameToRgba()` at line 1135-1136:
```cpp
av_frame_unref(decode_frame.frame);
av_frame_unref(transfer_frame.frame);
```
The decode frame is unref'd **after** the candidate already unref'd it (line 864 does `av_frame_unref(candidate_frame.frame)`). The decode frame was already unreffed at line 832 during the candidate loop iteration. These unrefs may be no-ops on already-clean frames, but they are unnecessary calls.

#### ISSUE #5 (MEDIUM): swscale uses SWS_BILINEAR which is slow for same-size conversion
**File:** `D:\source\animation_app\EngineCore\src\io\media_decode_session.cpp`, line 1158

```cpp
SwsContext* next = sws_getCachedContext(
    sws_context.ctx,
    width, height, source_format,   // input
    width, height, AV_PIX_FMT_RGBA, // output (SAME dimensions)
    SWS_BILINEAR,                    // <-- bilinear scaling
    nullptr, nullptr, nullptr);
```

The input and output dimensions are **identical** (`width, height` -> `width, height`). Bilinear filtering is a scaling algorithm; when there is no scaling, it adds unnecessary per-pixel interpolation overhead. For a pure format conversion (NV12->RGBA with no resize), `SWS_POINT` (nearest neighbor) or `SWS_FAST_BILINEAR` would be significantly faster since no spatial filtering is needed.

#### ISSUE #6 (MEDIUM): std::vector::assign zeroes the entire pixel buffer before swscale overwrites it
**File:** `D:\source\animation_app\EngineCore\src\io\media_decode_session.cpp`, lines 1097-1100

```cpp
out_image->pixels.assign(
    static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u,
    0u);
```

The output buffer is filled with zeros before `sws_scale` writes every byte. For 1080p, this is ~8.3MB of zeroing. The assign + zero-fill is wasted because `sws_scale` fully overwrites all pixels. Using `.resize()` instead of `.assign()` would skip the zeroing (though `resize` may still initialize in debug mode; `reserve` + `data()` + manual size tracking would be truly zero-cost, or better, reuse a persistent buffer).

#### ISSUE #7 (MEDIUM): No frame format shortcut for software decode path
**File:** `D:\source\animation_app\EngineCore\src\io\media_decode_session.cpp`, lines 1065-1081

When `selected_backend == Software`, the code falls through to the same `sws_scale` path. Many software decoders (e.g., `libavcodec` software H.264) decode directly to `AV_PIX_FMT_YUV420P`. If the source format were `AV_PIX_FMT_RGBA` (for some codecs like VP8/VP9 in RGBA), the code would still run `sws_scale` from RGBA to RGBA, which is a wasteful copy through the scaler.

#### ISSUE #8 (LOW): The decode loop may decode frames that will never be used
**File:** `D:\source\animation_app\EngineCore\src\io\media_decode_session.cpp`, lines 810-828

```cpp
if ((current_frame.valid || candidate_valid) &&
    frame_seconds > target_seconds + kTimeEpsilon) {
    ImageRgba8 pending_image;
    if (!convertFrameToRgba(*frame, &pending_image)) { ... }
    pending_frame.valid = true;
    pending_frame.image = std::move(pending_image);
    pending_frame.seconds = frame_seconds;
    pending_frame.frame_index = frame_index;
    break;
}
```

When a frame is decoded that is past the target, it is **converted to RGBA** and stored as the pending frame. If the next request skips past this frame (e.g., the user scrubs forward), the RGBA conversion was wasted work. The pending frame stores the already-converted RGBA image, which means the HW->CPU transfer and swscale run speculatively on frames that may never be displayed.

However, this is somewhat mitigated by the fact that the pending frame cache prevents re-conversion on the next sequential request.

---

### 4. Summary of All Format Conversions in the Decode Path

For a **D3D11VA HW-decoded H.264 NV12 frame**, the complete conversion chain is:

| Step | Location | Operation | Data Size | Notes |
|------|----------|-----------|-----------|-------|
| 1 | `avcodec_receive_frame` | Decode to D3D11 texture (GPU) | N/A (GPU) | HW accelerated, fast |
| 2 | `av_hwframe_transfer_data` | GPU texture -> CPU NV12 buffer | ~3MB for 1080p | GPU readback, **blocking** |
| 3 | `sws_scale` | NV12 CPU -> RGBA CPU | ~3MB read, ~8MB write | **Full CPU conversion**, largest cost |
| 4 | Alpha fill loop | Set A=255 for opaque | ~2M writes | Redundant if codec has no alpha |
| 5 | `std::vector::assign` | Zero-fill output buffer | ~8MB write | Wasted (swscale overwrites) |
| 6 | Flip copy in upload cache | Row reversal via memcpy | ~8MB read + ~8MB write | Could use GL_UNPACK_ROW_LENGTH |
| 7 | Alpha fill in upload cache | Set A=255 for Opaque mode | ~2M writes | Duplicate of step 4 |
| 8 | `texture->update` | CPU RGBA -> GPU texture | ~8MB upload | glTexImage2D/glTexSubImage2D |

**Total data movement per 1080p frame: ~37MB**, dominated by CPU-side copies and conversions.

---

### 5. Top Recommendations (ordered by impact)

1. **Replace `sws_scale` with a dedicated shader-based conversion or `libswresample`-free path.** The GPU already decoded the frame; the NV12-to-RGBA conversion could be done on GPU via a fullscreen shader pass, avoiding the GPU readback entirely. The decoded HW frame could stay on GPU as a texture and be converted to RGBA in a fragment shader.

2. **Use `SWS_FAST_BILINEAR` or `SWS_POINT`** when input and output dimensions are identical (line 1158). This is a quick fix with measurable improvement.

3. **Eliminate the zero-fill** by using `.resize()` instead of `.assign()` with fill value (line 1097-1100), or reuse a persistent buffer.

4. **Eliminate the flip copy** by passing negative strides to `sws_scale` (write bottom-to-top directly), or use `GL_UNPACK_ROW_LENGTH` in the GL upload.

5. **Consolidate the two alpha fill loops** (line 1129 and line 99) into a single pass.

6. **Replace `av_frame_ref`/`av_frame_unref` pairs** with `av_frame_move_ref` (line 831-832).

7. **Skip HW transfer + swscale when the decoded format is already RGBA** by checking `source_format == AV_PIX_FMT_RGBA` and doing a simple memcpy instead.