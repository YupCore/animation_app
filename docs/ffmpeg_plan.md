# Plan: Drop libzip/stb/zlib/libpng, route media through ffmpeg, custom STORE-only ZIP for abtt

## Goal
Remove the four vendored compression/image libraries, route all image+video decoding through a single ffmpeg-backed `media_decoder`, and replace the libzip usage on `.abtt` with a hand-rolled STORE-only ZIP container. Existing `.aapp` project files stay byte-compatible. No Flutter changes in this plan.

## Scope decisions (confirmed)
- **Engine scope only.** No new method channels, no Dart/UI work, no `engine_import_media` ABI.
- **`.aapp` stays byte-compatible.** PNG bytes inside the binary container stay PNG bytes; we just produce them with ffmpeg instead of libpng. `kProjectFileVersion` does not bump.
- **ffmpeg vendoring:** link the existing prebuilt tree at `EngineCore/vendor/ffmpeg-win64-lgpl/` and copy its DLLs into the build output.
- **zlib in `.abp`:** drop the compression layer. `.abp` becomes `BRSH` magic + size + raw zpp::serializer bytes.

---

## Directory placement

| Concern | Location | Why |
|---|---|---|
| New ffmpeg-backed decoder | `EngineCore/include/io/media_decoder.h` + `EngineCore/src/io/media_decoder.cpp` | Sits next to the other IO adapters (`png_io`, `animated_brush_tip_loader`, `project_io`). Name describes purpose, not implementation, so the backend can change. |
| Custom STORE-only ZIP reader/writer | `EngineCore/include/utils/zip_container.h` + `EngineCore/src/utils/zip_container.cpp` (replaces `zip_util.{h,cpp}`) | Same folder as the old `zip_util`, but renamed so the new C++ types are unambiguous. |
| Python abtt normalizer | `tools/abtt_to_store_zip.py` | Matches the existing tools convention (`extract_icons.py`, `rebuild_project_structure.py`). |
| ffmpeg CMake glue | `EngineCore/CMakeLists.txt` (in-tree edit) | Single root CMake; do not create a new sub-CMake just for the link options. |

Names of internal types:
- `AnimationAPP::MediaDecoder` (static-only, mirrors `ZipUtil` style)
- `AnimationAPP::ZipWriter`, `AnimationAPP::ZipReader`, `AnimationAPP::ZipEntry`

---

## Phase A: Wire ffmpeg into CMake

**Files touched:** `EngineCore/CMakeLists.txt`, `.gitmodules` (note only — ffmpeg stays a prebuilt tree, not a submodule).

1. After the libzip block, add:
   ```cmake
   # ffmpeg setup (Windows prebuilt, dynamic link)
   set(FFMPEG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor/ffmpeg-win64-lgpl")
   set(FFMPEG_LIB_DIR "${FFMPEG_DIR}/lib")
   set(FFMPEG_DLL_DIR "${FFMPEG_DIR}/bin")
   set(FFMPEG_INCLUDE_DIR "${FFMPEG_DIR}/include")
   list(APPEND FFMPEG_LIBRARIES
       "${FFMPEG_LIB_DIR}/avformat.dll.a"
       "${FFMPEG_LIB_DIR}/avcodec.dll.a"
       "${FFMPEG_LIB_DIR}/avutil.dll.a"
       "${FFMPEG_LIB_DIR}/swscale.dll.a"
       "${FFMPEG_LIB_DIR}/swresample.dll.a"
   )
   ```
2. Add `vendor/ffmpeg-win64-lgpl/include` to the engine's `target_include_directories` (private, behind `if(WIN32)`).
3. Add the five `FFMPEG_LIBRARIES` entries to `target_link_libraries` on the desktop branch (and an Android stub branch later when we wire it up; for now an `# error` on non-Windows is acceptable per the "Android deferred" posture).
4. Post-build `add_custom_command` to copy `avformat-*.dll`, `avcodec-*.dll`, `avutil-*.dll`, `swscale-*.dll`, `swresample-*.dll` from `${FFMPEG_DLL_DIR}` next to `AnimationAPP.dll` and into the Flutter build's executable dir. Use glob since the version suffix varies between builds.
5. **Verification:** `cmake --build --preset x64-debug` succeeds; `where link` shows the new DLLs in the output dir.

---

## Phase B: Build the ffmpeg-backed `media_decoder`

**New files:** `EngineCore/include/io/media_decoder.h`, `EngineCore/src/io/media_decoder.cpp`.

Public API (static class, mirrors `ZipUtil`):
```cpp
namespace AnimationAPP {
struct ImageRgba8 { int width = 0; int height = 0; std::vector<std::uint8_t> pixels; };

// Read a single still image (PNG/JPEG/BMP/TGA/GIF/WebP/PSD/HDR/PIC/PNM) from disk.
bool read_image_rgba8(const char* path, ImageRgba8* out_image);
bool read_image_rgba8(const std::uint8_t* bytes, std::size_t size, ImageRgba8* out_image);

// Encode a still image to memory as PNG (default) or other format by extension hint.
bool write_image_rgba8(std::vector<std::uint8_t>* out_bytes, const ImageRgba8& image,
                       const char* format_hint = "png");
} // namespace AnimationAPP
```

Implementation rules:
- `read_image_rgba8` uses `avformat_open_input` + `avcodec_open2` + `sws_scale` to RGBA8. Reject non-image streams.
- Force channel count to 4 on output; if source is grayscale or RGB, expand with `sws_scale`'s `SWS_ALPHA_OPAQUE` / explicit RGBA conversion.
- Free all ffmpeg resources with RAII (small `FfmpegPacket`, `FfmpegFrame`, `FfmpegFormatContext` structs that wrap the C types in their destructors).
- `write_image_rgba8` uses `avformat_alloc_output_context2` + `avio_open_dyn` + an in-memory `AVIOContext` writer that fills the `std::vector<uint8_t>`. Image-only formats; for `png` it must match libpng's prior byte layout as closely as ffmpeg allows (filter=None, compression level 9 — verify with a round-trip test).
- Single-threaded init, no global state. Use `av_log_set_level(AV_LOG_ERROR)` once on first call.

**New test:** `EngineCore/tests/media_decoder_test.cpp` (added to `engine_core_tests`).
- Read a synthetic PNG written by ffmpeg, assert pixel match.
- Read a synthetic JPEG (written by ffmpeg with quality 90), assert RGBA8 conversion.
- Round-trip `write_image_rgba8` → `read_image_rgba8` and check byte-for-byte pixel match.
- Negative cases: corrupt bytes, missing file, wrong format.

---

## Phase C: Replace stb consumers

**Files touched (call-site changes only, the loader is in Phase B):**
- `EngineCore/src/rendering/raster/brush_tool_state.cpp` — `loadNoiseMap` switches from `stbi_load_from_memory` to `MediaDecoder::read_image_rgba8(bytes, size, &img)`. Same channel selection, same GL upload.
- `EngineCore/src/brush_engine/brush_runtime_resources.cpp` — `load_brush_texture_2d` switches to `MediaDecoder::read_image_rgba8`. Keep the 1/3/4-channel branching (`GL_R8` / `GL_RGB8` / `GL_RGBA8`).
- `EngineCore/src/engine/engine_command_handler.cpp` — `BuildStaticAssetPreview` switches from `stbi_load` to `MediaDecoder::read_image_rgba8(path, …)`.
- `EngineCore/src/utils/icon_lib.cpp` — `LoadIcon` / `LoadIconFromMem` switch to `MediaDecoder::read_image_rgba8`. (ffmpeg supports PNG/ICO; if any icon assets are non-PNG, the loader must be told the format. We will audit and standardize on PNG for embedded icons.)
- `EngineCore/src/io/animated_brush_tip_loader.cpp::decodeABTT` — switch the embedded PNG decode to `MediaDecoder::read_image_rgba8` (after Phase E swaps the ZIP reader).

**Files removed:**
- `EngineCore/src/third_party/stb_impl.cpp` — deleted.
- `EngineCore/vendor/stb/` — directory deleted (use `git rm -r`).
- `EngineCore/CMakeLists.txt` — remove `${CMAKE_CURRENT_SOURCE_DIR}/vendor/stb` from `target_include_directories`.

**Tests touched:** none should break; existing tests for these paths use the engine's higher-level API, not stb directly.

---

## Phase D: Replace libpng consumers

**Files touched:**
- `EngineCore/src/io/png_io.cpp` — **delete file.** The public `read_png_rgba8` / `write_png_rgba8` API moves to `media_decoder.h` with identical signatures, so callers do not change.
- `EngineCore/include/io/png_io.h` — **delete file.** Replaced by `media_decoder.h`.
- `EngineCore/include/utils/utilities.h` — **remove** the `WritePNG` / `PngMemoryWriter` / `PngWriteCallback` block (confirmed dead code). Update the `ChannelsToColorType` reference if anything still uses it (grep first; expected zero).
- `EngineCore/src/io/project_io.cpp` — change `read_png_rgba8` / `write_png_rgba8` includes to `media_decoder.h`. The call signatures stay identical.
- `EngineCore/src/io/project_runtime_payload_io.cpp` — same.
- `EngineCore/src/project/renderer_project_session_io_payloads.cpp` — same.
- `EngineCore/CMakeLists.txt` — remove the libpng setup block (lines 54-65 in the current file), remove `vendor/lpng1653` from includes, remove `png_static` and `zlibstatic` from link libraries (zlib removal is Phase F; we leave `zlibstatic` here only if libpng still needs it transitively, but with libpng gone both go).

**New CMake behavior:** `media_decoder.cpp` includes `<libavformat/avformat.h>` etc. directly. No `find_package(PNG)` calls remain anywhere.

**Verification:** `EngineCore/tests/image_import_test.cpp` and `EngineCore/tests/project_io_test.cpp` must pass unchanged (the public API is byte-compatible).

---

## Phase E: Replace libzip with custom STORE-only ZIP

**Files touched:**
- `EngineCore/include/utils/zip_util.h` — **delete.** Replaced by `zip_container.h`.
- `EngineCore/src/utils/zip_util.cpp` — **delete.** Replaced by `zip_container.cpp`.
- `EngineCore/src/io/animated_brush_tip_loader.cpp` — switch `ZipUtil::*` calls to the new API. Drop `#include <zip.h>` (none here, only in the old wrapper).

**New files:** `EngineCore/include/utils/zip_container.h`, `EngineCore/src/utils/zip_container.cpp`.

Following the guidance you provided, the writer/reader is a deliberately tiny subset:

```cpp
namespace AnimationAPP {
struct ZipEntry {
    std::string path_in_zip;        // normalized, forward slashes, no leading '/'
    std::uint64_t size = 0;         // uncompressed size
    std::uint32_t crc32 = 0;
    std::uint64_t local_header_offset = 0;  // writer-internal
    std::vector<std::uint8_t> data; // reader: holds entry bytes
};

class ZipWriter {
public:
    void add_entry(const std::string& path_in_zip,
                   const std::uint8_t* data, std::size_t size);  // computes CRC32
    void add_entry(const std::string& path_in_zip,
                   std::vector<std::uint8_t> data);              // moves
    bool finish_to_file(const std::string& path) const;
    bool finish_to_bytes(std::vector<std::uint8_t>* out) const;
};

class ZipReader {
public:
    static bool open_from_file(const std::string& path, ZipReader* out,
                               std::string* out_error);
    static bool open_from_bytes(const std::uint8_t* bytes, std::size_t size,
                                ZipReader* out, std::string* out_error);
    ~ZipReader();
    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;
    std::size_t entry_count() const;
    const ZipEntry& entry_at(std::size_t i) const;
    bool find_entry(const std::string& path_in_zip, ZipEntry* out) const;
private:
    // owns parsed central directory + lazy entry data buffers
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
```

**Implementation rules (per your guidance):**
- STORE only (compression method = 0).
- Manual little-endian writers (`write_u16_le`, `write_u32_le`, `write_u64_le`) — no packed structs.
- UTF-8 flag (general purpose bit 11) set in both local and central directory headers.
- Local file header + raw bytes, then central directory, then EOCD. No data descriptors, no extra fields (no ZIP64 — reject at the API level with a clear error).
- Path normalization: backslashes → forward slashes, strip drive letters, reject `..` and absolute paths, reject `path.size() == 0`.
- CRC-32 is mandatory. Use a hand-rolled table-driven CRC-32 (poly `0xEDB88320`, the standard zip CRC). Place in `core/byte_io.h` or a new `core/crc32.h` so it's reusable.
- Classic ZIP 32-bit limits enforced in the writer: `size < 0xFFFFFFFF`, total archive < 4 GiB, central directory offset < 4 GiB, entry count ≤ 65535.
- Reader tolerates ZIP64 records only enough to refuse them with a clear "ZIP64 not supported" error, since the writer never produces them.
- Reader validates: signature bytes (`PK\x03\x04`, `PK\x01\x02`, `PK\x05\x06`), version needed to extract ≥ 20, method == 0, no encryption flag, no data-descriptor flag, byte counts consumed match the central directory, no trailing bytes.
- No streaming/patching local headers. The writer takes complete entry data before writing the local header, so CRC + size are known up front.

**New test:** `EngineCore/tests/zip_container_test.cpp` (added to `engine_core_tests`).
- Write three entries, read back, assert paths/sizes/CRCs/pixels match.
- Round-trip the existing `paint_splats.abtt` through the reader and confirm same `*.metadata.txt` + `*.png` payload bytes.
- Negative cases: trailing garbage after EOCD, truncated EOCD, mismatched CRC, unknown compression method, encrypted flag set, data descriptor flag set, ZIP64 extra field present, path with backslashes, absolute path, `..` escape, empty path.

**Files removed:**
- `EngineCore/vendor/libzip/` — directory deleted.
- `EngineCore/CMakeLists.txt` — remove libzip setup block (lines 35-52), `vendor/libzip/lib` from includes (line 155), and `libzip::zip` from `target_link_libraries` (lines 218, 231).
- `EngineCore/tests/CMakeLists.txt` — same removals mirrored for the test target.

---

## Phase F: Remove zlib

**Files touched:**
- `EngineCore/include/utils/compression.h` — **delete.** No callers after `brush_preset.h` is updated.
- `EngineCore/include/brush_engine/brush_preset.h` — `BrushPreset::serialize` and `deserialize`:
  - Drop the `compress2` / `uncompress` calls.
  - Wire format: `BRSH` magic (4 bytes) + payload size (u32 LE) + raw `zpp::serializer` bytes.
  - Bump `BRUSH_FILE_VERSION` (or whatever internal version constant) and update the format documentation comment.
- `EngineCore/scripts/decode_brush.py` — already broken (assumes msgpack). Out of scope, but **add a `tools/abp_uncompressed_migration.py`** in a follow-up if you want to salvage it. Note: leave a clear comment in `brush_preset.h` saying the Python tool needs to be re-pointed at the new on-disk format.

**Files removed:**
- `EngineCore/vendor/zlib/` — directory deleted.
- `EngineCore/CMakeLists.txt` — remove the zlib setup block (lines 22-33) and `zlibstatic` from `target_link_libraries` (line 233).

**New test:** extend `EngineCore/tests/brush_preset_store_test.cpp` with a round-trip that asserts the on-disk bytes start with `BRSH` followed by a u32 size, and that the size matches the following payload length exactly.

---

## Phase G: Python abtt normalizer

**New file:** `tools/abtt_to_store_zip.py`.

A small stdlib-only Python 3 script. The existing abtt files are already ZIPs; the script's job is to:
1. Read each `.abtt` file under `EngineCore/assets/brush_resources/`.
2. Parse the central directory (stdlib `zipfile.ZipFile`).
3. Re-emit a fresh ZIP with `ZIP_STORED` for every entry, using the same deflate-to-store conversion logic in your guidance.
4. Verify the rewritten archive round-trips: same path list, same entry bytes, same CRC32.
5. Optional dry-run flag (`--check`) for CI.
6. Optional `--backup` to write a `.bak.abtt` next to each input the first time.

It is a single file, no third-party deps, runnable on Windows / macOS / Linux:
```text
python tools/abtt_to_store_zip.py --check EngineCore/assets/brush_resources/
python tools/abtt_to_store_zip.py EngineCore/assets/brush_resources/
```

The script does **not** need libzip/stb/zlib/libpng on the host; it uses only Python's `zipfile` and `struct` modules.

After the script runs once and the .abtt files are normalized, Phase E's writer produces identical bytes — verified by Phase E's test.

---

## Cross-cutting: build, tests, validation

**Build cleanup (one-shot edit to `EngineCore/CMakeLists.txt`):**
- Delete zlib, libpng, libzip `add_subdirectory` blocks and their `cache variables`.
- Delete `vendor/stb`, `vendor/libpng`, `vendor/zlib`, `vendor/libzip` from `target_include_directories`.
- Delete `zlibstatic`, `png_static`, `libzip::zip` from `target_link_libraries` (both desktop and Android branches; Android becomes a stub for now).
- Keep `vendor/json`, `vendor/serializer`, `vendor/glm`, `vendor/glad`, `vendor/miniaudio`, `vendor/imgui`, `vendor/imguizmo`, `vendor/googletest`.

**Test target cleanup (`EngineCore/tests/CMakeLists.txt`):**
- Same removals mirrored.
- `engine_core_tests` should now be able to compile and run `animated_brush_tip_loader_test.cpp` and `engine_command_test.cpp` (they're currently excluded). After Phase E lands, remove the `EXCLUDE_FROM_ALL` exclusions on those files and add them to `CORE_SUPPORT_SOURCES` — this exercises the new `ZipReader` directly under the non-GL test binary.

**Update `.gitignore`:** add `EngineCore/vendor/ffmpeg-win64-lgpl/bin/*.dll` build-output copies if they end up in source tree (post-build copy target is `build/`, not source, so this is likely a no-op).

**Documentation:**
- `docs/native_core.md` line 75 (image import section): note that the image decoder is ffmpeg-backed, and that PNGs inside `.aapp` are still PNG bytes on disk for backward compatibility.
- `docs/cpp_flutter_bridge.md`: no change — the bridge model is unchanged.
- `AGENTS.md`: under "Current Wired Slice", replace any stale reference to libzip/png. Add a line: "Image/video decoding is single-sourced through `MediaDecoder` (ffmpeg-backed). PNG encoding for `.aapp` raster chunks is ffmpeg-based; the on-disk format is unchanged."

**Per-phase verification gate** (the AGENTS.md "verify the solution if possible" rule):
- After each phase, run:
  ```cmd
  cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug"
  cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests"
  ```
- After Phase G: `python tools/abtt_to_store_zip.py --check` returns 0.

---

## Out of scope (explicit non-goals for this plan)

- **No Flutter method-channel changes.** `engine_import_image` stays as-is. A future plan wires `MediaDecoder` into a new `engine_import_media` and a new Dart `MediaImportController`.
- **No project file migration.** `.aapp` is byte-compatible across this change.
- **No platform expansion.** ffmpeg linking is Windows-only initially; Android/Linux/macOS paths get a compile-time `#error` directing devs to the new vendor location.
- **No SVG/PDF/RAW support.** ffmpeg does not decode these; the user-import whitelist does not grow.
- **No `.abr` (Photoshop brushes) support.** Out of scope per current state.
- **No streaming/partial ZIP read.** Reader and writer both require complete entry data up front.
- **No ZIP64.** Rejected at the API. If we ever need >4 GiB entries, revisit with a ZIP64 extra-field plan.
- **No zlib re-implementation.** `.abp` is uncompressed from now on.
- **`scripts/decode_brush.py` repair.** The script was already broken (msgpack vs. zpp). Flagged for a follow-up.

---

## Suggested phase order and dependencies

```
A (CMake / ffmpeg link)
└── B (media_decoder implementation)
    ├── C (stb consumers → media_decoder)
    ├── D (libpng consumers → media_decoder)
    │   └── F (zlib removal — depends on D, since png_io was a transitive user)
    └── E (libzip → custom ZIP; abtt loader uses Phase B + Phase E together)
        └── G (Python abtt normalizer — depends on E's test passing on the rewritten assets)
```

Estimated file count to touch or create: ~6 new (media_decoder, zip_container, 2 tests, 1 Python script, CMake edits), ~12 modified, ~5 deleted (png_io, zip_util, compression, stb_impl, plus the four vendor trees).