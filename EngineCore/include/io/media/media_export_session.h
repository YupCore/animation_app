#pragma once

#include "engine_api.h"

#include <memory>
#include <string>

namespace AnimationAPP {

class RendererProjectSession;
namespace media { struct HardwareCapabilities; }

class MediaExportSession {
public:
    MediaExportSession();
    ~MediaExportSession();

    MediaExportSession(const MediaExportSession&) = delete;
    MediaExportSession& operator=(const MediaExportSession&) = delete;

    MediaExportSession(MediaExportSession&&) noexcept;
    MediaExportSession& operator=(MediaExportSession&&) noexcept;

    bool getCapabilities(
        EngineMediaExportCapabilities* out_capabilities,
        EngineMediaExportCapability* out_entries,
        std::uint32_t entry_capacity,
        const media::HardwareCapabilities* hardware_caps = nullptr) const;
    bool start(
        const RendererProjectSession& project_session,
        const EngineMediaExportRequest& request,
        std::string* out_error);
    bool poll(
        const RendererProjectSession& project_session,
        EngineMediaExportProgress* out_progress);
    bool isActive() const;
    void cancelActiveExport();

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace AnimationAPP
