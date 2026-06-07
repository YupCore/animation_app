#include "common/crc32.h"

namespace AnimationAPP {

const std::array<std::uint32_t, 256> Crc32::kTable = []() {
    std::array<std::uint32_t, 256> t{};
    for (std::uint32_t i = 0; i < 256u; ++i) {
        std::uint32_t c = i;
        for (int k = 0; k < 8; ++k) {
            c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        }
        t[i] = c;
    }
    return t;
}();

} // namespace AnimationAPP
