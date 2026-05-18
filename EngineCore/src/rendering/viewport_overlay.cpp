#include "rendering/viewport_overlay.h"

#include "generated/fonts.h"
#include "platform/log.h"
#include <imgui.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cfloat>

namespace AnimationAPP {

namespace {

constexpr std::uint32_t kPrimaryButtonMask = 1u;
constexpr std::uint32_t kSecondaryButtonMask = 2u;
constexpr std::uint32_t kMiddleButtonMask = 4u;

void configure_imgui_style() {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.WindowBorderSize = 0.0f;
    style.WindowPadding = ImVec2(0.0f, 0.0f);

#if defined(PLATFORM_ANDROID)
    style.GrabMinSize = 40.0f;
    style.ScrollbarSize = 35.0f;
    style.FramePadding = ImVec2(12.0f, 10.0f);
    style.ItemSpacing = ImVec2(12.0f, 12.0f);
    style.ItemInnerSpacing = ImVec2(10.0f, 10.0f);
    style.TouchExtraPadding = ImVec2(5.0f, 5.0f);
    style.WindowBorderSize = 0.0f;
    style.WindowTitleAlign = ImVec2(0.5f, 0.5f);
#endif

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.08f, 0.08f, 0.09f, 0.94f);
    colors[ImGuiCol_Header] = ImVec4(0.20f, 0.25f, 0.35f, 0.80f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.26f, 0.35f, 0.50f, 0.80f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.30f, 0.45f, 0.65f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.15f, 0.15f, 0.18f, 1.00f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.24f, 0.24f, 0.28f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.30f, 0.30f, 0.35f, 1.00f);
}

} // namespace

bool ViewportOverlay::initialize() {
    shutdown();

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.ConfigWindowsResizeFromEdges = true;
    io.MouseDrawCursor = false;

    io.Fonts->Clear();
    ImFontConfig font_config{};
    font_config.FontDataOwnedByAtlas = false;
    io.Fonts->AddFontFromMemoryTTF(
        reinterpret_cast<void*>(Resources::ttfGilroy),
        sizeof(Resources::ttfGilroy),
        14.0f,
        &font_config);
    io.Fonts->AddFontFromMemoryTTF(
        reinterpret_cast<void*>(Resources::ttfIcons),
        sizeof(Resources::ttfIcons),
        28.0f,
        &font_config);

#if defined(USING_GLES)
    const bool backend_ready = ImGui_ImplOpenGL3_Init("#version 300 es");
#else
    const bool backend_ready = ImGui_ImplOpenGL3_Init("#version 330");
#endif
    if (!backend_ready) {
        ENGINE_LOG_ERROR("ViewportOverlay::initialize - ImGui OpenGL backend init failed");
        ImGui::DestroyContext();
        m_initialized = false;
        return false;
    }
    if (!m_brushTipPreviewPass.initialize()) {
        ENGINE_LOG_ERROR("ViewportOverlay::initialize - brush tip preview pass init failed");
        ImGui_ImplOpenGL3_Shutdown();
        ImGui::DestroyContext();
        m_initialized = false;
        return false;
    }

    configure_imgui_style();
    m_initialized = true;
    return true;
}

void ViewportOverlay::shutdown() {
    m_brushTipPreviewPass.shutdown();
    m_brushTipPreview = BrushTipPreview{};
    if (!ImGui::GetCurrentContext()) {
        m_initialized = false;
        return;
    }

    if (ImGui::GetIO().BackendRendererName != nullptr) {
        ImGui_ImplOpenGL3_Shutdown();
    }
    ImGui::DestroyContext();
    m_initialized = false;
}

void ViewportOverlay::setViewport(int width, int height) {
    m_viewportWidth = (std::max)(0, width);
    m_viewportHeight = (std::max)(0, height);
}

void ViewportOverlay::submitPointerEvent(
    const EnginePointerEvent& event,
    float output_x,
    float output_y) {
    if (!m_initialized || !ImGui::GetCurrentContext()) {
        return;
    }

    ImGuiIO& io = ImGui::GetIO();
    const auto phase = static_cast<EnginePointerEventType>(event.phase);
    if (phase == ENGINE_POINTER_CANCEL) {
        io.AddMouseButtonEvent(0, false);
        io.AddMouseButtonEvent(1, false);
        io.AddMouseButtonEvent(2, false);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        return;
    }

    io.AddMousePosEvent(output_x, output_y);

    const bool primary_down = (event.buttons & kPrimaryButtonMask) != 0u;
    const bool secondary_down = (event.buttons & kSecondaryButtonMask) != 0u;
    const bool middle_down = (event.buttons & kMiddleButtonMask) != 0u;
    io.AddMouseButtonEvent(0, primary_down);
    io.AddMouseButtonEvent(1, secondary_down);
    io.AddMouseButtonEvent(2, middle_down);
}

void ViewportOverlay::setBrushTipPreview(const BrushTipPreview& preview) {
    m_brushTipPreview = preview;
}

void ViewportOverlay::clearBrushTipPreview() {
    m_brushTipPreview = BrushTipPreview{};
}

void ViewportOverlay::render(Framebuffer& output_target) {
    if (!m_initialized || !ImGui::GetCurrentContext()) {
        return;
    }
    if (!output_target.isValid()) {
        return;
    }

    const int display_width = m_viewportWidth > 0 ? m_viewportWidth : output_target.getWidth();
    const int display_height = m_viewportHeight > 0 ? m_viewportHeight : output_target.getHeight();
    if (display_width <= 0 || display_height <= 0) {
        return;
    }

    if (!m_brushTipPreviewPass.render(output_target, m_brushTipPreview)) {
        ENGINE_LOG_ERROR("ViewportOverlay::render - brush tip preview failed");
    }

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(
        static_cast<float>(display_width),
        static_cast<float>(display_height));
    io.DeltaTime = 1.0f / 60.0f;

    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();
    ImGui::Render();

    output_target.bind(true, GL_FRAMEBUFFER);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

} // namespace AnimationAPP
