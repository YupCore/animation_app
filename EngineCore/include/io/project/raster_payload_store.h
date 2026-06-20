#pragma once

#include "common/linear_rgba_image.h"
#include "project/project_document.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace AnimationAPP {

bool encode_raster_payload_blob(
    const LinearRgba16Image& image,
    std::vector<std::uint8_t>* out_bytes);

bool decode_raster_payload_blob(
    const std::uint8_t* bytes,
    std::size_t size,
    LinearRgba16Image* out_image);

class RasterPayloadStore {
public:
    RasterPayloadStore() = default;
    explicit RasterPayloadStore(std::string root_path);

    void setRootPath(std::string root_path);
    const std::string& rootPath() const { return m_rootPath; }

    bool ensureRootExists() const;
    bool clear() const;

    bool writePayload(DrawingId drawing_id, const LinearRgba16Image& image) const;
    bool readPayload(DrawingId drawing_id, LinearRgba16Image* out_image) const;
    bool hasPayload(DrawingId drawing_id) const;
    bool deletePayload(DrawingId drawing_id) const;

private:
    std::filesystem::path payloadPath(DrawingId drawing_id) const;

    std::string m_rootPath;
};

} // namespace AnimationAPP
