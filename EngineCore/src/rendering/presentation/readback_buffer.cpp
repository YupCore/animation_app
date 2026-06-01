#include "rendering/presentation/readback_buffer.h"

#include <cstring>
#include <limits>

namespace AnimationAPP {

bool ReadbackBuffer::ensure_size(int width, int height, int bytes_per_pixel) {
    if (width <= 0 || height <= 0 || bytes_per_pixel <= 0) {
        return false;
    }

    const std::size_t w = static_cast<std::size_t>(width);
    const std::size_t h = static_cast<std::size_t>(height);
    const std::size_t bpp = static_cast<std::size_t>(bytes_per_pixel);

    if (w > std::numeric_limits<std::size_t>::max() / h) {
        return false;
    }
    const std::size_t pixel_count = w * h;
    if (pixel_count > std::numeric_limits<std::size_t>::max() / bpp) {
        return false;
    }

    const std::size_t required = pixel_count * bpp;
    if (m_bytes.size() != required) {
        m_bytes.resize(required);
    }
    return true;
}

bool ReadbackBuffer::copy_to(
    void* dst,
    int width,
    int height,
    int bytes_per_pixel,
    int dst_stride) const {
    if (!dst || width <= 0 || height <= 0 || bytes_per_pixel <= 0) {
        return false;
    }

    const std::size_t row_bytes =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(bytes_per_pixel);
    if (dst_stride < static_cast<int>(row_bytes)) {
        return false;
    }

    const std::size_t required = row_bytes * static_cast<std::size_t>(height);
    if (m_bytes.size() < required) {
        return false;
    }

    auto* out = static_cast<std::uint8_t*>(dst);
    for (int row = 0; row < height; ++row) {
        const int source_row = height - 1 - row;
        std::memcpy(
            out + static_cast<std::size_t>(row) * static_cast<std::size_t>(dst_stride),
            m_bytes.data() + static_cast<std::size_t>(source_row) * row_bytes,
            row_bytes);
    }
    return true;
}

std::uint8_t* ReadbackBuffer::data() {
    return m_bytes.empty() ? nullptr : m_bytes.data();
}

const std::uint8_t* ReadbackBuffer::data() const {
    return m_bytes.empty() ? nullptr : m_bytes.data();
}

std::size_t ReadbackBuffer::size_bytes() const {
    return m_bytes.size();
}

} // namespace AnimationAPP
