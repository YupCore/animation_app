#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct ReadbackBuffer {
    bool ensure_size(int width, int height, int bytes_per_pixel);

    // Contract: copies display-oriented packed rows from the latest GL readback
    // into dst. dst_stride must hold width * bytes_per_pixel bytes per row.
    bool copy_to(
        void* dst,
        int width,
        int height,
        int bytes_per_pixel,
        int dst_stride) const;
    std::uint8_t* data();
    const std::uint8_t* data() const;
    std::size_t size_bytes() const;

private:
    std::vector<std::uint8_t> m_bytes;
};

} // namespace AnimationAPP
