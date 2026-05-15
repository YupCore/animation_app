#include "io/png_io.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include <png.h>

namespace AnimationAPP {

namespace {

struct PngMemoryReader {
    const std::uint8_t* bytes = nullptr;
    std::size_t size = 0u;
    std::size_t offset = 0u;
};

struct PngMemoryWriter {
    std::vector<std::uint8_t>* bytes = nullptr;
};

bool image_layout_is_valid(const ImageRgba8& image) {
    if (image.width <= 0 || image.height <= 0) {
        return false;
    }
    const std::size_t width = static_cast<std::size_t>(image.width);
    const std::size_t height = static_cast<std::size_t>(image.height);
    if (width > (std::numeric_limits<std::size_t>::max() / 4u)) {
        return false;
    }
    const std::size_t row_bytes = width * 4u;
    if (height > (std::numeric_limits<std::size_t>::max() / row_bytes)) {
        return false;
    }
    return image.pixels.size() == row_bytes * height;
}

void png_read_memory_callback(png_structp png, png_bytep out_bytes, png_size_t bytes_to_read) {
    PngMemoryReader* reader = static_cast<PngMemoryReader*>(png_get_io_ptr(png));
    if (!reader || !out_bytes) {
        png_error(png, "png read callback invalid state");
        return;
    }
    if (bytes_to_read > reader->size ||
        reader->offset > reader->size - static_cast<std::size_t>(bytes_to_read)) {
        png_error(png, "png read callback out of bounds");
        return;
    }
    std::memcpy(
        out_bytes,
        reader->bytes + reader->offset,
        static_cast<std::size_t>(bytes_to_read));
    reader->offset += static_cast<std::size_t>(bytes_to_read);
}

void png_write_memory_callback(png_structp png, png_bytep data, png_size_t length) {
    PngMemoryWriter* writer = static_cast<PngMemoryWriter*>(png_get_io_ptr(png));
    if (!writer || !writer->bytes || !data) {
        png_error(png, "png write callback invalid state");
        return;
    }
    const std::size_t current_size = writer->bytes->size();
    const std::size_t add_size = static_cast<std::size_t>(length);
    if (add_size > (std::numeric_limits<std::size_t>::max() - current_size)) {
        png_error(png, "png write callback overflow");
        return;
    }
    writer->bytes->resize(current_size + add_size);
    std::memcpy(writer->bytes->data() + current_size, data, add_size);
}

void png_flush_memory_callback(png_structp) {}

bool decode_png_rgba8_memory(
    const std::uint8_t* png_bytes,
    std::size_t png_size,
    ImageRgba8* out_image) {
    if (!out_image || !png_bytes || png_size < 8u) {
        return false;
    }
    if (png_sig_cmp(const_cast<png_bytep>(png_bytes), 0, 8) != 0) {
        return false;
    }

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png) {
        return false;
    }
    png_infop info = png_create_info_struct(png);
    if (!info) {
        png_destroy_read_struct(&png, nullptr, nullptr);
        return false;
    }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, nullptr);
        return false;
    }

    PngMemoryReader reader;
    reader.bytes = png_bytes;
    reader.size = png_size;
    reader.offset = 0u;
    png_set_read_fn(png, &reader, png_read_memory_callback);

    png_read_info(png, info);

    const png_uint_32 png_width = png_get_image_width(png, info);
    const png_uint_32 png_height = png_get_image_height(png, info);
    const int bit_depth = png_get_bit_depth(png, info);
    const int color_type = png_get_color_type(png, info);

    if (bit_depth == 16) {
        png_set_strip_16(png);
    }
    if (color_type == PNG_COLOR_TYPE_PALETTE) {
        png_set_palette_to_rgb(png);
    }
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) {
        png_set_expand_gray_1_2_4_to_8(png);
    }
    if (png_get_valid(png, info, PNG_INFO_tRNS) != 0) {
        png_set_tRNS_to_alpha(png);
    }
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(png);
    }
    if ((color_type & PNG_COLOR_MASK_ALPHA) == 0) {
        png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    }

    png_read_update_info(png, info);

    const png_uint_32 width = png_get_image_width(png, info);
    const png_uint_32 height = png_get_image_height(png, info);
    if (width == 0u || height == 0u) {
        png_destroy_read_struct(&png, &info, nullptr);
        return false;
    }
    if (width > static_cast<png_uint_32>(std::numeric_limits<int>::max()) ||
        height > static_cast<png_uint_32>(std::numeric_limits<int>::max())) {
        png_destroy_read_struct(&png, &info, nullptr);
        return false;
    }

    const std::size_t width_size = static_cast<std::size_t>(width);
    const std::size_t height_size = static_cast<std::size_t>(height);
    if (width_size > (std::numeric_limits<std::size_t>::max() / 4u)) {
        png_destroy_read_struct(&png, &info, nullptr);
        return false;
    }
    const std::size_t row_bytes = width_size * 4u;
    if (height_size > (std::numeric_limits<std::size_t>::max() / row_bytes)) {
        png_destroy_read_struct(&png, &info, nullptr);
        return false;
    }

    ImageRgba8 image;
    image.width = static_cast<int>(width);
    image.height = static_cast<int>(height);
    image.pixels.resize(row_bytes * height_size);

    std::vector<png_bytep> rows(height_size);
    for (std::size_t row = 0; row < height_size; ++row) {
        rows[row] = image.pixels.data() + row * row_bytes;
    }

    png_read_image(png, rows.data());
    png_read_end(png, nullptr);
    png_destroy_read_struct(&png, &info, nullptr);

    *out_image = std::move(image);
    return true;
}

bool encode_png_rgba8_memory(
    const ImageRgba8& image,
    std::vector<std::uint8_t>* out_png_bytes) {
    if (!out_png_bytes || !image_layout_is_valid(image)) {
        return false;
    }

    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png) {
        return false;
    }
    png_infop info = png_create_info_struct(png);
    if (!info) {
        png_destroy_write_struct(&png, nullptr);
        return false;
    }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        return false;
    }

    out_png_bytes->clear();
    PngMemoryWriter writer{out_png_bytes};
    png_set_write_fn(png, &writer, png_write_memory_callback, png_flush_memory_callback);

    png_set_compression_level(png, 9);
    png_set_filter(png, 0, PNG_ALL_FILTERS);
    png_set_compression_mem_level(png, 9);
    png_set_compression_window_bits(png, 15);

    png_set_IHDR(
        png,
        info,
        static_cast<png_uint_32>(image.width),
        static_cast<png_uint_32>(image.height),
        8,
        PNG_COLOR_TYPE_RGBA,
        PNG_INTERLACE_NONE,
        PNG_COMPRESSION_TYPE_BASE,
        PNG_FILTER_TYPE_BASE);
    png_write_info(png, info);

    const std::size_t row_bytes = static_cast<std::size_t>(image.width) * 4u;
    std::vector<png_bytep> rows(static_cast<std::size_t>(image.height));
    for (std::size_t row = 0; row < rows.size(); ++row) {
        rows[row] = const_cast<png_bytep>(image.pixels.data() + row * row_bytes);
    }
    png_write_image(png, rows.data());
    png_write_end(png, nullptr);
    png_destroy_write_struct(&png, &info);
    return true;
}

} // namespace

bool read_png_rgba8(const char* path, ImageRgba8* out_image) {
    if (!path || !*path || !out_image) {
        return false;
    }
    FILE* file = std::fopen(path, "rb");
    if (!file) {
        return false;
    }
    if (std::fseek(file, 0, SEEK_END) != 0) {
        std::fclose(file);
        return false;
    }
    const long size_long = std::ftell(file);
    if (size_long <= 0) {
        std::fclose(file);
        return false;
    }
    if (std::fseek(file, 0, SEEK_SET) != 0) {
        std::fclose(file);
        return false;
    }

    std::vector<std::uint8_t> file_bytes(static_cast<std::size_t>(size_long));
    if (std::fread(file_bytes.data(), 1u, file_bytes.size(), file) != file_bytes.size()) {
        std::fclose(file);
        return false;
    }
    std::fclose(file);
    return decode_png_rgba8_memory(file_bytes.data(), file_bytes.size(), out_image);
}

bool read_png_rgba8(ImageRgba8& out_image, const char* path) {
    return read_png_rgba8(path, &out_image);
}

bool read_png_rgba8(
    const std::uint8_t* png_bytes,
    std::size_t png_size,
    ImageRgba8* out_image) {
    return decode_png_rgba8_memory(png_bytes, png_size, out_image);
}

bool write_png_rgba8(const char* path, const ImageRgba8& image) {
    if (!path || !*path || !image_layout_is_valid(image)) {
        return false;
    }

    std::vector<std::uint8_t> png_bytes;
    if (!encode_png_rgba8_memory(image, &png_bytes)) {
        return false;
    }
    FILE* file = std::fopen(path, "wb");
    if (!file) {
        return false;
    }
    const bool write_ok =
        std::fwrite(png_bytes.data(), 1u, png_bytes.size(), file) == png_bytes.size();
    std::fclose(file);
    return write_ok;
}

bool write_png_rgba8(const ImageRgba8& image, const char* path) {
    return write_png_rgba8(path, image);
}

bool write_png_rgba8(std::vector<std::uint8_t>* out_png_bytes, const ImageRgba8& image) {
    return encode_png_rgba8_memory(image, out_png_bytes);
}

} // namespace AnimationAPP
