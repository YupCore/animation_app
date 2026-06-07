#pragma once

#include "common/byte_io.h"
#include "common/log.h"
#include "common/utilities.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace AnimationAPP {

constexpr std::size_t kUndoTokenSize =
    sizeof(std::uint32_t) * 2u + sizeof(std::uint64_t) * 2u;
constexpr std::size_t kUndoTokenWithKindSize =
    sizeof(std::uint32_t) * 3u + sizeof(std::uint64_t) * 2u;

inline bool encode_undo_token(
    std::uint32_t magic,
    std::uint32_t version,
    std::uint64_t id,
    std::uint64_t generation,
    std::vector<std::uint8_t>* out_payload) {
    if (!out_payload || id == 0u || generation == 0u) {
        return false;
    }
    out_payload->assign(kUndoTokenSize, 0u);
    return write_u32_at(*out_payload, 0u, magic) &&
           write_u32_at(*out_payload, 4u, version) &&
           write_u64_at(*out_payload, 8u, id) &&
           write_u64_at(*out_payload, 16u, generation);
}

inline bool decode_undo_token(
    const std::vector<std::uint8_t>& payload,
    std::uint32_t magic,
    std::uint32_t version,
    std::uint64_t* out_id,
    std::uint64_t* out_generation) {
    if (!out_id || !out_generation || payload.size() != kUndoTokenSize) {
        return false;
    }
    std::uint32_t raw_magic = 0u;
    std::uint32_t raw_version = 0u;
    if (!read_u32_at(payload, 0u, &raw_magic) ||
        !read_u32_at(payload, 4u, &raw_version) ||
        !read_u64_at(payload, 8u, out_id) ||
        !read_u64_at(payload, 16u, out_generation)) {
        return false;
    }
    return raw_magic == magic &&
           raw_version == version &&
           *out_id != 0u &&
           *out_generation != 0u;
}

inline bool encode_undo_token_with_kind(
    std::uint32_t magic,
    std::uint32_t version,
    std::uint32_t kind,
    std::uint64_t id,
    std::uint64_t generation,
    std::vector<std::uint8_t>* out_payload) {
    if (!out_payload || id == 0u || generation == 0u) {
        return false;
    }
    out_payload->assign(kUndoTokenWithKindSize, 0u);
    return write_u32_at(*out_payload, 0u, magic) &&
           write_u32_at(*out_payload, 4u, version) &&
           write_u32_at(*out_payload, 8u, kind) &&
           write_u64_at(*out_payload, 12u, id) &&
           write_u64_at(*out_payload, 20u, generation);
}

inline bool decode_undo_token_with_kind(
    const std::vector<std::uint8_t>& payload,
    std::uint32_t magic,
    std::uint32_t version,
    std::uint32_t* out_kind,
    std::uint64_t* out_id,
    std::uint64_t* out_generation) {
    if (!out_kind ||
        !out_id ||
        !out_generation ||
        payload.size() != kUndoTokenWithKindSize) {
        return false;
    }
    std::uint32_t raw_magic = 0u;
    std::uint32_t raw_version = 0u;
    if (!read_u32_at(payload, 0u, &raw_magic) ||
        !read_u32_at(payload, 4u, &raw_version) ||
        !read_u32_at(payload, 8u, out_kind) ||
        !read_u64_at(payload, 12u, out_id) ||
        !read_u64_at(payload, 20u, out_generation)) {
        return false;
    }
    return raw_magic == magic &&
           raw_version == version &&
           *out_id != 0u &&
           *out_generation != 0u;
}

inline bool undo_transport_debug_enabled() {
    static const bool enabled =
        envTruthy(std::getenv("ANIMATIONAPP_UNDO_DEBUG")) ||
        envTruthy(std::getenv("ANIMATIONAPP_INPUT_DEBUG"));
    return enabled;
}

inline void log_structural_cel_zero_export(const char* label, bool success) {
    if (!undo_transport_debug_enabled()) {
        return;
    }
    ENGINE_LOG_BRIDGE(
        "structural_cel_command label=%s success=%d exported_payloads=0 exported_bytes=0",
        label ? label : "unknown",
        success ? 1 : 0);
}

} // namespace AnimationAPP
