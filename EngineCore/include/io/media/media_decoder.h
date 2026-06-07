#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct ImageRgba8 {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;
};

// Read a single still image (PNG / JPEG / BMP / TGA / WebP / PSD / HDR / PIC / PNM
// or any other image format ffmpeg's image2 demuxer family supports) from disk
// into a tightly packed RGBA8 buffer. Non-image streams (audio, video with
// multiple frames) are rejected.
bool read_image_rgba8(const char* path, ImageRgba8* out_image);

// Same as the path-based variant but reads from an in-memory byte buffer. The
// buffer must remain valid for the duration of the call. Prefer the overload
// with a source name hint for standalone image bytes.
bool read_image_rgba8(
    const std::uint8_t* bytes,
    std::size_t size,
    ImageRgba8* out_image);

// Memory-backed decode with a source name/extension hint, for callers that read
// bytes from archives or app asset helpers before handing them to ffmpeg. The
// hint is used only for demuxer probing and may be a path-like name such as
// "brush.png" or "assets/textures/noise.png". Some FFmpeg image pipe demuxers
// need this hint even when the byte stream itself has a valid image header.
bool read_image_rgba8(
    const std::uint8_t* bytes,
    std::size_t size,
    const char* source_name_hint,
    ImageRgba8* out_image);

// Encode a single RGBA8 image to memory. `format_hint` selects the encoder and
// must be a non-empty extension-style name: "png", "jpg" / "jpeg", "bmp", "tga"
// / "targa", "webp", "tif" / "tiff", "ppm", "pgm", "pbm", "pnm". Unknown hints
// are rejected; the caller should fall back to the default ("png") rather than
// guessing.
bool write_image_rgba8(
    std::vector<std::uint8_t>* out_bytes,
    const ImageRgba8& image,
    const char* format_hint = "png");

// Encode a single RGBA8 image directly to a file. Same `format_hint` rules as
// the in-memory variant.
bool write_image_rgba8(
    const char* path,
    const ImageRgba8& image,
    const char* format_hint = "png");

} // namespace AnimationAPP
