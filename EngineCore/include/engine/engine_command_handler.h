#pragma once

#include "engine_api.h"
#include "engine/engine_api_validation.h"

#include <cstddef>
#include <cstdint>

namespace AnimationAPP {

class EngineInstance;

class EngineCommandHandler {
public:
    explicit EngineCommandHandler(EngineApiErrorSink error_sink);

    EngineResponse handle(
        EngineInstance& engine,
        EngineCommandType type,
        const std::uint8_t* payload,
        std::size_t payload_size);

    static void release_response_payload();

private:
    EngineApiErrorSink m_error_sink;
};

} // namespace AnimationAPP
