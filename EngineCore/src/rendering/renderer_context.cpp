#include "rendering/renderer.h"

#include "brush_engine/brush_preset_store.h"
#include "common/log.h"
#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"
#include "common/icon_lib.h"

namespace AnimationAPP
{

bool Renderer::initializeGLFunctions()
{
#ifdef USING_DESKTOP_GL
    if (!gladLoadGL()) {
        ENGINE_LOG_ERROR("Failed to initialize GLAD");
        return false;
    }
    ENGINE_LOG("GLAD initialized successfully");
    return true;
#else
    return true;
#endif
}

void Renderer::shutdown()
{
    m_transformOverlayController.shutdown();
    m_projectSession.clearUndoStore();
    m_projectSession.m_rasterLayerRuntimes.shutdown();
    m_brushInput.shutdown();
    m_viewportOverlay.shutdown();

    IconLib::Shutdown();

    m_compositionRenderer.shutdown();
    m_frameCache.shutdown();
    m_thumbnailRenderer.shutdown();
    m_presentation.shutdown();
    m_effectExecutor.shutdown();
    m_layerCompositePass.shutdown();

    GlHelpers::shutdownScratchFbo();
}

bool Renderer::initializeOverlay()
{
    if (!m_viewportOverlay.initialize()) {
        ENGINE_LOG_ERROR("Renderer::initializeOverlay - failed to initialize viewport overlay");
        return false;
    }
    m_viewportOverlay.setViewport(m_viewportWidth, m_viewportHeight);
    return true;
}

void Renderer::onContextLost()
{
    m_projectSession.clearUndoStore();

#ifdef PLATFORM_ANDROID
    if (render_debug_enabled()) {
        ENGINE_LOG("Renderer::onContextLost - Android PlatformBackup path backing up raster runtime pixels");
    }
    m_projectSession.m_rasterLayerRuntimes.backupAndReleaseGpuResourcesForPlatformBackup();
#else
    ENGINE_LOG_ERROR(
        "Renderer::onContextLost - unexpected non-Android context loss; skipping raster readback backups");
#endif

    if (render_debug_enabled()) {
        ENGINE_LOG("OpenGL Context Lost - Cleaning up resources");
    }
    m_presentation.releaseContextResources();
    m_brushInput.releaseContextResources();
    m_transformOverlayController.releaseContextResources();
    m_thumbnailRenderer.shutdown();
    m_compositionRenderer.shutdown();
    if (render_debug_enabled()) {
        ENGINE_LOG("Renderer::onContextLost - frame cache GPU targets invalidated");
    }
    m_frameCache.shutdown();
    m_projectSession.m_brushToolState.releaseGpuResourcesForContextLoss();
    m_effectExecutor.shutdown();
    m_layerCompositePass.shutdown();
    m_viewportOverlay.shutdown();
    GlHelpers::shutdownScratchFbo();
}

void Renderer::onContextRestored()
{
#ifndef PLATFORM_ANDROID
    ENGINE_LOG_ERROR(
        "Renderer::onContextRestored - unsupported non-Android context restore path; restart renderer");
    return;
#endif

    if (render_debug_enabled()) {
        ENGINE_LOG("OpenGL Context Restored - Re-initializing");
    }

    if (!initializeGLFunctions()) {
        ENGINE_LOG_ERROR("Renderer::onContextRestored - GL function reload failed");
        return;
    }
    glDisable(GL_DITHER);
    if (!initializeOverlay()) {
        ENGINE_LOG_ERROR("Renderer::onContextRestored - overlay initialization failed");
        return;
    }
    IconLib::ReloadAllIcons();
    if (!m_projectSession.m_brushToolState.reloadResources()) {
        ENGINE_LOG_ERROR("Renderer::onContextRestored - brush tool resources reload failed");
    }

    if (render_debug_enabled()) {
        ENGINE_LOG("Renderer::onContextRestored - recreating paint runtime targets/resources");
    }
    m_projectSession.m_rasterLayerRuntimes.recreateGpuResourcesForContextRestore();

    if (render_debug_enabled()) {
        ENGINE_LOG("Renderer::onContextRestored - recreating render passes");
    }
    if (!m_layerCompositePass.recreate()) {
        ENGINE_LOG_ERROR("Renderer::onContextRestored - layer composite pass recreation failed");
    }
    m_compositionRenderer.invalidateEffectRuntimes();
    if (!m_effectExecutor.recreate()) {
        ENGINE_LOG_ERROR("Renderer::onContextRestored - effect executor recreation failed");
    }
    if (!m_presentation.recreatePass()) {
        ENGINE_LOG_ERROR("Renderer::onContextRestored - present pass recreation failed");
    }
    if (!m_compositionRenderer.initialize()) {
        ENGINE_LOG_ERROR("Renderer::onContextRestored - composition renderer initialization failed");
    }
    if (render_debug_enabled()) {
        ENGINE_LOG("Renderer::onContextRestored - frame cache starts empty after context restore");
    }
    if (!m_frameCache.initialize(m_frameCacheConfig)) {
        ENGINE_LOG_ERROR("Renderer::onContextRestored - frame cache initialization failed");
    }

    setViewport(0, 0, m_viewportWidth, m_viewportHeight);

    if (render_debug_enabled()) {
        ENGINE_LOG("Context restoration complete");
    }
}

void Renderer::setClearColor(float r, float g, float b, float a)
{
    glClearColor(r, g, b, a);
}

void Renderer::clear()
{
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

bool Renderer::initEngine(const EngineInitParams* params)
{
    m_viewportWidth = params->viewport_width;
    m_viewportHeight = params->viewport_height;

    if (!initializeGLFunctions()) {
        ENGINE_LOG_ERROR("Failed to initialize OpenGL functions");
        return false;
    }

    ENGINE_LOG("OpenGL Version: %s", glGetString(GL_VERSION));
    ENGINE_LOG("GLSL Version: %s", glGetString(GL_SHADING_LANGUAGE_VERSION));
    ENGINE_LOG("Renderer: %s", glGetString(GL_RENDERER));
    if (render_debug_enabled()) {
#ifdef USING_DESKTOP_GL
        const int has_khr_debug = GLAD_GL_KHR_debug ? 1 : 0;
        const int has_arb_debug = GLAD_GL_ARB_debug_output ? 1 : 0;
#ifdef GL_ARB_buffer_storage
        const int has_arb_buffer_storage = GLAD_GL_ARB_buffer_storage ? 1 : 0;
        void* gl_buffer_storage_proc = reinterpret_cast<void*>(glBufferStorage);
#else
        const int has_arb_buffer_storage = 0;
        void* gl_buffer_storage_proc = nullptr;
#endif
#else
        const int has_khr_debug = 0;
        const int has_arb_debug = 0;
        const int has_arb_buffer_storage = 0;
        void* gl_buffer_storage_proc = nullptr;
#endif
        ENGINE_LOG(
            "[render.debug] Renderer::initEngine capabilities viewport=%dx%d "
            "KHR_debug=%d ARB_debug=%d ARB_buffer_storage=%d glBufferStorage=%p",
            m_viewportWidth,
            m_viewportHeight,
            has_khr_debug,
            has_arb_debug,
            has_arb_buffer_storage,
            gl_buffer_storage_proc);
        render_debug_log_gl_errors("Renderer::initEngine after GL strings");
    }
    glDisable(GL_DITHER);
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("Renderer::initEngine after glDisable(GL_DITHER)");
    }

    if (!m_layerCompositePass.initialize()) {
        ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize layer composite pass");
        return false;
    }
    if (!m_effectExecutor.initialize()) {
        ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize effect executor");
        return false;
    }
    if (!m_presentation.initialize()) {
        ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize present pass");
        return false;
    }
    if (!m_compositionRenderer.initialize()) {
        ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize composition renderer");
        return false;
    }
    if (!m_frameCache.initialize(m_frameCacheConfig)) {
        ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize frame cache");
        return false;
    }

    if (!initializeOverlay()) {
        ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize viewport overlay");
        return false;
    }

    setViewport(0, 0, m_viewportWidth, m_viewportHeight);

    checkGLError("Renderer initialization");

    ensure_default_brush_presets_in_preferences();
    if (!initializeProjectDocumentDefaults()) {
        ENGINE_LOG_ERROR("Failed to initialize default project document");
        return false;
    }

    return true;
}

bool Renderer::initializeProjectDocumentDefaults()
{
    m_projectSession.m_projectDocument = make_default_project_document();

    if (m_projectSession.m_projectDocument.compositions.empty()) {
        ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - missing compositions");
        return false;
    }

    Composition* active_composition =
        find_composition_by_id(
            m_projectSession.m_projectDocument,
            m_projectSession.m_projectDocument.active_composition_id);
    if (!active_composition) {
        ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active composition id not found");
        return false;
    }
    if (active_composition->width == 0u || active_composition->height == 0u) {
        ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active composition has invalid size");
        return false;
    }
    if (active_composition->duration_frames == 0u) {
        ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - composition duration is invalid");
        return false;
    }
    if (active_composition->active_frame.to_frame_units() < 0 ||
        active_composition->active_frame.to_frame_units() >=
            static_cast<std::int64_t>(active_composition->duration_frames) *
                static_cast<std::int64_t>(FrameTime::kSubframeResolution)) {
        ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active frame out of bounds");
        return false;
    }
    if (active_composition->active_layer_id != 0u &&
        !find_layer_by_id(*active_composition, active_composition->active_layer_id)) {
        ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active layer id not found");
        return false;
    }

    m_projectSession.m_rasterLayerRuntimes.clear();
    if (!m_projectSession.m_rasterLayerRuntimes.rebuild(
            m_projectSession.m_projectDocument)) {
        ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - failed to build raster runtime bindings");
        return false;
    }
    if (active_composition->active_layer_id != 0u &&
        !ensureActivePaintLayerRuntime()) {
        ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active raster runtime initialization failed");
        return false;
    }

    return true;
}

} // namespace AnimationAPP

void checkGLError(const char* operation)
{
    GLenum error;
    while ((error = glGetError()) != GL_NO_ERROR) {
        ENGINE_LOG_ERROR("OpenGL Error after %s: 0x%x", operation, error);
    }
}
