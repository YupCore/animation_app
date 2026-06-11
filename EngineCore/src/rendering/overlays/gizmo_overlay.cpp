#include "rendering/overlays/gizmo_overlay.h"
#include "gpu/gl_helpers.h"

#include "generated/fonts.h"
#include "common/log.h"

#include <imgui.h>
#include <ImGuizmo.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace AnimationAPP {

namespace {

constexpr std::uint32_t kPrimaryButtonMask = 1u;
constexpr std::uint32_t kSecondaryButtonMask = 2u;
constexpr std::uint32_t kMiddleButtonMask = 4u;
constexpr float kRectOutlineThicknessPx = 1.5f;
constexpr float kRectMoveFillAlpha = 0.08f;
constexpr float kPivotCrossHalfSizePx = 7.0f;
constexpr float kPivotHitRadiusPx = 8.0f;
constexpr float kRectHandleHitPaddingPx = 2.0f;
constexpr float kScopeLabelPadX = 8.0f;
constexpr float kScopeLabelPadY = 4.0f;
constexpr float kScopeLabelOffsetX = 6.0f;
constexpr float kScopeLabelOffsetY = 20.0f;

ImGuizmo::OPERATION operation_for_mode(EngineTransformOverlayMode mode) {
    switch (mode) {
        case ENGINE_TRANSFORM_OVERLAY_MODE_TRANSLATE:
            return static_cast<ImGuizmo::OPERATION>(
                ImGuizmo::TRANSLATE_X | ImGuizmo::TRANSLATE_Y);
        case ENGINE_TRANSFORM_OVERLAY_MODE_ROTATE:
            return ImGuizmo::ROTATE_Z;
        case ENGINE_TRANSFORM_OVERLAY_MODE_SCALE:
            return static_cast<ImGuizmo::OPERATION>(
                ImGuizmo::SCALE_X |
                ImGuizmo::SCALE_Y |
                ImGuizmo::SCALE_XU |
                ImGuizmo::SCALE_YU);
        case ENGINE_TRANSFORM_OVERLAY_MODE_RECT:
        default:
            return ImGuizmo::TRANSLATE_X;
    }
}

struct ScopeLabelStyle {
    ImU32 fill_color = 0u;
    ImU32 outline_color = 0u;
    ImU32 text_color = 0u;
};

void draw_scope_label(
    ImDrawList* draw,
    const ImVec2& anchor,
    const char* label,
    const ScopeLabelStyle& style) {
    if (!draw || !label || !label[0]) {
        return;
    }
    ImFont* font = ImGui::GetFont();
    if (!font) {
        return;
    }
    const float font_size = ImGui::GetFontSize();
    const ImVec2 text_size = font->CalcTextSizeA(
        font_size,
        FLT_MAX,
        0.0f,
        label);
    const ImVec2 offset_anchor(
        anchor.x + kScopeLabelOffsetX,
        anchor.y - kScopeLabelOffsetY);
    const ImVec2 min(offset_anchor.x, offset_anchor.y - text_size.y);
    const ImVec2 max(
        min.x + text_size.x + kScopeLabelPadX * 2.0f,
        min.y + text_size.y + kScopeLabelPadY * 2.0f);
    draw->AddRectFilled(min, max, style.fill_color, 5.0f);
    draw->AddRect(min, max, style.outline_color, 5.0f, 0, 1.0f);
    draw->AddText(
        ImVec2(min.x + kScopeLabelPadX, min.y + kScopeLabelPadY),
        style.text_color,
        label);
}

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

    ImGuizmo::Style& gizmo_style = ImGuizmo::GetStyle();
    gizmo_style.CenterCircleSize = 7.0f;
    gizmo_style.Colors[ImGuizmo::INACTIVE] =
        ImVec4(0.10f, 0.12f, 0.15f, 0.95f);
    gizmo_style.Colors[ImGuizmo::TRANSLATION_LINE] =
        ImVec4(0.10f, 0.12f, 0.15f, 0.82f);
    gizmo_style.Colors[ImGuizmo::SELECTION] =
        ImVec4(1.00f, 0.70f, 0.28f, 0.95f);
}

bool point_near(
    float px,
    float py,
    float tx,
    float ty,
    float radius) {
    const float dx = px - tx;
    const float dy = py - ty;
    return dx * dx + dy * dy <= radius * radius;
}

bool point_inside_parallelogram(
    float px,
    float py,
    const std::array<float, 8>& corners_xy) {
    const float tlx = corners_xy[0];
    const float tly = corners_xy[1];
    const float trx = corners_xy[2];
    const float try_ = corners_xy[3];
    const float blx = corners_xy[6];
    const float bly = corners_xy[7];
    const float ux = trx - tlx;
    const float uy = try_ - tly;
    const float vx = blx - tlx;
    const float vy = bly - tly;
    const float px_rel = px - tlx;
    const float py_rel = py - tly;
    const float uu = ux * ux + uy * uy;
    const float vv = vx * vx + vy * vy;
    const float pu = px_rel * ux + py_rel * uy;
    const float pv = px_rel * vx + py_rel * vy;
    if (uu <= 0.0f || vv <= 0.0f) {
        return false;
    }
    return pu >= 0.0f && pu <= uu && pv >= 0.0f && pv <= vv;
}

TransformOverlayRectTarget hit_test_rect_handles_and_pivot(
    const std::array<float, 8>& corners_xy,
    float handle_size_px,
    bool pivot_visible,
    float pivot_x,
    float pivot_y,
    float output_x,
    float output_y) {
    std::array<ImVec2, 8> handles = {};
    handles[0] = ImVec2(corners_xy[0], corners_xy[1]);
    handles[2] = ImVec2(corners_xy[2], corners_xy[3]);
    handles[4] = ImVec2(corners_xy[4], corners_xy[5]);
    handles[6] = ImVec2(corners_xy[6], corners_xy[7]);
    handles[1] = ImVec2(
        0.5f * (handles[0].x + handles[2].x),
        0.5f * (handles[0].y + handles[2].y));
    handles[3] = ImVec2(
        0.5f * (handles[2].x + handles[4].x),
        0.5f * (handles[2].y + handles[4].y));
    handles[5] = ImVec2(
        0.5f * (handles[4].x + handles[6].x),
        0.5f * (handles[4].y + handles[6].y));
    handles[7] = ImVec2(
        0.5f * (handles[6].x + handles[0].x),
        0.5f * (handles[6].y + handles[0].y));

    const float hit_radius =
        std::max(2.0f, 0.5f * handle_size_px + kRectHandleHitPaddingPx);
    for (int i = 0; i < 8; ++i) {
        if (point_near(
                output_x,
                output_y,
                handles[i].x,
                handles[i].y,
                hit_radius)) {
            return static_cast<TransformOverlayRectTarget>(
                static_cast<std::uint8_t>(TransformOverlayRectTarget::Handle0) + i);
        }
    }

    if (pivot_visible &&
        point_near(
            output_x,
            output_y,
            pivot_x,
            pivot_y,
            kPivotHitRadiusPx)) {
        return TransformOverlayRectTarget::Pivot;
    }
    return TransformOverlayRectTarget::None;
}

} // namespace

TransformOverlayRectTarget hit_test_transform_overlay_rect(
    const TransformOverlayRectGeometry& geometry,
    float output_x,
    float output_y,
    bool include_secondary,
    bool* out_secondary) {
    if (out_secondary) {
        *out_secondary = false;
    }
    if (!geometry.visible) {
        return TransformOverlayRectTarget::None;
    }

    const TransformOverlayRectTarget primary_hit = hit_test_rect_handles_and_pivot(
        geometry.corners_xy,
        geometry.handle_size_px,
        geometry.pivot_visible,
        geometry.pivot_x,
        geometry.pivot_y,
        output_x,
        output_y);
    if (primary_hit != TransformOverlayRectTarget::None) {
        return primary_hit;
    }

    if (include_secondary && geometry.secondary_visible) {
        const TransformOverlayRectTarget secondary_hit =
            hit_test_rect_handles_and_pivot(
                geometry.secondary_corners_xy,
                geometry.handle_size_px,
                false,
                0.0f,
                0.0f,
                output_x,
                output_y);
        if (secondary_hit != TransformOverlayRectTarget::None) {
            if (out_secondary) {
                *out_secondary = true;
            }
            return secondary_hit;
        }

        const bool primary_body_hit = point_inside_parallelogram(
            output_x,
            output_y,
            geometry.corners_xy);
        const bool secondary_body_hit = point_inside_parallelogram(
            output_x,
            output_y,
            geometry.secondary_corners_xy);
        const bool primary_is_frame = geometry.pivot_visible;
        if (primary_is_frame && secondary_body_hit) {
            if (out_secondary) {
                *out_secondary = true;
            }
            return TransformOverlayRectTarget::MoveRegion;
        }
        if (primary_body_hit) {
            return TransformOverlayRectTarget::MoveRegion;
        }
        if (secondary_body_hit) {
            if (out_secondary) {
                *out_secondary = true;
            }
            return TransformOverlayRectTarget::MoveRegion;
        }
        return TransformOverlayRectTarget::None;
    }

    if (point_inside_parallelogram(
            output_x,
            output_y,
            geometry.corners_xy)) {
        return TransformOverlayRectTarget::MoveRegion;
    }
    return TransformOverlayRectTarget::None;
}

bool GizmoOverlay::initialize() {
    shutdown();
    m_initialized = true;
    m_enabled = false;
    m_rectGeometry = TransformOverlayRectGeometry{};
    m_gizmoGeometry = TransformOverlayGizmoGeometry{};
    m_gizmoInteraction = TransformOverlayGizmoInteraction{};
    m_gizmoWasUsing = false;
    m_gizmoPointerNear = false;
    m_hoverTarget = TransformOverlayRectTarget::None;
    m_activeTarget = TransformOverlayRectTarget::None;
    m_primaryButtonDown = false;
    m_hasPointerPosition = false;
    return true;
}

void GizmoOverlay::shutdown() {
    shutdownContext();
    m_initialized = false;
    m_enabled = false;
    m_rectGeometry = TransformOverlayRectGeometry{};
    m_gizmoGeometry = TransformOverlayGizmoGeometry{};
    m_gizmoInteraction = TransformOverlayGizmoInteraction{};
    m_gizmoWasUsing = false;
    m_gizmoPointerNear = false;
    m_hoverTarget = TransformOverlayRectTarget::None;
    m_activeTarget = TransformOverlayRectTarget::None;
    m_primaryButtonDown = false;
    m_hasPointerPosition = false;
}

void GizmoOverlay::setViewport(int width, int height) {
    m_viewportWidth = std::max(0, width);
    m_viewportHeight = std::max(0, height);
}

void GizmoOverlay::setEnabled(bool enabled) {
    m_enabled = enabled;
    if (m_enabled && !ensureContext()) {
        m_enabled = false;
    }
}

void GizmoOverlay::setTransformOverlaySettings(
    const EngineTransformOverlaySettings& settings) {
    m_mode = static_cast<EngineTransformOverlayMode>(settings.mode);
    m_activeCompositionId = settings.active_composition_id;
    m_activeLayerId = settings.active_layer_id;
    setEnabled(settings.enabled != 0u);
    if (!m_enabled) {
        m_hoverTarget = TransformOverlayRectTarget::None;
        m_activeTarget = TransformOverlayRectTarget::None;
        m_primaryButtonDown = false;
        m_gizmoWasUsing = false;
        m_gizmoInteraction = TransformOverlayGizmoInteraction{};
    }
}

void GizmoOverlay::setTransformRectGeometry(
    const TransformOverlayRectGeometry& geometry) {
    m_rectGeometry = geometry;
    if (!m_rectGeometry.visible) {
        m_hoverTarget = TransformOverlayRectTarget::None;
        m_activeTarget = TransformOverlayRectTarget::None;
    }
}

void GizmoOverlay::setTransformGizmoGeometry(
    const TransformOverlayGizmoGeometry& geometry) {
    m_gizmoGeometry = geometry;
    if (!m_gizmoGeometry.visible) {
        m_gizmoWasUsing = false;
        m_gizmoPointerNear = false;
        m_gizmoInteraction = TransformOverlayGizmoInteraction{};
    }
}

TransformOverlayGizmoInteraction GizmoOverlay::consumeGizmoInteraction() {
    const TransformOverlayGizmoInteraction interaction = m_gizmoInteraction;
    m_gizmoInteraction = TransformOverlayGizmoInteraction{};
    return interaction;
}

bool GizmoOverlay::wantsPointerCapture() const {
    if (!m_initialized || !m_enabled) {
        return false;
    }
    if (m_mode == ENGINE_TRANSFORM_OVERLAY_MODE_RECT) {
        return m_activeTarget != TransformOverlayRectTarget::None;
    }
    if (!m_context) {
        return false;
    }
    ImGui::SetCurrentContext(m_context);
    if (ImGuizmo::IsUsing() || ImGuizmo::IsOver()) {
        return true;
    }
    const ImGuiIO& io = ImGui::GetIO();
    return io.WantCaptureMouse;
}

bool GizmoOverlay::pointerNearGizmo(float output_x, float output_y) const {
    if (!m_initialized || !m_enabled || !m_gizmoGeometry.visible) {
        return false;
    }
    if (!std::isfinite(output_x) || !std::isfinite(output_y)) {
        return false;
    }
    const float pivot_x = m_gizmoGeometry.model[12];
    const float pivot_y = m_gizmoGeometry.model[13];
    if (!std::isfinite(pivot_x) || !std::isfinite(pivot_y)) {
        return false;
    }
    const float min_viewport_dimension = static_cast<float>(
        std::max(1, std::min(m_viewportWidth, m_viewportHeight)));
    const float radius =
        std::clamp(min_viewport_dimension * 0.18f, 48.0f, 140.0f);
    const float dx = output_x - pivot_x;
    const float dy = output_y - pivot_y;
    return dx * dx + dy * dy <= radius * radius;
}

TransformOverlayRectInteraction GizmoOverlay::submitPointerEvent(
    const EnginePointerEvent& event,
    float output_x,
    float output_y) {
    TransformOverlayRectInteraction interaction;
    if (!m_initialized || !m_enabled || !ensureContext()) {
        return interaction;
    }

    ImGui::SetCurrentContext(m_context);
    ImGuiIO& io = ImGui::GetIO();
    const auto phase = static_cast<EnginePointerEventType>(event.phase);
    const TransformOverlayRectTarget previous_hover_target = m_hoverTarget;
    const TransformOverlayRectTarget previous_active_target = m_activeTarget;
    if (std::isfinite(output_x) && std::isfinite(output_y)) {
        m_lastPointerOutputX = output_x;
        m_lastPointerOutputY = output_y;
        m_hasPointerPosition = true;
    }
    const bool primary_down = (event.buttons & kPrimaryButtonMask) != 0u;
    m_primaryButtonDown = primary_down;

    if (phase == ENGINE_POINTER_CANCEL) {
        io.AddMouseButtonEvent(0, false);
        io.AddMouseButtonEvent(1, false);
        io.AddMouseButtonEvent(2, false);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        m_hoverTarget = TransformOverlayRectTarget::None;
        m_activeTarget = TransformOverlayRectTarget::None;
        m_primaryButtonDown = false;
        m_hasPointerPosition = false;
        if (m_mode == ENGINE_TRANSFORM_OVERLAY_MODE_RECT) {
            interaction.valid = true;
            interaction.drag_canceled =
                previous_active_target != TransformOverlayRectTarget::None;
            interaction.needs_overlay_render =
                previous_hover_target != m_hoverTarget ||
                previous_active_target != m_activeTarget;
            interaction.target = previous_active_target;
            interaction.output_x = output_x;
            interaction.output_y = output_y;
        }
        return interaction;
    }

    io.AddMousePosEvent(output_x, output_y);

    const bool secondary_down = (event.buttons & kSecondaryButtonMask) != 0u;
    const bool middle_down = (event.buttons & kMiddleButtonMask) != 0u;
    io.AddMouseButtonEvent(0, primary_down);
    io.AddMouseButtonEvent(1, secondary_down);
    io.AddMouseButtonEvent(2, middle_down);

    if (m_mode == ENGINE_TRANSFORM_OVERLAY_MODE_RECT && m_rectGeometry.visible) {
        const TransformOverlayRectTarget hit_target = hitTestRect(output_x, output_y);
        if (phase == ENGINE_POINTER_DOWN && primary_down) {
            m_activeTarget = hit_target;
        } else if (!primary_down &&
                   (phase == ENGINE_POINTER_UP ||
                    phase == ENGINE_POINTER_MOVE ||
                    phase == ENGINE_POINTER_HOVER)) {
            m_activeTarget = TransformOverlayRectTarget::None;
        }
        m_hoverTarget = hit_target;

        interaction.valid = true;
        interaction.drag_began =
            previous_active_target == TransformOverlayRectTarget::None &&
            m_activeTarget != TransformOverlayRectTarget::None;
        interaction.drag_ended =
            previous_active_target != TransformOverlayRectTarget::None &&
            m_activeTarget == TransformOverlayRectTarget::None &&
            phase == ENGINE_POINTER_UP;
        interaction.needs_overlay_render =
            previous_hover_target != m_hoverTarget ||
            previous_active_target != m_activeTarget;
        interaction.target = m_activeTarget != TransformOverlayRectTarget::None
            ? m_activeTarget
            : previous_active_target;
        interaction.output_x = output_x;
        interaction.output_y = output_y;
    } else if (m_mode == ENGINE_TRANSFORM_OVERLAY_MODE_RECT) {
        interaction.valid = true;
        interaction.target = previous_active_target;
        interaction.output_x = output_x;
        interaction.output_y = output_y;
    } else {
        const bool was_near = m_gizmoPointerNear;
        m_gizmoPointerNear = pointerNearGizmo(output_x, output_y);
        interaction.valid = true;
        interaction.needs_overlay_render = m_gizmoPointerNear || was_near;
        interaction.output_x = output_x;
        interaction.output_y = output_y;
    }
    return interaction;
}

void GizmoOverlay::render(Framebuffer& output_target) {
    if (!m_initialized || !m_enabled || !output_target.isValid() || !ensureContext()) {
        return;
    }

    const int display_width =
        m_viewportWidth > 0 ? m_viewportWidth : output_target.getWidth();
    const int display_height =
        m_viewportHeight > 0 ? m_viewportHeight : output_target.getHeight();
    if (display_width <= 0 || display_height <= 0) {
        return;
    }

    ImGui::SetCurrentContext(m_context);
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(
        static_cast<float>(display_width),
        static_cast<float>(display_height));
    io.DeltaTime = 1.0f / 60.0f;

    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();
    ImGuizmo::BeginFrame();
    drawRectOverlay();
    drawGizmoOverlay();
    ImGui::Render();

    GlHelpers::bindFramebuffer(output_target, true, GL_FRAMEBUFFER);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool GizmoOverlay::ensureContext() {
    if (m_context) {
        return true;
    }

    m_context = ImGui::CreateContext();
    if (!m_context) {
        return false;
    }
    ImGui::SetCurrentContext(m_context);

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
        ENGINE_LOG_ERROR("GizmoOverlay::ensureContext - ImGui OpenGL backend init failed");
        ImGui::DestroyContext(m_context);
        m_context = nullptr;
        return false;
    }

    configure_imgui_style();
    return true;
}

void GizmoOverlay::shutdownContext() {
    if (!m_context) {
        return;
    }
    ImGui::SetCurrentContext(m_context);
    if (ImGui::GetIO().BackendRendererName != nullptr) {
        ImGui_ImplOpenGL3_Shutdown();
    }
    ImGui::DestroyContext(m_context);
    m_context = nullptr;
}

TransformOverlayRectTarget GizmoOverlay::hitTestRect(
    float output_x,
    float output_y) const {
    return hit_test_transform_overlay_rect(
        m_rectGeometry,
        output_x,
        output_y,
        false,
        nullptr);
}

void GizmoOverlay::drawRectOverlay() {
    if (m_mode != ENGINE_TRANSFORM_OVERLAY_MODE_RECT || !m_rectGeometry.visible) {
        return;
    }

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (!draw) {
        return;
    }

    const ImVec2 tl(m_rectGeometry.corners_xy[0], m_rectGeometry.corners_xy[1]);
    const ImVec2 tr(m_rectGeometry.corners_xy[2], m_rectGeometry.corners_xy[3]);
    const ImVec2 br(m_rectGeometry.corners_xy[4], m_rectGeometry.corners_xy[5]);
    const ImVec2 bl(m_rectGeometry.corners_xy[6], m_rectGeometry.corners_xy[7]);
    const ImVec2 pivot(m_rectGeometry.pivot_x, m_rectGeometry.pivot_y);
    const ImVec2 secondary_tl(
        m_rectGeometry.secondary_corners_xy[0],
        m_rectGeometry.secondary_corners_xy[1]);
    const ImVec2 secondary_tr(
        m_rectGeometry.secondary_corners_xy[2],
        m_rectGeometry.secondary_corners_xy[3]);
    const ImVec2 secondary_br(
        m_rectGeometry.secondary_corners_xy[4],
        m_rectGeometry.secondary_corners_xy[5]);
    const ImVec2 secondary_bl(
        m_rectGeometry.secondary_corners_xy[6],
        m_rectGeometry.secondary_corners_xy[7]);

    const ImU32 outline_color = IM_COL32(84, 171, 255, 255);
    const ImU32 hover_color = IM_COL32(255, 191, 88, 255);
    const ImU32 secondary_outline_color = IM_COL32(190, 205, 224, 145);
    const ImU32 move_fill_color = IM_COL32(
        84,
        171,
        255,
        static_cast<int>(255.0f * kRectMoveFillAlpha));
    const ImU32 pivot_color = IM_COL32(28, 31, 36, 255);
    const ImU32 pivot_halo_color = IM_COL32(238, 242, 247, 245);

    const bool move_hovered =
        m_hoverTarget == TransformOverlayRectTarget::MoveRegion ||
        m_activeTarget == TransformOverlayRectTarget::MoveRegion;
    draw->AddQuadFilled(tl, tr, br, bl, move_hovered ? move_fill_color : IM_COL32(0, 0, 0, 0));

    const ImU32 active_outline_color =
        m_hoverTarget != TransformOverlayRectTarget::None ||
            m_activeTarget != TransformOverlayRectTarget::None
            ? hover_color
            : outline_color;
    draw->AddQuad(tl, tr, br, bl, active_outline_color, kRectOutlineThicknessPx);
    if (m_rectGeometry.secondary_visible) {
        draw->AddQuad(
            secondary_tl,
            secondary_tr,
            secondary_br,
            secondary_bl,
            secondary_outline_color,
            1.0f);
    }

    std::array<ImVec2, 8> handles = {};
    handles[0] = tl;
    handles[2] = tr;
    handles[4] = br;
    handles[6] = bl;
    handles[1] = ImVec2(0.5f * (tl.x + tr.x), 0.5f * (tl.y + tr.y));
    handles[3] = ImVec2(0.5f * (tr.x + br.x), 0.5f * (tr.y + br.y));
    handles[5] = ImVec2(0.5f * (br.x + bl.x), 0.5f * (br.y + bl.y));
    handles[7] = ImVec2(0.5f * (bl.x + tl.x), 0.5f * (bl.y + tl.y));

    const float half_handle = std::max(2.0f, 0.5f * m_rectGeometry.handle_size_px);
    for (int i = 0; i < 8; ++i) {
        const TransformOverlayRectTarget target = static_cast<TransformOverlayRectTarget>(
            static_cast<std::uint8_t>(TransformOverlayRectTarget::Handle0) + i);
        const bool hovered = m_hoverTarget == target || m_activeTarget == target;
        const ImU32 fill = hovered ? hover_color : outline_color;
        const ImVec2 p0(handles[i].x - half_handle, handles[i].y - half_handle);
        const ImVec2 p1(handles[i].x + half_handle, handles[i].y + half_handle);
        draw->AddRectFilled(p0, p1, fill);
        draw->AddRect(p0, p1, IM_COL32(20, 20, 20, 230), 0.0f, 0, 1.0f);
    }

    if (m_rectGeometry.pivot_visible) {
        const bool pivot_hovered =
            m_hoverTarget == TransformOverlayRectTarget::Pivot ||
                m_activeTarget == TransformOverlayRectTarget::Pivot;
        const ImU32 pivot_draw_color = pivot_hovered ? hover_color : pivot_color;
        draw->AddLine(
            ImVec2(pivot.x - kPivotCrossHalfSizePx - 1.0f, pivot.y),
            ImVec2(pivot.x + kPivotCrossHalfSizePx + 1.0f, pivot.y),
            pivot_halo_color,
            3.0f);
        draw->AddLine(
            ImVec2(pivot.x, pivot.y - kPivotCrossHalfSizePx - 1.0f),
            ImVec2(pivot.x, pivot.y + kPivotCrossHalfSizePx + 1.0f),
            pivot_halo_color,
            3.0f);
        draw->AddLine(
            ImVec2(pivot.x - kPivotCrossHalfSizePx, pivot.y),
            ImVec2(pivot.x + kPivotCrossHalfSizePx, pivot.y),
            pivot_draw_color,
            1.5f);
        draw->AddLine(
            ImVec2(pivot.x, pivot.y - kPivotCrossHalfSizePx),
            ImVec2(pivot.x, pivot.y + kPivotCrossHalfSizePx),
            pivot_draw_color,
            1.5f);
        draw->AddCircleFilled(pivot, 3.5f, pivot_halo_color, 12);
        draw->AddCircleFilled(pivot, 2.2f, pivot_draw_color, 12);
    }

    if (m_rectGeometry.secondary_visible) {
        const bool primary_is_frame = m_rectGeometry.pivot_visible;
        const ScopeLabelStyle active_label_style = {
            IM_COL32(18, 27, 40, 230),
            active_outline_color,
            IM_COL32(238, 244, 250, 255),
        };
        const ScopeLabelStyle inactive_label_style = {
            IM_COL32(16, 20, 27, 185),
            secondary_outline_color,
            IM_COL32(198, 207, 219, 235),
        };
        draw_scope_label(
            draw,
            tl,
            primary_is_frame ? "FRAME" : "ARTWORK",
            active_label_style);
        draw_scope_label(
            draw,
            secondary_tl,
            primary_is_frame ? "ARTWORK" : "FRAME",
            inactive_label_style);
    }
}

void GizmoOverlay::drawBoundsGuideOverlay() {
    if (m_mode == ENGINE_TRANSFORM_OVERLAY_MODE_RECT || !m_rectGeometry.visible) {
        return;
    }
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (!draw) {
        return;
    }
    const ImVec2 tl(m_rectGeometry.corners_xy[0], m_rectGeometry.corners_xy[1]);
    const ImVec2 tr(m_rectGeometry.corners_xy[2], m_rectGeometry.corners_xy[3]);
    const ImVec2 br(m_rectGeometry.corners_xy[4], m_rectGeometry.corners_xy[5]);
    const ImVec2 bl(m_rectGeometry.corners_xy[6], m_rectGeometry.corners_xy[7]);
    const ImVec2 secondary_tl(
        m_rectGeometry.secondary_corners_xy[0],
        m_rectGeometry.secondary_corners_xy[1]);
    draw->AddQuad(
        tl,
        tr,
        br,
        bl,
        IM_COL32(28, 31, 36, 125),
        1.0f);
    if (m_rectGeometry.secondary_visible) {
        draw->AddQuad(
            secondary_tl,
            ImVec2(
                m_rectGeometry.secondary_corners_xy[2],
                m_rectGeometry.secondary_corners_xy[3]),
            ImVec2(
                m_rectGeometry.secondary_corners_xy[4],
                m_rectGeometry.secondary_corners_xy[5]),
            ImVec2(
                m_rectGeometry.secondary_corners_xy[6],
                m_rectGeometry.secondary_corners_xy[7]),
            IM_COL32(190, 205, 224, 135),
            1.0f);
    }
    if (m_rectGeometry.pivot_visible) {
        draw->AddCircleFilled(
            ImVec2(m_rectGeometry.pivot_x, m_rectGeometry.pivot_y),
            4.0f,
            IM_COL32(238, 242, 247, 220),
            12);
        draw->AddCircleFilled(
            ImVec2(m_rectGeometry.pivot_x, m_rectGeometry.pivot_y),
            2.6f,
            IM_COL32(28, 31, 36, 255),
            12);
    }
    if (m_rectGeometry.secondary_visible) {
        const bool primary_is_frame = m_rectGeometry.pivot_visible;
        const ScopeLabelStyle primary_label_style = {
            IM_COL32(18, 27, 40, 208),
            IM_COL32(84, 171, 255, 220),
            IM_COL32(238, 244, 250, 255),
        };
        const ScopeLabelStyle secondary_label_style = {
            IM_COL32(16, 20, 27, 165),
            IM_COL32(190, 205, 224, 160),
            IM_COL32(205, 213, 223, 230),
        };
        draw_scope_label(
            draw,
            tl,
            primary_is_frame ? "FRAME" : "ARTWORK",
            primary_label_style);
        draw_scope_label(
            draw,
            secondary_tl,
            primary_is_frame ? "ARTWORK" : "FRAME",
            secondary_label_style);
    }
}

void GizmoOverlay::drawGizmoOverlay() {
    m_gizmoInteraction = TransformOverlayGizmoInteraction{};
    if (m_mode == ENGINE_TRANSFORM_OVERLAY_MODE_RECT || !m_gizmoGeometry.visible) {
        m_gizmoWasUsing = false;
        return;
    }

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (!draw) {
        m_gizmoWasUsing = false;
        return;
    }
    drawBoundsGuideOverlay();

    ImGuizmo::SetDrawlist(draw);
    ImGuizmo::SetRect(
        0.0f,
        0.0f,
        static_cast<float>(m_viewportWidth),
        static_cast<float>(m_viewportHeight));
    ImGuizmo::SetOrthographic(true);

    const ImGuizmo::OPERATION operation = operation_for_mode(m_mode);
    const ImGuizmo::MODE mode =
        m_gizmoGeometry.local_space ? ImGuizmo::LOCAL : ImGuizmo::WORLD;

    std::array<float, 16> working_model = m_gizmoGeometry.model;
    if (m_gizmoGeometry.pivot_visible) {
        const ImVec2 pivot(working_model[12], working_model[13]);
        draw->AddCircleFilled(pivot, 5.0f, IM_COL32(238, 242, 247, 225), 16);
        draw->AddCircleFilled(pivot, 3.2f, IM_COL32(28, 31, 36, 255), 16);
    }
    float snap_values[3] = {0.0f, 0.0f, 0.0f};
    const float* snap_ptr = nullptr;
    if (m_gizmoGeometry.snap_enabled) {
        switch (m_mode) {
            case ENGINE_TRANSFORM_OVERLAY_MODE_TRANSLATE:
                snap_values[0] = m_gizmoGeometry.translate_snap;
                snap_values[1] = m_gizmoGeometry.translate_snap;
                snap_values[2] = m_gizmoGeometry.translate_snap;
                snap_ptr = snap_values;
                break;
            case ENGINE_TRANSFORM_OVERLAY_MODE_ROTATE:
                snap_values[0] = m_gizmoGeometry.rotate_snap_degrees;
                snap_ptr = snap_values;
                break;
            case ENGINE_TRANSFORM_OVERLAY_MODE_SCALE:
                snap_values[0] = m_gizmoGeometry.scale_snap;
                snap_values[1] = m_gizmoGeometry.scale_snap;
                snap_values[2] = m_gizmoGeometry.scale_snap;
                snap_ptr = snap_values;
                break;
            case ENGINE_TRANSFORM_OVERLAY_MODE_RECT:
            default:
                break;
        }
    }

    const bool changed = ImGuizmo::Manipulate(
        m_gizmoGeometry.view.data(),
        m_gizmoGeometry.projection.data(),
        operation,
        mode,
        working_model.data(),
        nullptr,
        snap_ptr);
    const bool using_now = ImGuizmo::IsUsing();

    TransformOverlayGizmoInteraction interaction;
    interaction.valid = changed || using_now || m_gizmoWasUsing;
    interaction.drag_began = !m_gizmoWasUsing && using_now;
    interaction.drag_ended = m_gizmoWasUsing && !using_now;
    interaction.dragging = using_now;
    interaction.model = working_model;
    m_gizmoWasUsing = using_now;
    m_gizmoInteraction = interaction;
}

} // namespace AnimationAPP
