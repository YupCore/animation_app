#include "project/renderer_project_session.h"

namespace AnimationAPP
{

RendererProjectSession::~RendererProjectSession()
{
    shutdown();
}

void RendererProjectSession::shutdown()
{
    m_undoEntries.clear();
    m_rasterLayerRuntimes.shutdown();
}

} // namespace AnimationAPP
