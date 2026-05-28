#include "engine/engine_instance.h"

#include "engine_api.h"
#include "platform/log.h"
#include "rendering/renderer.h"
#include "utils/utilities.h"

namespace AnimationAPP {

std::unique_ptr<EngineInstance> EngineInstance::create(const EngineInitParams* params)
{
    if (!params) {
        return nullptr;
    }

    if (params->log_callback) {
        setLogCallback(params->log_callback);
    }

    Utilities::setBasePaths(
        params->assets_path ? params->assets_path : "assets/",
        params->docs_path ? params->docs_path : "");

    auto instance = std::make_unique<EngineInstance>();
    if (!instance->m_renderer->initEngine(params)) {
        return nullptr;
    }
    return instance;
}

EngineInstance::EngineInstance()
    : m_renderer(std::make_unique<Renderer>())
{
}

EngineInstance::~EngineInstance()
{
    shutdown();
}

void EngineInstance::shutdown()
{
    if (m_renderer) {
        m_renderer->shutdown();
        m_renderer.reset();
    }
}

Renderer& EngineInstance::renderer()
{
    return *m_renderer;
}

const Renderer& EngineInstance::renderer() const
{
    return *m_renderer;
}

} // namespace AnimationAPP
