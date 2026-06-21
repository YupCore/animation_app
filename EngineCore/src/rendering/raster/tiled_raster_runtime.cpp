#include "rendering/raster/tiled_raster_runtime.h"

#include "common/numeric_utils.h"
#include "common/log.h"
#include "gpu/gl_helpers.h"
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

const std::uint16_t* pixels_in_gl_row_order(
    const std::uint16_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom,
    std::vector<std::uint16_t>* scratch) {
    if (!pixels || !scratch || width <= 0 || height <= 0 || !pixels_top_to_bottom) {
        return pixels;
    }
    const std::size_t row_words = static_cast<std::size_t>(width) * 4u;
    scratch->resize(row_words * static_cast<std::size_t>(height));
    for (int y = 0; y < height; ++y) {
        const std::size_t src_offset = static_cast<std::size_t>(y) * row_words;
        const std::size_t dst_offset =
            static_cast<std::size_t>(height - 1 - y) * row_words;
        std::memcpy(
            scratch->data() + dst_offset,
            pixels + src_offset,
            row_words * sizeof(std::uint16_t));
    }
    return scratch->data();
}

bool linear_rgba_region_is_zero(
    const std::uint16_t* pixels,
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

FramebufferDesc make_linear_half_canvas_desc(int width, int height) {
    return make_framebuffer_desc(make_texture_desc(
        width,
        height,
        GL_RGBA16F,
        GL_RGBA,
        GL_HALF_FLOAT,
        GL_NEAREST,
        GL_CLAMP_TO_EDGE,
        ResourceUsageIntent::WorkspaceScratch));
}

void flip_linear_rgba16_rows(
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint16_t>* pixels) {
    if (!pixels || width == 0u || height <= 1u) {
        return;
    }
    const std::size_t row_words = static_cast<std::size_t>(width) * 4u;
    std::vector<std::uint16_t> scratch(row_words, 0u);
    for (std::uint32_t row = 0u; row < height / 2u; ++row) {
        const std::size_t top_offset = static_cast<std::size_t>(row) * row_words;
        const std::size_t bottom_offset =
            static_cast<std::size_t>(height - 1u - row) * row_words;
        std::copy_n(pixels->data() + top_offset, row_words, scratch.data());
        std::copy_n(pixels->data() + bottom_offset, row_words, pixels->data() + top_offset);
        std::copy_n(scratch.data(), row_words, pixels->data() + bottom_offset);
    }
}

} // namespace

TiledRasterRuntime::TiledRasterRuntime()
    : m_instance_id(next_tiled_runtime_instance_id()) {}

std::uint64_t TiledRasterRuntime::approximateResidentBytes() const {
    std::uint64_t total = 0u;
    for (const RasterTileRuntime& tile : m_tiles) {
        const Texture* texture = tile.framebuffer.getColorTexture();
        if (texture && texture->isValid()) {
            total += texture->getApproximateMemorySize();
        }
        total += static_cast<std::uint64_t>(tile.backup_linear_pixels.size()) *
                 static_cast<std::uint64_t>(sizeof(std::uint16_t));
    }
    return total;
}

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
        tile.backup_linear_pixels.clear();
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
        tile.backup_linear_pixels.clear();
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
    it->backup_linear_pixels.clear();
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
    std::uint64_t hash = kHashSeed64;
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

bool TiledRasterRuntime::importLinearRgba16(
    const std::uint16_t* pixels,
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
    std::vector<std::uint16_t> upload_storage;
    const std::uint16_t* upload_pixels = pixels_in_gl_row_order(
        pixels,
        width,
        height,
        pixels_top_to_bottom,
        &upload_storage);
    Framebuffer source;
    if (!source.create("TiledRasterRuntime_ImportLinear", make_linear_half_canvas_desc(width, height))) {
        return false;
    }
    Texture* texture = source.getColorTexture();
    if (!texture ||
        !GlHelpers::uploadTextureHalfFloatRgbaRect(
            *texture,
            0,
            0,
            width,
            height,
            upload_pixels)) {
        source.destroy();
        return false;
    }
    const bool ok = copyFramebufferRectToTiles(
        source,
        RasterIntRect{0, 0, width, height},
        RasterIntRect{0, 0, width, height});
    source.destroy();
    return ok;
}

bool TiledRasterRuntime::importLinearRgba16Rect(
    const std::uint16_t* pixels,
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
    std::vector<std::uint16_t> upload_storage;
    const std::uint16_t* upload_pixels = pixels_in_gl_row_order(
        pixels,
        width,
        height,
        pixels_top_to_bottom,
        &upload_storage);
    Framebuffer source;
    if (!source.create("TiledRasterRuntime_ImportLinearRect", make_linear_half_canvas_desc(width, height))) {
        return false;
    }
    Texture* texture = source.getColorTexture();
    if (!texture ||
        !GlHelpers::uploadTextureHalfFloatRgbaRect(
            *texture,
            0,
            0,
            width,
            height,
            upload_pixels)) {
        source.destroy();
        return false;
    }
    const bool ok = copyFramebufferRectToTiles(source, rect, rect);
    source.destroy();
    return ok;
}

bool TiledRasterRuntime::importLinearRgba16Subrect(
    const std::uint16_t* pixels,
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
    RasterIntRect source_rect{
        clipped_dest.x - requested_dest.x,
        clipped_dest.y - requested_dest.y,
        clipped_dest.width,
        clipped_dest.height,
    };
    std::vector<std::uint16_t> upload_storage;
    const std::uint16_t* upload_pixels = pixels_in_gl_row_order(
        pixels,
        source_width,
        source_height,
        pixels_top_to_bottom,
        &upload_storage);
    Framebuffer source;
    if (!source.create(
            "TiledRasterRuntime_ImportLinearSubrect",
            make_linear_half_canvas_desc(source_width, source_height))) {
        return false;
    }
    Texture* texture = source.getColorTexture();
    if (!texture ||
        !GlHelpers::uploadTextureHalfFloatRgbaRect(
            *texture,
            0,
            0,
            source_width,
            source_height,
            upload_pixels)) {
        source.destroy();
        return false;
    }
    const bool ok = copyFramebufferRectToTiles(
        source,
        source_rect,
        clipped_dest);
    source.destroy();
    return ok;
}

bool TiledRasterRuntime::exportTileLinearRgba16(
    RasterTileCoord coord,
    std::vector<std::uint16_t>* out_pixels) const {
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
    out_pixels->resize(
        static_cast<std::size_t>(tile_width) *
        static_cast<std::size_t>(tile_height) *
        4u);
    return GlHelpers::readFramebufferHalfFloatRgbaRect(
        tile->framebuffer,
        0,
        0,
        tile_width,
        tile_height,
        out_pixels->data());
}

bool TiledRasterRuntime::exportTilesLinearRgba16(
    const std::vector<RasterTileCoord>& coords,
    bool pixels_top_to_bottom,
    std::vector<RasterTileLinearRgba16Payload>* out_tiles) const {
    if (!out_tiles || !isInitialized()) {
        return false;
    }
    out_tiles->clear();
    out_tiles->reserve(coords.size());
    for (RasterTileCoord coord : coords) {
        const RasterIntRect bounds = raster_tile_bounds(coord, m_width, m_height);
        if (raster_rect_empty(bounds)) {
            return false;
        }
        RasterTileLinearRgba16Payload tile;
        tile.coord = coord;
        tile.width = static_cast<std::uint32_t>(bounds.width);
        tile.height = static_cast<std::uint32_t>(bounds.height);
        if (!exportTileLinearRgba16(coord, &tile.pixels)) {
            return false;
        }
        const std::size_t expected_words =
            static_cast<std::size_t>(tile.width) *
            static_cast<std::size_t>(tile.height) * 4u;
        if (tile.pixels.empty()) {
            tile.pixels.assign(expected_words, 0u);
        } else if (tile.pixels.size() != expected_words) {
            return false;
        } else if (pixels_top_to_bottom) {
            flip_linear_rgba16_rows(tile.width, tile.height, &tile.pixels);
        }
        out_tiles->push_back(std::move(tile));
    }
    return true;
}

std::vector<RasterTileCoord> TiledRasterRuntime::exportTileCoords() const {
    std::vector<RasterTileCoord> coords;
    coords.reserve(m_tiles.size());
    for (const RasterTileRuntime& tile : m_tiles) {
        coords.push_back(tile.coord);
    }
    return coords;
}

std::vector<RasterTileCoord> TiledRasterRuntime::exportDirtyTileCoordsSince(
    std::uint64_t revision) const {
    std::vector<RasterTileCoord> coords;
    coords.reserve(m_tiles.size());
    for (const RasterTileRuntime& tile : m_tiles) {
        if (tile.revision > revision) {
            coords.push_back(tile.coord);
        }
    }
    return coords;
}

bool TiledRasterRuntime::exportLinearRgba16(std::vector<std::uint16_t>* out_pixels) const {
    if (!out_pixels || !isInitialized()) {
        return false;
    }
    return exportLinearRgba16Rect(
        RasterIntRect{0, 0, m_width, m_height},
        out_pixels);
}

bool TiledRasterRuntime::exportLinearRgba16Rect(
    RasterIntRect rect,
    std::vector<std::uint16_t>* out_pixels) const {
    if (!out_pixels || !isInitialized()) {
        return false;
    }
    rect = raster_rect_intersection(rect, raster_layer_bounds(m_width, m_height));
    if (raster_rect_empty(rect)) {
        out_pixels->clear();
        return true;
    }
    Framebuffer target;
    if (!target.create(
            "TiledRasterRuntime_ExportLinearRect",
            make_linear_half_canvas_desc(rect.width, rect.height))) {
        return false;
    }
    GlHelpers::clearFramebuffer(target, 0.0f, 0.0f, 0.0f, 0.0f);
    if (!copyRectToFramebuffer(rect, target, RasterIntRect{0, 0, rect.width, rect.height})) {
        target.destroy();
        return false;
    }
    out_pixels->resize(
        static_cast<std::size_t>(rect.width) *
        static_cast<std::size_t>(rect.height) *
        4u);
    const bool ok = GlHelpers::readFramebufferHalfFloatRgbaRect(
        target,
        0,
        0,
        rect.width,
        rect.height,
        out_pixels->data());
    target.destroy();
    return ok;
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

        GlHelpers::blitFramebufferColor(
            tile.framebuffer,
            src_x0, src_y0, overlap.width, overlap.height,
            target,
            dst_x, dst_y0, overlap.width, overlap.height,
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

        GlHelpers::blitFramebufferColor(
            source,
            src_x, src_y0, overlap.width, overlap.height,
            tile->framebuffer,
            dst_x, dst_y0, overlap.width, overlap.height,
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
    GlHelpers::blitFramebufferColor(
        tile->framebuffer,
        0, 0, bounds.width, bounds.height,
        target,
        0, 0, bounds.width, bounds.height,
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
    GlHelpers::blitFramebufferColor(
        *source,
        0, 0, bounds.width, bounds.height,
        tile->framebuffer,
        0, 0, bounds.width, bounds.height,
        GL_NEAREST);
    GlHelpers::bindDefaultFramebuffer();
    markTileModified(*tile, bounds);
    return true;
}

bool TiledRasterRuntime::restoreTileLinearRgba16(
    RasterTileCoord coord,
    const std::uint16_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom) {
    return importTileLinearRgba16(coord, pixels, width, height, pixels_top_to_bottom);
}

bool TiledRasterRuntime::importTileLinearRgba16(
    RasterTileCoord coord,
    const std::uint16_t* pixels,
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
    if (linear_rgba_region_is_zero(
            pixels,
            width,
            height,
            pixels_top_to_bottom,
            {0, 0, width, height})) {
        return clearTile(coord);
    }

    std::vector<std::uint16_t> upload_storage;
    const std::uint16_t* upload_pixels = pixels_in_gl_row_order(
        pixels,
        width,
        height,
        pixels_top_to_bottom,
        &upload_storage);
    RasterTileRuntime* tile = ensureTile(coord);
    if (!tile || !tile->framebuffer.isValid()) {
        return false;
    }
    Texture* texture = tile->framebuffer.getColorTexture();
    if (!texture ||
        !GlHelpers::uploadTextureHalfFloatRgbaRect(
            *texture,
            0,
            0,
            width,
            height,
            upload_pixels)) {
        return false;
    }
    markTileModified(*tile, bounds);
    return true;
}

bool TiledRasterRuntime::importTilesLinearRgba16(
    const std::vector<RasterTileLinearRgba16Payload>& tiles,
    bool pixels_top_to_bottom) {
    if (!isInitialized()) {
        return false;
    }
    for (const RasterTileLinearRgba16Payload& tile : tiles) {
        if (!importTileLinearRgba16(
                tile.coord,
                tile.pixels.data(),
                static_cast<int>(tile.width),
                static_cast<int>(tile.height),
                pixels_top_to_bottom)) {
            return false;
        }
    }
    return true;
}

void TiledRasterRuntime::backupAndReleaseGpuResourcesForPlatformBackup() {
    for (RasterTileRuntime& tile : m_tiles) {
        tile.backup_linear_pixels.clear();
        (void)exportTileLinearRgba16(tile.coord, &tile.backup_linear_pixels);
        tile.framebuffer.destroy();
    }
}

bool TiledRasterRuntime::recreateGpuResourcesForContextRestore() {
    for (RasterTileRuntime& tile : m_tiles) {
        std::vector<std::uint16_t> backup = std::move(tile.backup_linear_pixels);
        if (!createTileFramebuffer(tile)) {
            return false;
        }
        const RasterIntRect bounds = raster_tile_bounds(tile.coord, m_width, m_height);
        if (!backup.empty() &&
            !importTileLinearRgba16(
                tile.coord,
                backup.data(),
                bounds.width,
                bounds.height,
                false)) {
            return false;
        }
    }
    return true;
}

} // namespace AnimationAPP
