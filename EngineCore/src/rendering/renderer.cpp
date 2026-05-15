#include "rendering/renderer.h"
#include "brush_engine/brush_preset_store.h"
#include "io/paint_layer_runtime_io.h"
#include "io/png_io.h"
#include "io/project_io.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "platform/log.h"
#include "platform/time.h"
#include <glm.hpp>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include "utils/icon_lib.h"
#include "generated/fonts.h"
#include "generated/images.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <string>
#include <tuple>
#include <vector>

namespace AnimationAPP
{
    namespace {

    RasterLayerRuntimeState* find_raster_runtime_state(
        std::vector<RasterLayerBinding>& bindings,
        std::vector<RasterLayerRuntimeState>& runtime_states,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::uint32_t payload_index) {
        for (const RasterLayerBinding& binding : bindings) {
            if (binding.composition_id != composition_id ||
                binding.layer_id != layer_id ||
                binding.payload_index != payload_index) {
                continue;
            }
            if (binding.runtime_index >= runtime_states.size()) {
                return nullptr;
            }
            return &runtime_states[binding.runtime_index];
        }
        return nullptr;
    }

    const RasterLayerRuntimeState* find_raster_runtime_state(
        const std::vector<RasterLayerBinding>& bindings,
        const std::vector<RasterLayerRuntimeState>& runtime_states,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::uint32_t payload_index) {
        for (const RasterLayerBinding& binding : bindings) {
            if (binding.composition_id != composition_id ||
                binding.layer_id != layer_id ||
                binding.payload_index != payload_index) {
                continue;
            }
            if (binding.runtime_index >= runtime_states.size()) {
                return nullptr;
            }
            return &runtime_states[binding.runtime_index];
        }
        return nullptr;
    }

    bool raster_layer_entry_is_valid(const Composition& composition, const Layer& layer) {
        if (layer.kind != LayerKind::Raster) {
            return false;
        }
        if (layer.payload_index >= composition.raster_layers.size()) {
            return false;
        }
        const RasterLayer& raster = composition.raster_layers[layer.payload_index];
        if (raster.layer_id != layer.id) {
            return false;
        }
        return raster.width > 0u && raster.height > 0u;
    }

    bool resolve_active_payload_index(
        const ProjectDocument& document,
        std::uint32_t* out_payload_index) {
        if (!out_payload_index) {
            return false;
        }
        const Composition* composition = find_composition_by_id(
            document,
            document.active_composition_id);
        if (!composition) {
            return false;
        }
        const Layer* layer = find_layer_by_id(*composition, document.active_layer_id);
        if (!layer || layer->kind != LayerKind::Raster) {
            return false;
        }
        if (layer->payload_index >= composition->raster_layers.size()) {
            return false;
        }
        const RasterLayer& canonical = composition->raster_layers[layer->payload_index];
        if (canonical.layer_id != layer->id || canonical.width == 0u || canonical.height == 0u) {
            return false;
        }
        const RasterLayer::RasterFrameExposure* exposure =
            find_raster_exposure(canonical, composition->active_frame);
        if (!exposure) {
            return false;
        }
        if (exposure->raster_payload_index >= composition->raster_layers.size()) {
            return false;
        }
        const RasterLayer& raster = composition->raster_layers[exposure->raster_payload_index];
        if (raster.layer_id != layer->id || raster.width == 0u || raster.height == 0u) {
            return false;
        }
        *out_payload_index = exposure->raster_payload_index;
        return true;
    }

    bool scale_rgba8_nearest(
        const ImageRgba8& source,
        int dst_width,
        int dst_height,
        ImageRgba8* out_image) {
        if (!out_image) {
            return false;
        }
        if (source.width <= 0 ||
            source.height <= 0 ||
            dst_width <= 0 ||
            dst_height <= 0) {
            return false;
        }

        const std::size_t source_width = static_cast<std::size_t>(source.width);
        const std::size_t source_height = static_cast<std::size_t>(source.height);
        const std::size_t dst_width_size = static_cast<std::size_t>(dst_width);
        const std::size_t dst_height_size = static_cast<std::size_t>(dst_height);
        if (source.pixels.size() != source_width * source_height * 4u) {
            return false;
        }
        if (dst_width_size >
                (std::numeric_limits<std::size_t>::max)() / 4u ||
            dst_height_size >
                (std::numeric_limits<std::size_t>::max)() /
                    (dst_width_size * 4u)) {
            return false;
        }

        ImageRgba8 scaled;
        scaled.width = dst_width;
        scaled.height = dst_height;
        scaled.pixels.resize(dst_width_size * dst_height_size * 4u);

        for (int y = 0; y < dst_height; ++y) {
            const int src_y = (y * source.height) / dst_height;
            for (int x = 0; x < dst_width; ++x) {
                const int src_x = (x * source.width) / dst_width;
                const std::size_t dst_index =
                    static_cast<std::size_t>((y * dst_width + x) * 4);
                const std::size_t src_index =
                    static_cast<std::size_t>((src_y * source.width + src_x) * 4);
                scaled.pixels[dst_index + 0u] = source.pixels[src_index + 0u];
                scaled.pixels[dst_index + 1u] = source.pixels[src_index + 1u];
                scaled.pixels[dst_index + 2u] = source.pixels[src_index + 2u];
                scaled.pixels[dst_index + 3u] = source.pixels[src_index + 3u];
            }
        }

        *out_image = std::move(scaled);
        return true;
    }

    std::size_t count_raster_runtime_entries(const ProjectDocument& document) {
        std::size_t count = 0u;
        for (const Composition& composition : document.compositions) {
            for (const Layer& layer : composition.layers) {
                if (!raster_layer_entry_is_valid(composition, layer)) {
                    continue;
                }
                std::vector<std::uint32_t> payload_indices;
                payload_indices.push_back(layer.payload_index);
                const RasterLayer& canonical = composition.raster_layers[layer.payload_index];
                for (const RasterLayer::RasterFrameExposure& exposure : canonical.exposures) {
                    if (std::find(
                            payload_indices.begin(),
                            payload_indices.end(),
                            exposure.raster_payload_index) == payload_indices.end()) {
                        payload_indices.push_back(exposure.raster_payload_index);
                    }
                }
                count += payload_indices.size();
            }
        }
        return count;
    }

    RasterLayerRuntimeLookup build_runtime_lookup(
        const std::vector<RasterLayerBinding>& bindings,
        const std::vector<RasterLayerRuntimeState>& runtime_states) {
        RasterLayerRuntimeLookup lookup;
        lookup.bindings = &bindings;
        lookup.runtime_states = &runtime_states;
        return lookup;
    }

    } // namespace

    Renderer::Renderer()
        : m_compositionRenderer(
              &m_layerCompositePass, &m_onionSkinPass, &m_effectPass) {}

    Renderer::~Renderer()
    {
        shutdown();
    }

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
        for (RasterLayerRuntimeState& runtime_state : m_rasterLayerRuntimeStates) {
            if (!runtime_state.paint_runtime) {
                continue;
            }
            runtime_state.paint_runtime->shutdown();
            runtime_state.paint_runtime.reset();
        }
        m_rasterLayerRuntimeStates.clear();
        m_rasterLayerBindings.clear();

        if (ImGui::GetCurrentContext()) {
            ImGui_ImplOpenGL3_Shutdown();
            ImGui::DestroyContext();
        }

        IconLib::Shutdown();

        m_compositionRenderer.shutdown();
        m_frameCache.shutdown();
        m_effectPass.shutdown();
        m_onionSkinPass.shutdown();
        m_layerCompositePass.shutdown();
        m_presentPass.shutdown();
    }

    void Renderer::render()
    {
        if (!ensureRasterLayerRuntimeForActiveLayer()) {
            ENGINE_LOG_ERROR("Renderer::render - active raster runtime unavailable");
            return;
        }
        PaintLayerRuntime* active_canvas = findActivePaintLayerRuntime();
        if (!active_canvas || !active_canvas->isValid()) {
            ENGINE_LOG_ERROR("Renderer::render - active canvas unavailable");
            return;
        }
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::render begin viewport=%dx%d render_fbo=%u render_valid=%d "
                "active_comp=%u active_layer=%u runtime_bindings=%zu runtime_states=%zu "
                "renderer_drawing=%d pen_down=%d frame_dirty=%d canvas=%dx%d canvas_drawing=%d display_tex=%u",
                m_viewportWidth,
                m_viewportHeight,
                m_renderFBO.getID(),
                m_renderFBO.isValid() ? 1 : 0,
                m_projectDocument.active_composition_id,
                m_projectDocument.active_layer_id,
                m_rasterLayerBindings.size(),
                m_rasterLayerRuntimeStates.size(),
                m_isDrawing ? 1 : 0,
                m_penDown ? 1 : 0,
                m_frameDirty ? 1 : 0,
                active_canvas->getWidth(),
                active_canvas->getHeight(),
                active_canvas->isDrawing() ? 1 : 0,
                active_canvas->getDisplayTextureID());
            render_debug_log_gl_errors("Renderer::render begin");
        }

        // Delta time
        auto frameNow = Time::now();
        m_lastFrameTime     = frameNow;
        m_frameTimerStarted = true;

        // Flush pending file ops (written by deliverDialogResult / engine_save / engine_load)
        std::string pending_save_path;
        std::string pending_load_path;
        {
            std::lock_guard<std::mutex> lock(m_dialogMutex);
            pending_save_path.swap(m_pendingSavePath);
            pending_load_path.swap(m_pendingLoadPath);
        }
        if (!pending_save_path.empty() && !saveActiveRasterLayerToFile(pending_save_path)) {
            ENGINE_LOG_ERROR("Renderer::render - failed to save active raster layer to '%s'", pending_save_path.c_str());
        }
        if (!pending_load_path.empty() && !loadActiveRasterLayerFromFile(pending_load_path)) {
            ENGINE_LOG_ERROR("Renderer::render - failed to load active raster layer from '%s'", pending_load_path.c_str());
        }

        // Advance canvas compositing (brush strokes → FBO ping-pong)
        active_canvas->update();
        if (render_debug_enabled()) {
            render_debug_log_gl_errors("Renderer::render after PaintLayerRuntime::update");
            render_debug_log_texture_summary(
                "active canvas after update",
                active_canvas->getDisplayTextureID(),
                active_canvas->getWidth(),
                active_canvas->getHeight());
        }
        if (!renderActiveCompositionFrame()) {
            ENGINE_LOG_ERROR("Renderer::render - failed to render active composition");
            Framebuffer::bindDefault();
            return;
        }
        m_frameDirty = false;

        // Restore default FBO — platform plugin owns swap/present.
        Framebuffer::bindDefault();
        render_debug_log_gl_errors("Renderer::render end");
    }

    void Renderer::recreateImGuiResources()
    {
        if (ImGui::GetCurrentContext()) {
            if (ImGui::GetIO().BackendRendererName != nullptr)
                ImGui_ImplOpenGL3_Shutdown();
            ImGui::DestroyContext();
        }

        ImGui::CreateContext();

#if defined(USING_GLES)
        ImGui_ImplOpenGL3_Init("#version 300 es");
#else
        ImGui_ImplOpenGL3_Init("#version 330");
#endif

        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
        io.ConfigWindowsMoveFromTitleBarOnly = true;
        io.MouseDrawCursor         = false;
        io.ConfigWindowsResizeFromEdges = true;

        io.Fonts->Clear();
        float fontSize = 14.0f;
        ImFontConfig fontConfig;
        fontConfig.FontDataOwnedByAtlas = false;
        io.Fonts->AddFontFromMemoryTTF(
            reinterpret_cast<void*>(Resources::ttfGilroy), sizeof(Resources::ttfGilroy),
            fontSize, &fontConfig);
        g_fontIcons = io.Fonts->AddFontFromMemoryTTF(
            reinterpret_cast<void*>(Resources::ttfIcons), sizeof(Resources::ttfIcons),
            fontSize * 2, &fontConfig);
        io.Fonts->Build();

        auto& style = ImGui::GetStyle();
        style.WindowRounding  = 0.0f;
        style.WindowBorderSize = 0.0f;
        style.WindowPadding   = ImVec2(0, 0);

#if defined(PLATFORM_ANDROID)
        style.GrabMinSize   = 40.0f;
        style.ScrollbarSize = 35.0f;
        style.FramePadding  = ImVec2(12, 10);
        style.ItemSpacing   = ImVec2(12, 12);
        style.ItemInnerSpacing = ImVec2(10, 10);
        style.TouchExtraPadding = ImVec2(5.0f, 5.0f);
        style.WindowBorderSize  = 0.0f;
        style.WindowTitleAlign  = ImVec2(0.5f, 0.5f);
#endif

        ImGui::StyleColorsDark();
        auto* colors = style.Colors;
        colors[ImGuiCol_WindowBg]       = ImVec4(0.08f, 0.08f, 0.09f, 0.94f);
        colors[ImGuiCol_Header]         = ImVec4(0.20f, 0.25f, 0.35f, 0.80f);
        colors[ImGuiCol_HeaderHovered]  = ImVec4(0.26f, 0.35f, 0.50f, 0.80f);
        colors[ImGuiCol_HeaderActive]   = ImVec4(0.30f, 0.45f, 0.65f, 1.00f);
        colors[ImGuiCol_Button]         = ImVec4(0.15f, 0.15f, 0.18f, 1.00f);
        colors[ImGuiCol_ButtonHovered]  = ImVec4(0.24f, 0.24f, 0.28f, 1.00f);
        colors[ImGuiCol_ButtonActive]   = ImVec4(0.30f, 0.30f, 0.35f, 1.00f);
    }

    void Renderer::onContextLost()
    {
        ENGINE_LOG("App entering background - Backing up canvas...");
        for (RasterLayerRuntimeState& runtime_state : m_rasterLayerRuntimeStates) {
            if (!runtime_state.paint_runtime) {
                continue;
            }
            runtime_state.paint_runtime->backup();
            runtime_state.paint_runtime->releaseGpuResourcesForContextLoss();
        }

        ENGINE_LOG("OpenGL Context Lost - Cleaning up resources");
        m_renderFBO.destroy();
        m_readbackBuffer = ReadbackBuffer{};
        m_compositionRenderer.shutdown();
        m_frameCache.shutdown();
        m_effectPass.shutdown();
        m_onionSkinPass.shutdown();
        m_layerCompositePass.shutdown();
        m_presentPass.shutdown();

        if (ImGui::GetCurrentContext()) {
            ImGui_ImplOpenGL3_Shutdown();
            ImGui::DestroyContext();
        }
    }

    void Renderer::onContextRestored()
    {
        ENGINE_LOG("OpenGL Context Restored - Re-initializing");

        // Context is already rebound by the platform layer before this call.
        initializeGLFunctions();
        glDisable(GL_DITHER);
        recreateImGuiResources();
        IconLib::ReloadAllIcons();

        for (RasterLayerRuntimeState& runtime_state : m_rasterLayerRuntimeStates) {
            if (!runtime_state.paint_runtime) {
                continue;
            }
            runtime_state.paint_runtime->onResourcesRecreated();
        }

        if (!m_layerCompositePass.recreate()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - layer composite pass recreation failed");
        }
        if (!m_onionSkinPass.recreate()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - onion skin pass recreation failed");
        }
        if (!m_effectPass.recreate()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - effect pass recreation failed");
        }
        if (!m_presentPass.recreate()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - present pass recreation failed");
        }
        if (!m_compositionRenderer.initialize()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - composition renderer initialization failed");
        }
        if (!m_frameCache.initialize(m_frameCacheConfig)) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - frame cache initialization failed");
        }

        setViewport(0, 0, m_viewportWidth, m_viewportHeight);

        ENGINE_LOG("Context restoration complete");
    }

    void Renderer::setClearColor(float r, float g, float b, float a)
    {
        glClearColor(r, g, b, a);
    }

    void Renderer::clear()
    {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    void Renderer::setViewport(int x, int y, int width, int height)
    {
        if (width <= 0 || height <= 0) {
            ENGINE_LOG("Renderer::setViewport - Invalid dimensions: %dx%d", width, height);
            return;
        }

        const bool size_unchanged =
            width == m_viewportWidth &&
            height == m_viewportHeight;
        if (size_unchanged && m_renderFBO.isValid()) {
            glViewport(x, y, width, height);
            return;
        }

        m_viewportWidth  = width;
        m_viewportHeight = height;
        glViewport(x, y, width, height);
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::setViewport x=%d y=%d size=%dx%d render_fbo_valid=%d",
                x,
                y,
                width,
                height,
                m_renderFBO.isValid() ? 1 : 0);
        }

        m_renderFBO.destroy();
        if (!m_renderFBO.create("RendererOutput", make_output_rgba8_desc(width, height))) {
            ENGINE_LOG_ERROR("Renderer::setViewport - failed to recreate render FBO");
        }

        m_readbackBuffer = ReadbackBuffer{};
    }

    void Renderer::readPixels(void* dst, int stride)
    {
        if (!dst || !m_renderFBO.isValid()) return;

        const int w = m_viewportWidth;
        const int h = m_viewportHeight;
        if (w <= 0 || h <= 0) return;

        const int rowBytes = (stride > 0) ? stride : w * 4;

        // Presentation/readback boundary contract: read display-oriented RGBA8
        // rows from the output FBO, use packed GL rows, then repack only when
        // the caller stride is wider than width * 4. No render pass relies on
        // this GL_READ_FRAMEBUFFER or pack-alignment state after return.
        glBindFramebuffer(GL_READ_FRAMEBUFFER, m_renderFBO.getID());
        glPixelStorei(GL_PACK_ALIGNMENT, 1);

        if (rowBytes == w * 4) {
            // Render target is already display-oriented; direct packed readback.
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, dst);
        } else {
            // Non-packed stride path: one packed readback, then repack rows.
            if (!m_readbackBuffer.ensure_size(w, h, 4)) {
                glPixelStorei(GL_PACK_ALIGNMENT, 4);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
                return;
            }
            std::uint8_t* scratch = m_readbackBuffer.data();
            if (!scratch) {
                glPixelStorei(GL_PACK_ALIGNMENT, 4);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
                return;
            }
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, scratch);
            m_readbackBuffer.copy_to(dst, w, h, 4, rowBytes);
        }

        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    }

    bool Renderer::needsContinuousRendering() const
    {
        const PaintLayerRuntime* active_canvas = findActivePaintLayerRuntime();
        if (!active_canvas) {
            return false;
        }

        // Render while a stroke is active. Airbrush and other time-based modes
        // may still request continuous updates via PaintLayerRuntime::needsContinuousRendering().
        return m_frameDirty ||
               active_canvas->isDrawing() ||
               active_canvas->needsContinuousRendering();
    }

    void Renderer::requestFrame()
    {
        m_frameDirty = true;
    }

    void Renderer::invalidateActiveCompositionFrameCache()
    {
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.active_composition_id);
        if (!composition) {
            m_frameCache.invalidateAll();
            return;
        }
        m_frameCache.invalidateComposition(composition->id);
    }

    bool Renderer::renderActiveCompositionFrame()
    {
        if (!m_renderFBO.isValid()) {
            return false;
        }

        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::renderActiveCompositionFrame render_fbo=%u render_size=%dx%d active_comp=%u active_layer=%u",
                m_renderFBO.getID(),
                m_renderFBO.getWidth(),
                m_renderFBO.getHeight(),
                m_projectDocument.active_composition_id,
                m_projectDocument.active_layer_id);
        }

        m_frameCache.beginFrameTick();
        const RasterLayerRuntimeLookup lookup = build_runtime_lookup(
            m_rasterLayerBindings,
            m_rasterLayerRuntimeStates);
        const PaintLayerRuntime* active_canvas = findActivePaintLayerRuntime();
        const bool bypass_cache_for_live_edit =
            active_canvas &&
            (active_canvas->isDrawing() || active_canvas->needsContinuousRendering());

        if (bypass_cache_for_live_edit) {
            // Live-edit frames must reflect current stroke evolution; render directly.
            if (!m_compositionRenderer.renderComposition(
                    m_projectDocument,
                    m_projectDocument.active_composition_id,
                    lookup)) {
                ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - live composition render failed");
                return false;
            }
        } else {
            CompositionRenderRequest request;
            request.document = &m_projectDocument;
            request.composition_id = m_projectDocument.active_composition_id;
            request.runtime_lookup = &lookup;
            request.quality_tier = 0u;
            if (!m_compositionRenderer.renderWithCache(&m_frameCache, request)) {
                ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - composition render failed");
                return false;
            }
        }

        const Framebuffer* composition_output = m_compositionRenderer.currentOutput();
        if (!composition_output) {
            ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - composition output missing");
            return false;
        }

        if (render_debug_enabled()) {
            const Texture2D* composition_texture = composition_output->getColorTexture();
            render_debug_log_texture_summary(
                "composition output before present",
                composition_texture ? composition_texture->getID() : 0u,
                composition_output->getWidth(),
                composition_output->getHeight());
        }

        if (!m_presentPass.presentToOutput(*composition_output, m_renderFBO)) {
            ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - present pass failed");
            return false;
        }
        if (render_debug_enabled()) {
            const Texture2D* render_texture = m_renderFBO.getColorTexture();
            render_debug_log_texture_summary(
                "renderer output after present",
                render_texture ? render_texture->getID() : 0u,
                m_renderFBO.getWidth(),
                m_renderFBO.getHeight());
            render_debug_log_gl_errors("Renderer::renderActiveCompositionFrame");
        }
        return true;
    }

    PaintLayerRuntime* Renderer::findActivePaintLayerRuntime()
    {
        std::uint32_t active_payload_index = 0u;
        if (!resolve_active_payload_index(m_projectDocument, &active_payload_index)) {
            return nullptr;
        }
        const RasterLayerRuntimeState* state = find_raster_runtime_state(
            m_rasterLayerBindings,
            m_rasterLayerRuntimeStates,
            m_projectDocument.active_composition_id,
            m_projectDocument.active_layer_id,
            active_payload_index);
        if (!state) {
            return nullptr;
        }
        return state->paint_runtime.get();
    }

    const PaintLayerRuntime* Renderer::findActivePaintLayerRuntime() const
    {
        std::uint32_t active_payload_index = 0u;
        if (!resolve_active_payload_index(m_projectDocument, &active_payload_index)) {
            return nullptr;
        }
        const RasterLayerRuntimeState* state = find_raster_runtime_state(
            m_rasterLayerBindings,
            m_rasterLayerRuntimeStates,
            m_projectDocument.active_composition_id,
            m_projectDocument.active_layer_id,
            active_payload_index);
        if (!state) {
            return nullptr;
        }
        return state->paint_runtime.get();
    }

    PaintLayerRuntime* Renderer::getActivePaintLayerRuntime()
    {
        if (!ensureRasterLayerRuntimeForActiveLayer()) {
            return nullptr;
        }
        return findActivePaintLayerRuntime();
    }

    bool Renderer::createProject(const ProjectSettings& settings)
    {
        if (settings.width == 0u ||
            settings.height == 0u ||
            settings.fps_num == 0u ||
            settings.fps_den == 0u ||
            settings.duration_frames == 0u) {
            return false;
        }

        ProjectDocument document = make_default_project_document();
        document.settings = settings;
        if (document.compositions.empty()) {
            return false;
        }

        Composition& composition = document.compositions[0];
        composition.width = settings.width;
        composition.height = settings.height;
        composition.duration_frames = settings.duration_frames;
        composition.active_frame.frame_index = 0;
        composition.onion_skin.enabled = false;
        composition.render_revision = 1u;
        for (Layer& layer : composition.layers) {
            if (layer.kind != LayerKind::Raster) {
                continue;
            }
            layer.render_revision = 1u;
            layer.frame_range.start_frame = 0;
            layer.frame_range.end_frame_exclusive =
                static_cast<std::int64_t>(settings.duration_frames);
            if (layer.payload_index >= composition.raster_layers.size()) {
                return false;
            }
            RasterLayer& raster = composition.raster_layers[layer.payload_index];
            if (raster.layer_id != layer.id) {
                return false;
            }
            raster.width = settings.width;
            raster.height = settings.height;
            raster.exposures.clear();
            raster.exposures.push_back({0, layer.payload_index});
        }

        ProjectDocument previous_document = m_projectDocument;
        std::vector<RasterLayerRuntimeState> previous_runtime_states =
            std::move(m_rasterLayerRuntimeStates);
        std::vector<RasterLayerBinding> previous_bindings =
            std::move(m_rasterLayerBindings);
        const bool previous_is_drawing = m_isDrawing;
        const bool previous_pen_down = m_penDown;
        const float previous_pen_pressure = m_penPressure;
        const float previous_smooth_pressure = m_smoothPressure;
        const bool previous_frame_dirty = m_frameDirty;

        m_projectDocument = std::move(document);
        m_rasterLayerRuntimeStates.clear();
        m_rasterLayerBindings.clear();
        m_isDrawing = false;
        m_penDown = false;
        m_penPressure = 1.0f;
        m_smoothPressure = 1.0f;
        m_frameDirty = true;

        if (!rebuildRasterLayerRuntimeBindings() ||
            !ensureRasterLayerRuntimeForActiveLayer()) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimeStates = std::move(previous_runtime_states);
            m_rasterLayerBindings = std::move(previous_bindings);
            m_isDrawing = previous_is_drawing;
            m_penDown = previous_pen_down;
            m_penPressure = previous_pen_pressure;
            m_smoothPressure = previous_smooth_pressure;
            m_frameDirty = previous_frame_dirty;
            return false;
        }
        m_frameCache.invalidateAll();
        return true;
    }

    bool Renderer::setActiveFrame(FrameTime frame)
    {
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.active_composition_id);
        if (!composition) {
            return false;
        }
        if (!composition->set_active_frame(frame)) {
            return false;
        }
        if (!ensureRasterLayerRuntimeForActiveLayer()) {
            return false;
        }
        m_isDrawing = false;
        m_penDown = false;
        m_penPressure = 1.0f;
        m_smoothPressure = 1.0f;
        m_frameDirty = true;
        return true;
    }

    bool Renderer::saveProjectToFile(const std::string& path)
    {
        if (path.empty()) {
            return false;
        }
        if (!rebuildRasterLayerRuntimeBindings()) {
            return false;
        }

        const auto read_layer = [](void* user_context,
                                   std::uint32_t composition_id,
                                   std::uint32_t layer_id,
                                   ImageRgba8* out_image) -> bool {
            if (!user_context || !out_image) {
                return false;
            }
            Renderer* renderer = static_cast<Renderer*>(user_context);
            Composition* composition =
                find_composition_by_id(renderer->m_projectDocument, composition_id);
            if (!composition) {
                return false;
            }
            Layer* layer = find_layer_by_id(*composition, layer_id);
            if (!layer || layer->kind != LayerKind::Raster) {
                return false;
            }
            if (layer->payload_index >= composition->raster_layers.size()) {
                return false;
            }
            RasterLayer& raster = composition->raster_layers[layer->payload_index];
            if (raster.layer_id != layer->id) {
                return false;
            }

            RasterLayerRuntimeState* runtime = find_raster_runtime_state(
                renderer->m_rasterLayerBindings,
                renderer->m_rasterLayerRuntimeStates,
                composition_id,
                layer_id,
                layer->payload_index);
            if (!runtime) {
                if (!renderer->rebuildRasterLayerRuntimeBindings()) {
                    return false;
                }
                runtime = find_raster_runtime_state(
                    renderer->m_rasterLayerBindings,
                    renderer->m_rasterLayerRuntimeStates,
                    composition_id,
                    layer_id,
                    layer->payload_index);
            }
            if (!runtime) {
                return false;
            }

            const bool needs_canvas_init =
                !runtime->paint_runtime ||
                runtime->width != raster.width ||
                runtime->height != raster.height;
            if (needs_canvas_init) {
                if (!runtime->paint_runtime) {
                    runtime->paint_runtime = std::make_unique<PaintLayerRuntime>();
                } else {
                    runtime->paint_runtime->shutdown();
                }
                if (!runtime->paint_runtime->initialize(
                        static_cast<int>(raster.width),
                        static_cast<int>(raster.height))) {
                    return false;
                }
                runtime->width = raster.width;
                runtime->height = raster.height;
            }
            if (!runtime->paint_runtime) {
                return false;
            }
            out_image->width = runtime->paint_runtime->getWidth();
            out_image->height = runtime->paint_runtime->getHeight();
            return runtime->paint_runtime->exportSrgbRgba8(&out_image->pixels);
        };

        ProjectRuntimeRasterSource source;
        source.user_context = this;
        source.read_layer_rgba8 = read_layer;

        return save_project(m_projectDocument, source, path.c_str());
    }

    bool Renderer::loadProjectFromFile(const std::string& path)
    {
        if (path.empty()) {
            return false;
        }

        ProjectDocument loaded_document;
        std::vector<std::tuple<std::uint32_t, std::uint32_t, ImageRgba8>> loaded_payloads;

        const auto write_layer = [](void* user_context,
                                    std::uint32_t composition_id,
                                    std::uint32_t layer_id,
                                    const ImageRgba8& image) -> bool {
            if (!user_context) {
                return false;
            }
            auto* payloads = static_cast<std::vector<std::tuple<std::uint32_t, std::uint32_t, ImageRgba8>>*>(user_context);
            payloads->push_back({composition_id, layer_id, image});
            return true;
        };

        ProjectRuntimeRasterSink sink;
        sink.user_context = &loaded_payloads;
        sink.write_layer_rgba8 = write_layer;

        if (!load_project(&loaded_document, sink, path.c_str())) {
            return false;
        }

        ProjectDocument previous_document = m_projectDocument;
        std::vector<RasterLayerRuntimeState> previous_runtime_states =
            std::move(m_rasterLayerRuntimeStates);
        std::vector<RasterLayerBinding> previous_bindings =
            std::move(m_rasterLayerBindings);
        const bool previous_is_drawing = m_isDrawing;
        const bool previous_pen_down = m_penDown;
        const float previous_pen_pressure = m_penPressure;
        const float previous_smooth_pressure = m_smoothPressure;
        const bool previous_frame_dirty = m_frameDirty;

        m_projectDocument = std::move(loaded_document);
        m_rasterLayerRuntimeStates.clear();
        m_rasterLayerBindings.clear();
        m_isDrawing = false;
        m_penDown = false;
        m_penPressure = 1.0f;
        m_smoothPressure = 1.0f;
        m_frameDirty = true;

        const auto rollback = [&]() {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimeStates = std::move(previous_runtime_states);
            m_rasterLayerBindings = std::move(previous_bindings);
            m_isDrawing = previous_is_drawing;
            m_penDown = previous_pen_down;
            m_penPressure = previous_pen_pressure;
            m_smoothPressure = previous_smooth_pressure;
            m_frameDirty = previous_frame_dirty;
        };

        if (!rebuildRasterLayerRuntimeBindings()) {
            rollback();
            return false;
        }

        for (const auto& payload : loaded_payloads) {
            const std::uint32_t composition_id = std::get<0>(payload);
            const std::uint32_t layer_id = std::get<1>(payload);
            Composition* composition =
                find_composition_by_id(m_projectDocument, composition_id);
            if (!composition) {
                rollback();
                return false;
            }
            Layer* layer = find_layer_by_id(*composition, layer_id);
            if (!layer || layer->kind != LayerKind::Raster) {
                rollback();
                return false;
            }
            if (layer->payload_index >= composition->raster_layers.size()) {
                rollback();
                return false;
            }
            const RasterLayer& raster = composition->raster_layers[layer->payload_index];
            if (raster.layer_id != layer->id) {
                rollback();
                return false;
            }

            RasterLayerRuntimeState* runtime = find_raster_runtime_state(
                m_rasterLayerBindings,
                m_rasterLayerRuntimeStates,
                composition_id,
                layer_id,
                layer->payload_index);
            if (!runtime) {
                if (!rebuildRasterLayerRuntimeBindings()) {
                    rollback();
                    return false;
                }
                runtime = find_raster_runtime_state(
                    m_rasterLayerBindings,
                    m_rasterLayerRuntimeStates,
                    composition_id,
                    layer_id,
                    layer->payload_index);
            }
            if (!runtime) {
                rollback();
                return false;
            }

            const bool needs_canvas_init =
                !runtime->paint_runtime ||
                runtime->width != raster.width ||
                runtime->height != raster.height;
            if (needs_canvas_init) {
                if (!runtime->paint_runtime) {
                    runtime->paint_runtime = std::make_unique<PaintLayerRuntime>();
                } else {
                    runtime->paint_runtime->shutdown();
                }
                if (!runtime->paint_runtime->initialize(
                        static_cast<int>(raster.width),
                        static_cast<int>(raster.height))) {
                    rollback();
                    return false;
                }
                runtime->width = raster.width;
                runtime->height = raster.height;
            }
            if (!runtime->paint_runtime) {
                rollback();
                return false;
            }

            const ImageRgba8& image = std::get<2>(payload);
            if (!runtime->paint_runtime->importSrgbRgba8(
                    image.pixels.data(),
                    image.width,
                    image.height,
                    /*pixels_top_to_bottom=*/true)) {
                rollback();
                return false;
            }
        }

        if (!ensureRasterLayerRuntimeForActiveLayer()) {
            rollback();
            return false;
        }

        m_frameCache.invalidateAll();
        m_frameDirty = true;
        return true;
    }

    bool Renderer::importImageToActiveRasterLayer(
        const char* path,
        bool fit_to_layer_bounds)
    {
        if (!path || !*path) {
            return false;
        }
        if (!ensureRasterLayerRuntimeForActiveLayer()) {
            return false;
        }

        Composition* composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.active_composition_id);
        if (!composition) {
            return false;
        }
        Layer* layer = find_layer_by_id(*composition, m_projectDocument.active_layer_id);
        if (!layer || layer->kind != LayerKind::Raster) {
            return false;
        }
        if (layer->payload_index >= composition->raster_layers.size()) {
            return false;
        }

        const RasterLayer& raster = composition->raster_layers[layer->payload_index];
        if (raster.layer_id != layer->id || raster.width == 0u || raster.height == 0u) {
            return false;
        }

        std::uint32_t active_payload_index = 0u;
        if (!resolve_active_payload_index(m_projectDocument, &active_payload_index)) {
            return false;
        }

        RasterLayerRuntimeState* runtime = find_raster_runtime_state(
            m_rasterLayerBindings,
            m_rasterLayerRuntimeStates,
            composition->id,
            layer->id,
            active_payload_index);
        if (!runtime || !runtime->paint_runtime || !runtime->paint_runtime->isValid()) {
            return false;
        }

        ImageRgba8 decoded;
        if (!read_png_rgba8(decoded, path)) {
            return false;
        }

        ImageRgba8 import_image = std::move(decoded);
        const bool dimension_mismatch =
            import_image.width != static_cast<int>(runtime->width) ||
            import_image.height != static_cast<int>(runtime->height);
        if (dimension_mismatch) {
            if (!fit_to_layer_bounds) {
                return false;
            }
            ImageRgba8 fitted;
            if (!scale_rgba8_nearest(
                    import_image,
                    static_cast<int>(runtime->width),
                    static_cast<int>(runtime->height),
                    &fitted)) {
                return false;
            }
            import_image = std::move(fitted);
        }

        if (!runtime->paint_runtime->importSrgbRgba8(
                import_image.pixels.data(),
                import_image.width,
                import_image.height,
                /*pixels_top_to_bottom=*/true)) {
            return false;
        }

        if (active_payload_index < composition->raster_layers.size()) {
            ++composition->raster_layers[active_payload_index].payload_token;
        }
        ++layer->render_revision;
        ++composition->render_revision;
        invalidateActiveCompositionFrameCache();
        m_frameDirty = true;
        return true;
    }

    bool Renderer::saveActiveRasterLayerToFile(const std::string& path)
    {
        PaintLayerRuntime* active_runtime = getActivePaintLayerRuntime();
        return active_runtime && save_paint_layer_runtime_png(*active_runtime, path);
    }

    bool Renderer::loadActiveRasterLayerFromFile(const std::string& path)
    {
        PaintLayerRuntime* active_runtime = getActivePaintLayerRuntime();
        return active_runtime && load_paint_layer_runtime_png(*active_runtime, path);
    }

    const BrushSettings* Renderer::getActiveBrushSettings() const
    {
        const PaintLayerRuntime* active_runtime = findActivePaintLayerRuntime();
        return active_runtime ? &active_runtime->getBrushSettings() : nullptr;
    }

    int Renderer::applyBrushSettings(const BrushSettings& settings)
    {
        PaintLayerRuntime* active_runtime = getActivePaintLayerRuntime();
        if (!active_runtime) {
            return 1;
        }
        return active_runtime->applyBrushSettings(settings);
    }

    bool Renderer::loadBrushPreset(const std::string& preset_name)
    {
        PaintLayerRuntime* active_runtime = getActivePaintLayerRuntime();
        if (!active_runtime) {
            return false;
        }
        BrushSettings next_settings;
        if (!load_brush_preset_from_preferences(
                preset_name,
                active_runtime->getBrushSettings(),
                &next_settings)) {
            return false;
        }
        return active_runtime->applyBrushSettings(next_settings) == 0;
    }

    void Renderer::setBrushSettings(const BrushSettings& settings)
    {
        if (applyBrushSettings(settings) != 0) {
            return;
        }
    }

    bool Renderer::handlePointer(const EnginePointerEvent& event)
    {
        if (!routePointerToActiveRasterLayer(event)) {
            ENGINE_LOG_ERROR("Renderer::handlePointer - failed to route pointer event to active raster layer");
            return false;
        }
        return true;
    }

    bool Renderer::routePointerToActiveRasterLayer(const EnginePointerEvent& event)
    {
        if (!ensureRasterLayerRuntimeForActiveLayer()) {
            return false;
        }

        PaintLayerRuntime* active_canvas = findActivePaintLayerRuntime();
        if (!active_canvas || !active_canvas->isValid()) {
            return false;
        }

        const auto event_phase = static_cast<EnginePointerEventType>(event.phase);
        const auto event_kind = static_cast<EnginePointerKind>(event.kind);

        float canvasX = event.x;
        float canvasY = event.y;

        // Preserve already-normalized canvas/document coordinates.
        if (event.coordinate_space == ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS) {
            if (m_viewportWidth > 0 && m_viewportHeight > 0) {
                canvasX = event.x / static_cast<float>(m_viewportWidth) *
                          static_cast<float>(active_canvas->getWidth());
                canvasY = event.y / static_cast<float>(m_viewportHeight) *
                          static_cast<float>(active_canvas->getHeight());
            } else {
                canvasX = 0.0f;
                canvasY = 0.0f;
            }
        }
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::pointer phase=%u kind=%u coord_space=%u raw=(%.2f,%.2f) canvas=(%.2f,%.2f) "
                "pressure=%.3f buttons=%u active_comp=%u active_layer=%u canvas_size=%dx%d renderer_drawing=%d canvas_drawing=%d",
                static_cast<unsigned>(event.phase),
                static_cast<unsigned>(event.kind),
                static_cast<unsigned>(event.coordinate_space),
                event.x,
                event.y,
                canvasX,
                canvasY,
                event.pressure,
                event.buttons,
                m_projectDocument.active_composition_id,
                m_projectDocument.active_layer_id,
                active_canvas->getWidth(),
                active_canvas->getHeight(),
                m_isDrawing ? 1 : 0,
                active_canvas->isDrawing() ? 1 : 0);
        }

        // Approximate dt from last rendered frame (render() and handlePointer share the mutex).
        float dt = m_frameTimerStarted
            ? (float)Time::elapsedSeconds(m_lastFrameTime, Time::now())
            : 1.0f / 60.0f;

        double now = Time::getTicksSec();

        switch (event_phase) {
        case ENGINE_POINTER_DOWN:
            m_penDown       = true;
            if (event_kind == ENGINE_POINTER_KIND_STYLUS) {
                m_penPressure = event.pressure > 0.0f ? event.pressure : 1.0f;
                m_penTilt.x   = event.tilt_x;
                m_penTilt.y   = event.tilt_y;
            } else {
                m_smoothPressure = event.pressure > 0.0f ? event.pressure : 1.0f;
                m_penPressure    = m_smoothPressure;
            }
            if (!m_isDrawing) {
                active_canvas->beginStroke(StrokePoint(
                    glm::vec2(canvasX, canvasY),
                    m_penPressure,
                    m_penTilt,
                    event.orientation_radians,
                    event.tilt_radians,
                    event.input_flags,
                    now));
                m_frameDirty = true;
                m_isDrawing = true;
                if (render_debug_enabled()) {
                    ENGINE_LOG(
                        "[render.debug] Renderer::pointer began stroke frame_dirty=%d renderer_drawing=%d canvas_drawing=%d display_tex=%u",
                        m_frameDirty ? 1 : 0,
                        m_isDrawing ? 1 : 0,
                        active_canvas->isDrawing() ? 1 : 0,
                        active_canvas->getDisplayTextureID());
                    render_debug_log_gl_errors("Renderer::pointer beginStroke");
                }
            }
            break;

        case ENGINE_POINTER_MOVE:
            if (event_kind == ENGINE_POINTER_KIND_STYLUS) {
                m_penPressure = event.pressure > 0.0f ? event.pressure : 1.0f;
                m_penTilt.x   = event.tilt_x;
                m_penTilt.y   = event.tilt_y;
            } else {
                float target     = event.pressure > 0.0f ? event.pressure : 1.0f;
                m_smoothPressure = glm::mix(m_smoothPressure, target, 0.3f);
                m_penPressure    = m_smoothPressure;
            }
            if (m_isDrawing && m_penDown) {
                active_canvas->continueStroke(StrokePoint(
                    glm::vec2(canvasX, canvasY),
                    m_penPressure,
                    m_penTilt,
                    event.orientation_radians,
                    event.tilt_radians,
                    event.input_flags,
                    now), dt);
                m_frameDirty = true;
                render_debug_log_gl_errors("Renderer::pointer continueStroke");
            } else {
                active_canvas->updateHoverPosition(glm::vec2(canvasX, canvasY), now);
            }
            break;

        case ENGINE_POINTER_UP:
        case ENGINE_POINTER_CANCEL:
            m_penDown       = false;
            m_penPressure   = 1.0f;
            if (m_isDrawing) {
                active_canvas->endStroke();
                Composition* composition = find_composition_by_id(
                    m_projectDocument,
                    m_projectDocument.active_composition_id);
                if (composition) {
                    Layer* layer = find_layer_by_id(
                        *composition,
                        m_projectDocument.active_layer_id);
                    if (layer) {
                        ++layer->render_revision;
                    }
                    ++composition->render_revision;
                }
                invalidateActiveCompositionFrameCache();
                m_frameDirty = true;
                m_isDrawing = false;
                if (render_debug_enabled()) {
                    ENGINE_LOG(
                        "[render.debug] Renderer::pointer ended stroke frame_dirty=%d renderer_drawing=%d canvas_drawing=%d display_tex=%u",
                        m_frameDirty ? 1 : 0,
                        m_isDrawing ? 1 : 0,
                        active_canvas->isDrawing() ? 1 : 0,
                        active_canvas->getDisplayTextureID());
                    render_debug_log_gl_errors("Renderer::pointer endStroke");
                    render_debug_log_texture_summary(
                        "active canvas after endStroke",
                        active_canvas->getDisplayTextureID(),
                        active_canvas->getWidth(),
                        active_canvas->getHeight());
                }
            }
            break;
        }

        return true;
    }

    void Renderer::setDialogCallback(DialogRequestCallback cb)
    {
        m_dialogCallback = std::move(cb);
    }

    void Renderer::deliverDialogResult(bool isSave, const std::string& path)
    {
        std::lock_guard<std::mutex> lock(m_dialogMutex);
        if (isSave) {
            m_pendingSavePath = path;
        } else {
            m_pendingLoadPath = path;
        }
    }

    bool Renderer::initEngine(const EngineInitParams* params)
    {
        m_viewportWidth  = params->viewport_width;
        m_viewportHeight = params->viewport_height;


        //     // Wire renderer dialog requests → Flutter callback.
        // setDialogCallback(
        // [this](int requestId, bool isSave) {
        //     {
        //         std::lock_guard<std::mutex> lk(m_dialogMapMutex);
        //         m_pendingDialogs[requestId] = isSave;
        //     }
        //     if (core->dialogCb)
        //         core->dialogCb(core, requestId, isSave ? 1 : 0, core->dialogData);
        // });

        // GL function loading (desktop only — platform already bound the context)
        if (!initializeGLFunctions()) {
            ENGINE_LOG_ERROR("Failed to initialize OpenGL functions");
            return false;
        }

        ENGINE_LOG("OpenGL Version: %s", glGetString(GL_VERSION));
        ENGINE_LOG("GLSL Version: %s", glGetString(GL_SHADING_LANGUAGE_VERSION));
        ENGINE_LOG("Renderer: %s", glGetString(GL_RENDERER));
        glDisable(GL_DITHER);
        if (render_debug_enabled()) {
            ENGINE_LOG("[render.debug] Renderer render debug enabled via ANIMATIONAPP_RENDER_DEBUG");
        }

        if (!m_layerCompositePass.initialize()) {
            ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize layer composite pass");
            return false;
        }
        if (!m_onionSkinPass.initialize()) {
            ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize onion skin pass");
            return false;
        }
        if (!m_effectPass.initialize()) {
            ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize effect pass");
            return false;
        }
        if (!m_presentPass.initialize()) {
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

        setViewport(0, 0, m_viewportWidth, m_viewportHeight);

        // Initialize ImGui
        recreateImGuiResources();

        checkGLError("Renderer initialization");

        IconLib::LoadIconFromMem("AAIcon", Resources::appIconPNG, sizeof(Resources::appIconPNG));
        if (!initializeProjectDocumentDefaults()) {
            ENGINE_LOG_ERROR("Failed to initialize default project document");
            return false;
        }

        return true;
    }

    bool Renderer::rebuildRasterLayerRuntimeBindings()
    {
        std::vector<RasterLayerRuntimeState> rebuilt_runtime_states;
        std::vector<RasterLayerBinding> rebuilt_bindings;

        for (Composition& composition : m_projectDocument.compositions) {
            for (Layer& layer : composition.layers) {
                if (!raster_layer_entry_is_valid(composition, layer)) {
                    if (layer.kind == LayerKind::Raster) {
                        ENGINE_LOG_ERROR(
                            "Renderer::rebuildRasterLayerRuntimeBindings - invalid raster layer entry (composition=%u layer=%u)",
                            composition.id,
                            layer.id);
                        return false;
                    }
                    if (layer.payload_index != std::numeric_limits<std::uint32_t>::max()) {
                        ENGINE_LOG_ERROR(
                            "Renderer::rebuildRasterLayerRuntimeBindings - non-raster layer has payload index (composition=%u layer=%u)",
                            composition.id,
                            layer.id);
                        return false;
                    }
                    continue;
                }

                const RasterLayer& canonical = composition.raster_layers[layer.payload_index];

                std::vector<std::uint32_t> payload_indices;
                payload_indices.push_back(layer.payload_index);
                for (const RasterLayer::RasterFrameExposure& exposure : canonical.exposures) {
                    if (exposure.raster_payload_index >= composition.raster_layers.size()) {
                        ENGINE_LOG_ERROR(
                            "Renderer::rebuildRasterLayerRuntimeBindings - exposure payload out of range (composition=%u layer=%u payload=%u)",
                            composition.id,
                            layer.id,
                            exposure.raster_payload_index);
                        return false;
                    }
                    if (std::find(
                            payload_indices.begin(),
                            payload_indices.end(),
                            exposure.raster_payload_index) == payload_indices.end()) {
                        payload_indices.push_back(exposure.raster_payload_index);
                    }
                }

                for (const std::uint32_t payload_index : payload_indices) {
                    const RasterLayer& raster = composition.raster_layers[payload_index];
                    if (raster.layer_id != layer.id ||
                        raster.width == 0u ||
                        raster.height == 0u) {
                        ENGINE_LOG_ERROR(
                            "Renderer::rebuildRasterLayerRuntimeBindings - invalid raster payload binding (composition=%u layer=%u payload=%u)",
                            composition.id,
                            layer.id,
                            payload_index);
                        return false;
                    }

                    RasterLayerRuntimeState runtime_state;
                    runtime_state.width = raster.width;
                    runtime_state.height = raster.height;

                    const RasterLayerRuntimeState* old_state = find_raster_runtime_state(
                        m_rasterLayerBindings,
                        m_rasterLayerRuntimeStates,
                        composition.id,
                        layer.id,
                        payload_index);
                    if (old_state && old_state->paint_runtime) {
                        // Preserve already-painted content when binding table is rebuilt.
                        const std::uint32_t old_index =
                            static_cast<std::uint32_t>(old_state - m_rasterLayerRuntimeStates.data());
                        runtime_state.paint_runtime = std::move(m_rasterLayerRuntimeStates[old_index].paint_runtime);
                    }

                    const std::uint32_t runtime_index =
                        static_cast<std::uint32_t>(rebuilt_runtime_states.size());
                    rebuilt_runtime_states.push_back(std::move(runtime_state));

                    RasterLayerBinding binding;
                    binding.composition_id = composition.id;
                    binding.layer_id = layer.id;
                    binding.payload_index = payload_index;
                    binding.runtime_index = runtime_index;
                    rebuilt_bindings.push_back(binding);
                }
            }
        }

        m_rasterLayerRuntimeStates = std::move(rebuilt_runtime_states);
        m_rasterLayerBindings = std::move(rebuilt_bindings);
        return true;
    }

    bool Renderer::ensureRasterLayerRuntimeForActiveLayer()
    {
        const std::size_t expected_binding_count =
            count_raster_runtime_entries(m_projectDocument);
        if ((m_rasterLayerBindings.empty() ||
             m_rasterLayerBindings.size() != expected_binding_count) &&
            !rebuildRasterLayerRuntimeBindings()) {
            return false;
        }

        RasterLayer* active_raster = find_editable_raster_layer(
            m_projectDocument,
            m_projectDocument.active_composition_id,
            m_projectDocument.active_layer_id);
        if (!active_raster) {
            if (!rebuildRasterLayerRuntimeBindings()) {
                return false;
            }
            active_raster = find_editable_raster_layer(
                m_projectDocument,
                m_projectDocument.active_composition_id,
                m_projectDocument.active_layer_id);
            if (!active_raster) {
                ENGINE_LOG_ERROR("Renderer::ensureRasterLayerRuntimeForActiveLayer - active editable raster layer not found");
                return false;
            }
        }

        std::uint32_t active_payload_index = 0u;
        if (!resolve_active_payload_index(m_projectDocument, &active_payload_index)) {
            ENGINE_LOG_ERROR("Renderer::ensureRasterLayerRuntimeForActiveLayer - active frame exposure payload not found");
            return false;
        }

        RasterLayerRuntimeState* active_runtime = find_raster_runtime_state(
            m_rasterLayerBindings,
            m_rasterLayerRuntimeStates,
            m_projectDocument.active_composition_id,
            m_projectDocument.active_layer_id,
            active_payload_index);
        if (!active_runtime) {
            if (!rebuildRasterLayerRuntimeBindings()) {
                return false;
            }
            active_runtime = find_raster_runtime_state(
                m_rasterLayerBindings,
                m_rasterLayerRuntimeStates,
                m_projectDocument.active_composition_id,
                m_projectDocument.active_layer_id,
                active_payload_index);
            if (!active_runtime) {
                ENGINE_LOG_ERROR("Renderer::ensureRasterLayerRuntimeForActiveLayer - runtime binding missing after rebuild");
                return false;
            }
        }

        if (active_raster->width > static_cast<std::uint32_t>(std::numeric_limits<int>::max()) ||
            active_raster->height > static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
            ENGINE_LOG_ERROR("Renderer::ensureRasterLayerRuntimeForActiveLayer - layer size too large for canvas");
            return false;
        }

        const bool needs_canvas_init =
            !active_runtime->paint_runtime ||
            active_runtime->width != active_raster->width ||
            active_runtime->height != active_raster->height;
        if (needs_canvas_init) {
            if (!active_runtime->paint_runtime) {
                active_runtime->paint_runtime = std::make_unique<PaintLayerRuntime>();
            } else {
                active_runtime->paint_runtime->shutdown();
            }
            if (!active_runtime->paint_runtime->initialize(
                    static_cast<int>(active_raster->width),
                    static_cast<int>(active_raster->height))) {
                ENGINE_LOG_ERROR("Renderer::ensureRasterLayerRuntimeForActiveLayer - failed to initialize raster canvas");
                return false;
            }
            active_runtime->width = active_raster->width;
            active_runtime->height = active_raster->height;
        }

        return active_runtime->paint_runtime && active_runtime->paint_runtime->isValid();
    }

    bool Renderer::initializeProjectDocumentDefaults()
    {
        m_projectDocument = make_default_project_document();

        const ProjectSettings& settings = m_projectDocument.settings;
        if (settings.width == 0u ||
            settings.height == 0u ||
            settings.fps_num == 0u ||
            settings.fps_den == 0u ||
            settings.duration_frames == 0u) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - invalid project settings");
            return false;
        }
        if (m_projectDocument.compositions.empty()) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - missing compositions");
            return false;
        }

        Composition* active_composition =
            find_composition_by_id(m_projectDocument, m_projectDocument.active_composition_id);
        if (!active_composition) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active composition id not found");
            return false;
        }
        if (active_composition->width == 0u || active_composition->height == 0u) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active composition has invalid size");
            return false;
        }
        if (active_composition->width != settings.width ||
            active_composition->height != settings.height) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - composition size must match project settings");
            return false;
        }
        if (active_composition->duration_frames == 0u) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - composition duration is invalid");
            return false;
        }
        if (active_composition->active_frame.frame_index < 0 ||
            active_composition->active_frame.frame_index >= static_cast<std::int64_t>(active_composition->duration_frames)) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active frame out of bounds");
            return false;
        }
        if (!find_layer_by_id(*active_composition, m_projectDocument.active_layer_id)) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active layer id not found");
            return false;
        }

        m_rasterLayerRuntimeStates.clear();
        m_rasterLayerBindings.clear();
        if (!rebuildRasterLayerRuntimeBindings()) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - failed to build raster runtime bindings");
            return false;
        }
        if (!ensureRasterLayerRuntimeForActiveLayer()) {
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
