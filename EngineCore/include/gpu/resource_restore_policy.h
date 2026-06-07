#pragma once

#include <cstddef>

namespace AnimationAPP {

enum class GpuResourceRestorePolicy {
    Transient,
    Rebuildable,
    CpuPayload,
    PlatformBackup,
    NonRestorable,
};

inline constexpr std::size_t kLargeCpuMirrorWarningBytes = 4u * 1024u * 1024u;

inline const char* restore_policy_name(GpuResourceRestorePolicy policy)
{
    switch (policy) {
    case GpuResourceRestorePolicy::Transient:
        return "Transient";
    case GpuResourceRestorePolicy::Rebuildable:
        return "Rebuildable";
    case GpuResourceRestorePolicy::CpuPayload:
        return "CpuPayload";
    case GpuResourceRestorePolicy::PlatformBackup:
        return "PlatformBackup";
    case GpuResourceRestorePolicy::NonRestorable:
        return "NonRestorable";
    }
    return "Unknown";
}

inline bool restore_policy_keeps_cpu_payload(GpuResourceRestorePolicy policy)
{
    return policy == GpuResourceRestorePolicy::CpuPayload ||
        policy == GpuResourceRestorePolicy::PlatformBackup;
}

} // namespace AnimationAPP
