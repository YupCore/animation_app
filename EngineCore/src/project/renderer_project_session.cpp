#include "project/renderer_project_session.h"

namespace AnimationAPP
{

RendererProjectSession::~RendererProjectSession()
{
    shutdown();
}

void RendererProjectSession::shutdown()
{
    std::vector<std::uint8_t>().swap(m_pendingBrushStrokeUndoToken);
    m_brushStrokeHistory.clear();
    m_nativeUndoEntries.clear();
    m_rasterLayerRuntimes.shutdown();
}

} // namespace AnimationAPP
