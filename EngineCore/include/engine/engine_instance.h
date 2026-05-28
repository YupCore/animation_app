#pragma once

#include "engine_api.h"

#include <memory>

namespace AnimationAPP {

class Renderer;

class EngineInstance {
public:
    static std::unique_ptr<EngineInstance> create(const EngineInitParams* params);

    EngineInstance();
    ~EngineInstance();

    EngineInstance(const EngineInstance&) = delete;
    EngineInstance& operator=(const EngineInstance&) = delete;

    EngineInstance(EngineInstance&&) = delete;
    EngineInstance& operator=(EngineInstance&&) = delete;

    void shutdown();

    Renderer& renderer();
    const Renderer& renderer() const;

private:
    std::unique_ptr<Renderer> m_renderer;
};

} // namespace AnimationAPP
