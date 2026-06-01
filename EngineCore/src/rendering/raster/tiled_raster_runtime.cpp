#include "rendering/raster/tiled_raster_runtime.h"

#include "platform/log.h"
#include "rendering/color_space.h"
#include "rendering/gl/gl_helpers.h"
#include "rendering/render_target_desc.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>

namespace AnimationAPP {

namespace {

constexpr std::size_t kMaxDirtyHistoryPerTile = 32u;
std::atomic<std::uint64_t> g_next_tiled_runtime_instance_id{1u};

std::uint64_t next_tiled_runtime_instance_id() {
    return g_next_tiled_runtime_instance_id.fetch_add(1u, std::memory_order_relaxed);
}

std::uint64_t hash_combine(std::uint64_t hash, std::uint64_t value) {
    return hash ^ (value + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2));
}

bool rgba8_region_is_zero(
    const std::uint8_t* pixels,
    int image_width,
    int image_height,
    bool top_to_bottom,
    RasterIntRect rect) {
    if (!pixels || image_width <= 0 || image_height <= 0 || raster_rect_empty(rect)) {
        return true;
    }
    for (int y = 0; y < rect.height; ++y) {
        const int src_y = top_to_bottom
            ? rect.y + y
            : image_height - 1 - (rect.y + y);
        for (int x = 0; x < rect.width; ++x) {
            const std::size_t index =
                static_cast<std::size_t>((src_y * image_width + rect.x + x) * 4);
            if (pixels[index + 0u] != 0u ||
                pixels[index + 1u] != 0u ||
                pixels[index + 2u] != 0u ||
                pixels[index + 3u] != 0u) {
                return false;
            }
        }
    }
    return true;
}

bool linear_rgba_region_is_zero(const std::vector<float>& pixels) {
    return std::all_of(
        pixels.begin(),
        pixels.end(),
        [](float value) { return value == 0.0f; });
}

std::vector<float> read_linear_tile_pixels(const Framebuffer& source) {
    std::vector<float> pixels(
        static_cast<std::size_t>(source.getWidth()) *
        static_cast<std::size_t>(source.getHeight()) *
        4u);
    GlHelpers::bindFramebuffer(source, false, GL_READ_FRAMEBUFFER);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(
        0,
        0,
        source.getWidth(),
        source.getHeight(),
        GL_RGBA,
        GL_FLOAT,
        pixels.data());
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    GlHelpers::bindDefaultFramebuffer();
    if (glGetError() != GL_NO_ERROR) {
        pixels.clear();
    }
    return pixels;
}

} // namespace

TiledRasterRuntime::TiledRasterRuntime()
    : m_instance_id(next_tiled_runtime_instance_id()) {}

bool TiledRasterRuntime::initialize(int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    if (width == m_width && height == m_height) {
        return true;
    }
    shutdown();
    m_width = width;
    m_height = height;
    return true;
}

void TiledRasterRuntime::shutdown() {
    for (RasterTileRuntime& tile : m_tiles) {
        tile.framebuffer.destroy();
        tile.backup_rgba8.clear();
        tile.dirty_history.clear();
    }
    m_tiles.clear();
    m_width = 0;
    m_height = 0;
    m_tile_coord_hash = 0u;
    ++m_revision;
}

void TiledRasterRuntime::clear() {
    if (m_tiles.empty()) {
        return;
    }
    for (RasterTileRuntime& tile : m_tiles) {
        tile.framebuffer.destroy();
        tile.backup_rgba8.clear();
        tile.dirty_history.clear();
    }
    m_tiles.clear();
    m_tile_coord_hash = 0u;
    ++m_revision;
}

const RasterTileRuntime* TiledRasterRuntime::findTile(RasterTileCoord coord) const {
    for (const RasterTileRuntime& tile : m_tiles) {
        if (tile.coord == coord) {
            return &tile;
        }
    }
    return nullptr;
}

RasterTileRuntime* TiledRasterRuntime::findTile(RasterTileCoord coord) {
    return const_cast<RasterTileRuntime*>(
        static_cast<const TiledRasterRuntime*>(this)->findTile(coord));
}

RasterTileRuntime* TiledRasterRuntime::ensureTile(RasterTileCoord coord) {
    if (!isInitialized()) {
        return nullptr;
    }
    RasterTileRuntime* existing = findTile(coord);
    if (existing) {
        if (existing->framebuffer.isValid() || createTileFramebuffer(*existing)) {
            return existing;
        }
        return nullptr;
    }

    RasterTileRuntime tile;
    tile.coord = coord;
    if (!createTileFramebuffer(tile)) {
        return nullptr;
    }
    markTileModified(tile, raster_tile_bounds(tile.coord, m_width, m_height));
    m_tiles.push_back(std::move(tile));
    rebuildTileCoordHash();
    return &m_tiles.back();
}

bool TiledRasterRuntime::clearTile(RasterTileCoord coord) {
    auto it = std::find_if(
        m_tiles.begin(),
        m_tiles.end(),
        [coord](const RasterTileRuntime& tile) { return tile.coord == coord; });
    if (it == m_tiles.end()) {
        return true;
    }
    it->framebuffer.destroy();
    it->backup_rgba8.clear();
    it->dirty_history.clear();
    m_tiles.erase(it);
    rebuildTileCoordHash();
    ++m_revision;
    return true;
}

void TiledRasterRuntime::markTileModified(RasterTileRuntime& tile, RasterIntRect dirty_rect) {
    dirty_rect = raster_rect_intersection(
        dirty_rect,
        raster_tile_bounds(tile.coord, m_width, m_height));
    if (raster_rect_empty(dirty_rect)) {
        return;
    }
    tile.revision = ++m_revision;
    tile.dirty_history.push_back(RasterTileDirtyRecord{tile.revision, dirty_rect});
    if (tile.dirty_history.size() > kMaxDirtyHistoryPerTile) {
        RasterTileDirtyRecord collapsed = tile.dirty_history.front();
        const std::size_t excess = tile.dirty_history.size() - kMaxDirtyHistoryPerTile + 1u;
        for (std::size_t index = 1u; index < excess; ++index) {
            collapsed.rect = raster_rect_union(collapsed.rect, tile.dirty_history[index].rect);
            collapsed.revision = std::max(collapsed.revision, tile.dirty_history[index].revision);
        }
        tile.dirty_history.erase(
            tile.dirty_history.begin(),
            tile.dirty_history.begin() + static_cast<std::ptrdiff_t>(excess));
        tile.dirty_history.insert(tile.dirty_history.begin(), collapsed);
    }
}

void TiledRasterRuntime::rebuildTileCoordHash() {
    std::uint64_t hash = 1469598103934665603ull;
    for (const RasterTileRuntime& tile : m_tiles) {
        hash = hash_combine(hash, static_cast<std::uint32_t>(tile.coord.x));
        hash = hash_combine(hash, static_cast<std::uint32_t>(tile.coord.y));
    }
    m_tile_coord_hash = hash;
}

bool TiledRasterRuntime::dirtyRectSince(
    const RasterTileRuntime& tile,
    std::uint64_t revision,
    RasterIntRect* out_rect) const {
    if (!out_rect) {
        return false;
    }
    *out_rect = RasterIntRect{};
    if (tile.revision <= revision) {
        return true;
    }
    for (const RasterTileDirtyRecord& record : tile.dirty_history) {
        if (record.revision > revision) {
            *out_rect = raster_rect_union(*out_rect, record.rect);
        }
    }
    if (raster_rect_empty(*out_rect)) {
        *out_rect = raster_tile_bounds(tile.coord, m_width, m_height);
    }
    return true;
}

bool TiledRasterRuntime::createTileFramebuffer(RasterTileRuntime& tile) {
    const RasterIntRect bounds = raster_tile_bounds(tile.coord, m_width, m_height);
    if (raster_rect_empty(bounds)) {
        return false;
    }
    if (!tile.framebuffer.create(
            "RasterTile",
            make_linear_canvas_desc(bounds.width, bounds.height))) {
        return false;
    }
    GlHelpers::clearFramebuffer(tile.framebuffer, 0.0f, 0.0f, 0.0f, 0.0f);
    return true;
}

bool TiledRasterRuntime::importSrgbRgba8(
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom) {
    if (!pixels || width <= 0 || height <= 0) {
        return false;
    }
    if (!initialize(width, height)) {
        return false;
    }
    clear();
    m_width = width;
    m_height = height;
    return importSrgbRgba8Rect(
        pixels,
        width,
        height,
        pixels_top_to_bottom,
        raster_layer_bounds(width, height));
}

bool TiledRasterRuntime::importSrgbRgba8Rect(
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom,
    RasterIntRect rect) {
    if (!pixels || width != m_width || height != m_height || !isInitialized()) {
        return false;
    }
    rect = raster_rect_intersection(rect, raster_layer_bounds(m_width, m_height));
    if (raster_rect_empty(rect)) {
        return true;
    }

    for (RasterTileCoord coord : raster_tiles_for_rect(rect, m_width, m_height)) {
        const RasterIntRect tile_bounds = raster_tile_bounds(coord, m_width, m_height);
        const RasterIntRect update_bounds = raster_rect_intersection(tile_bounds, rect);
        if (raster_rect_empty(update_bounds)) {
            continue;
        }

        const bool update_is_zero = rgba8_region_is_zero(
            pixels,
            width,
            height,
            pixels_top_to_bottom,
            update_bounds);
        RasterTileRuntime* existing_tile = findTile(coord);
        if (!existing_tile && update_is_zero) {
            continue;
        }

        RasterTileRuntime* tile = ensureTile(coord);
        if (!tile || !tile->framebuffer.isValid()) {
            return false;
        }

        const int tile_width = tile->framebuffer.getWidth();
        const int tile_height = tile->framebuffer.getHeight();
        Texture* texture = tile->framebuffer.getColorTexture();
        if (!texture) {
            return false;
        }

        if (!update_is_zero) {
            const int local_x = update_bounds.x - tile_bounds.x;
            const int local_y_top = update_bounds.y - tile_bounds.y;
            const int gl_y_offset = tile_height - local_y_top - update_bounds.height;
            std::vector<float> linear_update(
                static_cast<std::size_t>(update_bounds.width) *
                static_cast<std::size_t>(update_bounds.height) *
                4u,
                0.0f);
            for (int upload_y = 0; upload_y < update_bounds.height; ++upload_y) {
                const int global_y =
                    update_bounds.y + (update_bounds.height - 1 - upload_y);
                const int src_y = pixels_top_to_bottom
                    ? global_y
                    : height - 1 - global_y;
                for (int x = 0; x < update_bounds.width; ++x) {
                    const int global_x = update_bounds.x + x;
                    const std::size_t src =
                        static_cast<std::size_t>((src_y * width + global_x) * 4);
                    const std::size_t dst =
                        static_cast<std::size_t>((upload_y * update_bounds.width + x) * 4);
                    linear_update[dst + 0u] =
                        color_space::srgb_byte_to_linear_float(pixels[src + 0u]);
                    linear_update[dst + 1u] =
                        color_space::srgb_byte_to_linear_float(pixels[src + 1u]);
                    linear_update[dst + 2u] =
                        color_space::srgb_byte_to_linear_float(pixels[src + 2u]);
                    linear_update[dst + 3u] = static_cast<float>(pixels[src + 3u]) / 255.0f;
                }
            }
            texture->update(
                linear_update.data(),
                local_x,
                gl_y_offset,
                update_bounds.width,
                update_bounds.height);
            markTileModified(*tile, update_bounds);
            continue;
        }

        std::vector<float> linear(
            static_cast<std::size_t>(tile_width) *
            static_cast<std::size_t>(tile_height) *
            4u,
            0.0f);

        if (existing_tile) {
            if (existing_tile->framebuffer.isValid()) {
                linear = read_linear_tile_pixels(existing_tile->framebuffer);
                if (linear.empty()) {
                    return false;
                }
            }
        }

        for (int y = 0; y < update_bounds.height; ++y) {
            const int global_y = update_bounds.y + y;
            const int src_y = pixels_top_to_bottom
                ? global_y
                : height - 1 - global_y;
            const int local_y = global_y - tile_bounds.y;
            const int gl_y = tile_height - 1 - local_y;
            for (int x = 0; x < update_bounds.width; ++x) {
                const int global_x = update_bounds.x + x;
                const int local_x = global_x - tile_bounds.x;
                const std::size_t src =
                    static_cast<std::size_t>((src_y * width + global_x) * 4);
                const std::size_t dst =
                    static_cast<std::size_t>((gl_y * tile_width + local_x) * 4);
                linear[dst + 0u] =
                    color_space::srgb_byte_to_linear_float(pixels[src + 0u]);
                linear[dst + 1u] =
                    color_space::srgb_byte_to_linear_float(pixels[src + 1u]);
                linear[dst + 2u] =
                    color_space::srgb_byte_to_linear_float(pixels[src + 2u]);
                linear[dst + 3u] = static_cast<float>(pixels[src + 3u]) / 255.0f;
            }
        }

        if (linear_rgba_region_is_zero(linear)) {
            clearTile(coord);
            continue;
        }

        texture->update(linear.data(), 0, 0, tile_width, tile_height);
        markTileModified(*tile, update_bounds);
    }
    return true;
}

bool TiledRasterRuntime::importSrgbRgba8Subrect(
    const std::uint8_t* pixels,
    int source_width,
    int source_height,
    bool pixels_top_to_bottom,
    RasterIntRect dest_rect) {
    if (!pixels || source_width <= 0 || source_height <= 0 || !isInitialized()) {
        return false;
    }
    const RasterIntRect requested_dest = dest_rect;
    if (requested_dest.width > source_width || requested_dest.height > source_height) {
        return false;
    }
    const RasterIntRect clipped_dest =
        raster_rect_intersection(requested_dest, raster_layer_bounds(m_width, m_height));
    if (raster_rect_empty(clipped_dest)) {
        return true;
    }

    for (RasterTileCoord coord : raster_tiles_for_rect(clipped_dest, m_width, m_height)) {
        const RasterIntRect tile_bounds = raster_tile_bounds(coord, m_width, m_height);
        const RasterIntRect update_bounds = raster_rect_intersection(tile_bounds, clipped_dest);
        if (raster_rect_empty(update_bounds)) {
            continue;
        }

        const RasterIntRect source_update{
            update_bounds.x - requested_dest.x,
            update_bounds.y - requested_dest.y,
            update_bounds.width,
            update_bounds.height,
        };
        const bool update_is_zero = rgba8_region_is_zero(
            pixels,
            source_width,
            source_height,
            pixels_top_to_bottom,
            source_update);
        RasterTileRuntime* existing_tile = findTile(coord);
        if (!existing_tile && update_is_zero) {
            continue;
        }

        RasterTileRuntime* tile = ensureTile(coord);
        if (!tile || !tile->framebuffer.isValid()) {
            return false;
        }

        const int tile_width = tile->framebuffer.getWidth();
        const int tile_height = tile->framebuffer.getHeight();
        Texture* texture = tile->framebuffer.getColorTexture();
        if (!texture) {
            return false;
        }

        if (!update_is_zero) {
            const int local_x = update_bounds.x - tile_bounds.x;
            const int local_y_top = update_bounds.y - tile_bounds.y;
            const int gl_y_offset = tile_height - local_y_top - update_bounds.height;
            std::vector<float> linear_update(
                static_cast<std::size_t>(update_bounds.width) *
                static_cast<std::size_t>(update_bounds.height) *
                4u,
                0.0f);
            for (int upload_y = 0; upload_y < update_bounds.height; ++upload_y) {
                const int global_y =
                    update_bounds.y + (update_bounds.height - 1 - upload_y);
                const int src_y_in_region = global_y - requested_dest.y;
                const int src_y = pixels_top_to_bottom
                    ? src_y_in_region
                    : source_height - 1 - src_y_in_region;
                for (int x = 0; x < update_bounds.width; ++x) {
                    const int global_x = update_bounds.x + x;
                    const int src_x = global_x - requested_dest.x;
                    const std::size_t src =
                        static_cast<std::size_t>((src_y * source_width + src_x) * 4);
                    const std::size_t dst =
                        static_cast<std::size_t>((upload_y * update_bounds.width + x) * 4);
                    linear_update[dst + 0u] =
                        color_space::srgb_byte_to_linear_float(pixels[src + 0u]);
                    linear_update[dst + 1u] =
                        color_space::srgb_byte_to_linear_float(pixels[src + 1u]);
                    linear_update[dst + 2u] =
                        color_space::srgb_byte_to_linear_float(pixels[src + 2u]);
                    linear_update[dst + 3u] = static_cast<float>(pixels[src + 3u]) / 255.0f;
                }
            }
            texture->update(
                linear_update.data(),
                local_x,
                gl_y_offset,
                update_bounds.width,
                update_bounds.height);
            markTileModified(*tile, update_bounds);
            continue;
        }

        std::vector<float> linear(
            static_cast<std::size_t>(tile_width) *
            static_cast<std::size_t>(tile_height) *
            4u,
            0.0f);

        if (existing_tile && existing_tile->framebuffer.isValid()) {
            linear = read_linear_tile_pixels(existing_tile->framebuffer);
            if (linear.empty()) {
                return false;
            }
        }

        for (int y = 0; y < update_bounds.height; ++y) {
            const int global_y = update_bounds.y + y;
            const int src_y_in_region = global_y - requested_dest.y;
            const int src_y = pixels_top_to_bottom
                ? src_y_in_region
                : source_height - 1 - src_y_in_region;
            const int local_y = global_y - tile_bounds.y;
            const int gl_y = tile_height - 1 - local_y;
            for (int x = 0; x < update_bounds.width; ++x) {
                const int global_x = update_bounds.x + x;
                const int src_x = global_x - requested_dest.x;
                const int local_x = global_x - tile_bounds.x;
                const std::size_t src =
                    static_cast<std::size_t>((src_y * source_width + src_x) * 4);
                const std::size_t dst =
                    static_cast<std::size_t>((gl_y * tile_width + local_x) * 4);
                linear[dst + 0u] =
                    color_space::srgb_byte_to_linear_float(pixels[src + 0u]);
                linear[dst + 1u] =
                    color_space::srgb_byte_to_linear_float(pixels[src + 1u]);
                linear[dst + 2u] =
                    color_space::srgb_byte_to_linear_float(pixels[src + 2u]);
                linear[dst + 3u] = static_cast<float>(pixels[src + 3u]) / 255.0f;
            }
        }

        if (linear_rgba_region_is_zero(linear)) {
            clearTile(coord);
            continue;
        }

        texture->update(linear.data(), 0, 0, tile_width, tile_height);
        markTileModified(*tile, update_bounds);
    }
    return true;
}

bool TiledRasterRuntime::exportTileSrgbRgba8(
    RasterTileCoord coord,
    std::vector<std::uint8_t>* out_pixels) const {
    if (!out_pixels) {
        return false;
    }
    out_pixels->clear();
    const RasterTileRuntime* tile = findTile(coord);
    if (!tile || !tile->framebuffer.isValid()) {
        return true;
    }
    const int tile_width = tile->framebuffer.getWidth();
    const int tile_height = tile->framebuffer.getHeight();
    std::vector<float> linear = read_linear_tile_pixels(tile->framebuffer);
    if (linear.empty()) {
        return false;
    }
    out_pixels->resize(
        static_cast<std::size_t>(tile_width) *
        static_cast<std::size_t>(tile_height) *
        4u);
    for (int y = 0; y < tile_height; ++y) {
        const int gl_y = tile_height - 1 - y;
        for (int x = 0; x < tile_width; ++x) {
            const std::size_t src =
                static_cast<std::size_t>((gl_y * tile_width + x) * 4);
            const std::size_t dst =
                static_cast<std::size_t>((y * tile_width + x) * 4);
            (*out_pixels)[dst + 0u] =
                color_space::linear_float_to_srgb_byte(linear[src + 0u]);
            (*out_pixels)[dst + 1u] =
                color_space::linear_float_to_srgb_byte(linear[src + 1u]);
            (*out_pixels)[dst + 2u] =
                color_space::linear_float_to_srgb_byte(linear[src + 2u]);
            (*out_pixels)[dst + 3u] = color_space::unorm8_from_float(linear[src + 3u]);
        }
    }
    return true;
}

bool TiledRasterRuntime::exportSrgbRgba8(std::vector<std::uint8_t>* out_pixels) const {
    if (!out_pixels || !isInitialized()) {
        return false;
    }
    out_pixels->assign(
        static_cast<std::size_t>(m_width) *
        static_cast<std::size_t>(m_height) *
        4u,
        0u);
    for (const RasterTileRuntime& tile : m_tiles) {
        std::vector<std::uint8_t> tile_pixels;
        if (!exportTileSrgbRgba8(tile.coord, &tile_pixels)) {
            return false;
        }
        const RasterIntRect bounds = raster_tile_bounds(tile.coord, m_width, m_height);
        if (tile_pixels.size() !=
            static_cast<std::size_t>(bounds.width) *
            static_cast<std::size_t>(bounds.height) *
            4u) {
            return false;
        }
        for (int y = 0; y < bounds.height; ++y) {
            for (int x = 0; x < bounds.width; ++x) {
                const std::size_t src =
                    static_cast<std::size_t>((y * bounds.width + x) * 4);
                const std::size_t dst =
                    static_cast<std::size_t>(((bounds.y + y) * m_width + bounds.x + x) * 4);
                std::memcpy(out_pixels->data() + dst, tile_pixels.data() + src, 4u);
            }
        }
    }
    return true;
}

bool TiledRasterRuntime::exportSrgbRgba8Rect(
    RasterIntRect rect,
    std::vector<std::uint8_t>* out_pixels) const {
    if (!out_pixels || !isInitialized()) {
        return false;
    }
    rect = raster_rect_intersection(rect, raster_layer_bounds(m_width, m_height));
    if (raster_rect_empty(rect)) {
        out_pixels->clear();
        return true;
    }
    out_pixels->assign(
        static_cast<std::size_t>(rect.width) *
        static_cast<std::size_t>(rect.height) *
        4u,
        0u);

    for (const RasterTileRuntime& tile : m_tiles) {
        const RasterIntRect tile_bounds = raster_tile_bounds(tile.coord, m_width, m_height);
        const RasterIntRect overlap = raster_rect_intersection(tile_bounds, rect);
        if (raster_rect_empty(overlap)) {
            continue;
        }
        std::vector<std::uint8_t> tile_pixels;
        if (!exportTileSrgbRgba8(tile.coord, &tile_pixels)) {
            return false;
        }
        if (tile_pixels.empty()) {
            continue;
        }
        for (int y = 0; y < overlap.height; ++y) {
            for (int x = 0; x < overlap.width; ++x) {
                const int global_x = overlap.x + x;
                const int global_y = overlap.y + y;
                const int tile_x = global_x - tile_bounds.x;
                const int tile_y = global_y - tile_bounds.y;
                const int dst_x = global_x - rect.x;
                const int dst_y = global_y - rect.y;
                const std::size_t src =
                    static_cast<std::size_t>((tile_y * tile_bounds.width + tile_x) * 4);
                const std::size_t dst =
                    static_cast<std::size_t>((dst_y * rect.width + dst_x) * 4);
                std::memcpy(out_pixels->data() + dst, tile_pixels.data() + src, 4u);
            }
        }
    }
    return true;
}

bool TiledRasterRuntime::copyRectToFramebuffer(
    RasterIntRect source_rect,
    Framebuffer& target,
    RasterIntRect target_rect) const {
    if (!isInitialized() || !target.isValid()) {
        return false;
    }
    if (source_rect.width != target_rect.width ||
        source_rect.height != target_rect.height) {
        return false;
    }

    const RasterIntRect original_source_rect = source_rect;
    source_rect = raster_rect_intersection(
        source_rect,
        raster_layer_bounds(m_width, m_height));
    if (raster_rect_empty(source_rect)) {
        return true;
    }
    target_rect.x += source_rect.x - original_source_rect.x;
    target_rect.y += source_rect.y - original_source_rect.y;
    target_rect.width = source_rect.width;
    target_rect.height = source_rect.height;

    const RasterIntRect original_target_rect = target_rect;
    target_rect = raster_rect_intersection(
        target_rect,
        RasterIntRect{0, 0, target.getWidth(), target.getHeight()});
    if (raster_rect_empty(target_rect)) {
        return true;
    }
    source_rect.x += target_rect.x - original_target_rect.x;
    source_rect.y += target_rect.y - original_target_rect.y;
    source_rect.width = target_rect.width;
    source_rect.height = target_rect.height;

    for (const RasterTileRuntime& tile : m_tiles) {
        if (!tile.framebuffer.isValid()) {
            continue;
        }
        const RasterIntRect tile_bounds = raster_tile_bounds(tile.coord, m_width, m_height);
        const RasterIntRect overlap = raster_rect_intersection(tile_bounds, source_rect);
        if (raster_rect_empty(overlap)) {
            continue;
        }

        const int src_x0 = overlap.x - tile_bounds.x;
        const int src_y_top = overlap.y - tile_bounds.y;
        const int src_y0 = tile_bounds.height - src_y_top - overlap.height;
        const int src_y1 = tile_bounds.height - src_y_top;

        const int dst_x = target_rect.x + (overlap.x - source_rect.x);
        const int dst_y_top = target_rect.y + (overlap.y - source_rect.y);
        const int dst_y0 = target.getHeight() - dst_y_top - overlap.height;
        const int dst_y1 = target.getHeight() - dst_y_top;

        GlHelpers::bindFramebuffer(tile.framebuffer, false, GL_READ_FRAMEBUFFER);
        GlHelpers::bindFramebuffer(target, false, GL_DRAW_FRAMEBUFFER);
        glBlitFramebuffer(
            src_x0,
            src_y0,
            src_x0 + overlap.width,
            src_y1,
            dst_x,
            dst_y0,
            dst_x + overlap.width,
            dst_y1,
            GL_COLOR_BUFFER_BIT,
            GL_NEAREST);
    }
    GlHelpers::bindDefaultFramebuffer();
    return true;
}

bool TiledRasterRuntime::copyFramebufferRectToTiles(
    const Framebuffer& source,
    RasterIntRect source_rect,
    RasterIntRect dest_rect) {
    if (!isInitialized() || !source.isValid()) {
        return false;
    }
    if (source_rect.width != dest_rect.width ||
        source_rect.height != dest_rect.height) {
        return false;
    }

    const RasterIntRect original_dest_rect = dest_rect;
    dest_rect = raster_rect_intersection(dest_rect, raster_layer_bounds(m_width, m_height));
    if (raster_rect_empty(dest_rect)) {
        return true;
    }
    source_rect.x += dest_rect.x - original_dest_rect.x;
    source_rect.y += dest_rect.y - original_dest_rect.y;
    source_rect.width = dest_rect.width;
    source_rect.height = dest_rect.height;

    const RasterIntRect original_source_rect = source_rect;
    source_rect = raster_rect_intersection(
        source_rect,
        RasterIntRect{0, 0, source.getWidth(), source.getHeight()});
    if (raster_rect_empty(source_rect)) {
        return true;
    }
    dest_rect.x += source_rect.x - original_source_rect.x;
    dest_rect.y += source_rect.y - original_source_rect.y;
    dest_rect.width = source_rect.width;
    dest_rect.height = source_rect.height;

    for (RasterTileCoord coord : raster_tiles_for_rect(dest_rect, m_width, m_height)) {
        const RasterIntRect tile_bounds = raster_tile_bounds(coord, m_width, m_height);
        const RasterIntRect overlap = raster_rect_intersection(tile_bounds, dest_rect);
        if (raster_rect_empty(overlap)) {
            continue;
        }
        RasterTileRuntime* tile = ensureTile(coord);
        if (!tile || !tile->framebuffer.isValid()) {
            return false;
        }

        const int src_x = source_rect.x + (overlap.x - dest_rect.x);
        const int src_y_top = source_rect.y + (overlap.y - dest_rect.y);
        const int src_y0 = source.getHeight() - src_y_top - overlap.height;
        const int src_y1 = source.getHeight() - src_y_top;

        const int dst_x = overlap.x - tile_bounds.x;
        const int dst_y_top = overlap.y - tile_bounds.y;
        const int dst_y0 = tile_bounds.height - dst_y_top - overlap.height;
        const int dst_y1 = tile_bounds.height - dst_y_top;

        GlHelpers::bindFramebuffer(source, false, GL_READ_FRAMEBUFFER);
        GlHelpers::bindFramebuffer(tile->framebuffer, false, GL_DRAW_FRAMEBUFFER);
        glBlitFramebuffer(
            src_x,
            src_y0,
            src_x + overlap.width,
            src_y1,
            dst_x,
            dst_y0,
            dst_x + overlap.width,
            dst_y1,
            GL_COLOR_BUFFER_BIT,
            GL_NEAREST);
        markTileModified(*tile, overlap);
    }
    GlHelpers::bindDefaultFramebuffer();
    return true;
}

bool TiledRasterRuntime::copyTileToFramebuffer(
    RasterTileCoord coord,
    Framebuffer& target) const {
    if (!isInitialized() || !target.isValid()) {
        return false;
    }
    const RasterIntRect bounds = raster_tile_bounds(coord, m_width, m_height);
    if (raster_rect_empty(bounds) ||
        target.getWidth() != bounds.width ||
        target.getHeight() != bounds.height) {
        return false;
    }
    const RasterTileRuntime* tile = findTile(coord);
    if (!tile || !tile->framebuffer.isValid()) {
        GlHelpers::clearFramebuffer(target, 0.0f, 0.0f, 0.0f, 0.0f);
        return true;
    }
    GlHelpers::bindFramebuffer(tile->framebuffer, false, GL_READ_FRAMEBUFFER);
    GlHelpers::bindFramebuffer(target, false, GL_DRAW_FRAMEBUFFER);
    glBlitFramebuffer(
        0,
        0,
        bounds.width,
        bounds.height,
        0,
        0,
        bounds.width,
        bounds.height,
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST);
    GlHelpers::bindDefaultFramebuffer();
    return true;
}

bool TiledRasterRuntime::restoreTileFromFramebuffer(
    RasterTileCoord coord,
    const Framebuffer* source) {
    if (!isInitialized()) {
        return false;
    }
    const RasterIntRect bounds = raster_tile_bounds(coord, m_width, m_height);
    if (raster_rect_empty(bounds)) {
        return false;
    }
    if (!source) {
        return clearTile(coord) || !findTile(coord);
    }
    if (!source->isValid() ||
        source->getWidth() != bounds.width ||
        source->getHeight() != bounds.height) {
        return false;
    }
    RasterTileRuntime* tile = ensureTile(coord);
    if (!tile || !tile->framebuffer.isValid()) {
        return false;
    }
    GlHelpers::bindFramebuffer(*source, false, GL_READ_FRAMEBUFFER);
    GlHelpers::bindFramebuffer(tile->framebuffer, false, GL_DRAW_FRAMEBUFFER);
    glBlitFramebuffer(
        0,
        0,
        bounds.width,
        bounds.height,
        0,
        0,
        bounds.width,
        bounds.height,
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST);
    GlHelpers::bindDefaultFramebuffer();
    markTileModified(*tile, bounds);
    return true;
}

bool TiledRasterRuntime::restoreTileSrgbRgba8(
    RasterTileCoord coord,
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom) {
    return importTileSrgbRgba8(coord, pixels, width, height, pixels_top_to_bottom);
}

bool TiledRasterRuntime::importTileSrgbRgba8(
    RasterTileCoord coord,
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom) {
    const RasterIntRect bounds = raster_tile_bounds(coord, m_width, m_height);
    if (raster_rect_empty(bounds) || width != bounds.width || height != bounds.height) {
        return false;
    }
    if (!pixels) {
        return false;
    }
    if (rgba8_region_is_zero(pixels, width, height, pixels_top_to_bottom, {0, 0, width, height})) {
        return clearTile(coord);
    }

    RasterTileRuntime* tile = ensureTile(coord);
    if (!tile || !tile->framebuffer.isValid()) {
        return false;
    }

    std::vector<float> linear(
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) *
        4u,
        0.0f);
    for (int y = 0; y < height; ++y) {
        const int src_y = pixels_top_to_bottom ? y : height - 1 - y;
        const int gl_y = height - 1 - y;
        for (int x = 0; x < width; ++x) {
            const std::size_t src = static_cast<std::size_t>((src_y * width + x) * 4);
            const std::size_t dst = static_cast<std::size_t>((gl_y * width + x) * 4);
            linear[dst + 0u] =
                color_space::srgb_byte_to_linear_float(pixels[src + 0u]);
            linear[dst + 1u] =
                color_space::srgb_byte_to_linear_float(pixels[src + 1u]);
            linear[dst + 2u] =
                color_space::srgb_byte_to_linear_float(pixels[src + 2u]);
            linear[dst + 3u] = static_cast<float>(pixels[src + 3u]) / 255.0f;
        }
    }

    Texture* texture = tile->framebuffer.getColorTexture();
    if (!texture) {
        return false;
    }
    texture->update(linear.data(), 0, 0, width, height);
    markTileModified(*tile, bounds);
    return true;
}

void TiledRasterRuntime::backupAndReleaseGpuResourcesForPlatformBackup() {
    for (RasterTileRuntime& tile : m_tiles) {
        tile.backup_rgba8.clear();
        (void)exportTileSrgbRgba8(tile.coord, &tile.backup_rgba8);
        tile.framebuffer.destroy();
    }
}

bool TiledRasterRuntime::recreateGpuResourcesForContextRestore() {
    for (RasterTileRuntime& tile : m_tiles) {
        std::vector<std::uint8_t> backup = std::move(tile.backup_rgba8);
        if (!createTileFramebuffer(tile)) {
            return false;
        }
        const RasterIntRect bounds = raster_tile_bounds(tile.coord, m_width, m_height);
        if (!backup.empty() &&
            !importTileSrgbRgba8(
                tile.coord,
                backup.data(),
                bounds.width,
                bounds.height,
                true)) {
            return false;
        }
    }
    return true;
}

} // namespace AnimationAPP
