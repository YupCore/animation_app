#pragma once

#include <algorithm>
#include <cstdint>

namespace AnimationAPP {

enum class RasterProxyLevel : std::uint32_t {
    Full = 0u,
    Half = 1u,
    Third = 2u,
    Quarter = 3u,
};

constexpr std::uint32_t raster_proxy_quality_tier(RasterProxyLevel level) {
    return static_cast<std::uint32_t>(level);
}

constexpr RasterProxyLevel raster_proxy_level_from_quality_tier(
    std::uint32_t quality_tier) {
    switch (quality_tier) {
        case 1u:
            return RasterProxyLevel::Half;
        case 2u:
            return RasterProxyLevel::Third;
        case 3u:
            return RasterProxyLevel::Quarter;
        default:
            return RasterProxyLevel::Full;
    }
}

constexpr std::uint32_t raster_proxy_divisor(RasterProxyLevel level) {
    switch (level) {
        case RasterProxyLevel::Half:
            return 2u;
        case RasterProxyLevel::Third:
            return 3u;
        case RasterProxyLevel::Quarter:
            return 4u;
        case RasterProxyLevel::Full:
        default:
            return 1u;
    }
}

constexpr bool raster_proxy_level_is_full(RasterProxyLevel level) {
    return level == RasterProxyLevel::Full;
}

constexpr std::uint32_t raster_proxy_dimension(
    std::uint32_t full_dimension,
    RasterProxyLevel level) {
    const std::uint32_t divisor = raster_proxy_divisor(level);
    return full_dimension == 0u
        ? 0u
        : (std::max)(1u, (full_dimension + divisor - 1u) / divisor);
}

constexpr int raster_proxy_storage_index(RasterProxyLevel level) {
    switch (level) {
        case RasterProxyLevel::Half:
            return 0;
        case RasterProxyLevel::Third:
            return 1;
        case RasterProxyLevel::Quarter:
            return 2;
        case RasterProxyLevel::Full:
        default:
            return -1;
    }
}

} // namespace AnimationAPP
