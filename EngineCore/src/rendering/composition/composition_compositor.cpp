#include "rendering/composition/composition_compositor.h"


#include "gpu/gl_helpers.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

namespace AnimationAPP {

namespace {

Framebuffer* ensure_composite_scratch(
    std::vector<Framebuffer>& scratch_by_depth,
    std::size_t render_depth,
    int width,
    int height) {
    if (render_depth >= scratch_by_depth.size()) {
        scratch_by_depth.resize(render_depth + 1u);
    }
    Framebuffer& scratch = scratch_by_depth[render_depth];
    if (!ensure_framebuffer_target(
            scratch,
            "CompositionStraightScratch",
            make_linear_canvas_desc(width, height))) {
        return nullptr;
    }
    return &scratch;
}

} // namespace

CompositionCompositor::CompositionCompositor(
    LayerCompositePass* layer_composite_pass)
    : m_layer_composite_pass(layer_composite_pass) {}

bool CompositionCompositor::initialize() {
    if (!m_layer_composite_pass) {
        return false;
    }
    m_current_output = nullptr;
    return true;
}

void CompositionCompositor::shutdown() {
    m_output_target.destroy();
    for (Framebuffer& scratch : m_scratch_by_depth) {
        scratch.destroy();
    }
    m_scratch_by_depth.clear();
    m_current_output = nullptr;
}

bool CompositionCompositor::ensureOutputSize(int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    return ensure_framebuffer_target(
        m_output_target,
        "CompositionOutput",
        make_composition_output_desc(width, height));
}

Framebuffer* CompositionCompositor::outputTarget() {
    if (!m_output_target.isValid()) {
        return nullptr;
    }
    return &m_output_target;
}

void CompositionCompositor::reserveDepth(std::size_t depth_count) {
    m_scratch_by_depth.reserve(depth_count);
}

bool CompositionCompositor::begin(
    Framebuffer& output_target,
    const glm::vec4& background,
    std::size_t render_depth,
    const glm::mat3& target_to_composition,
    Session* out_session) {
    if (!m_layer_composite_pass || !out_session || !output_target.isValid()) {
        return false;
    }

    Framebuffer* scratch = ensure_composite_scratch(
        m_scratch_by_depth,
        render_depth,
        output_target.getWidth(),
        output_target.getHeight());
    if (!scratch) {
        return false;
    }

    m_layer_composite_pass->beginCompositionTarget(output_target, background);
    out_session->background = background;
    out_session->target_to_composition = target_to_composition;
    out_session->current_target = &output_target;
    out_session->next_target = scratch;
    out_session->has_composited_content = false;
    return true;
}

bool CompositionCompositor::compositeTexture(
    const LayerRenderTransform& state,
    GLuint texture_id,
    BlendMode blend_mode,
    LayerCompositeTintMode tint_mode,
    const glm::vec4& tint,
    Session* session) {
    if (!m_layer_composite_pass ||
        !session ||
        texture_id == 0u ||
        !session->current_target ||
        !session->next_target) {
        return false;
    }

    LayerCompositeRequest request = session->has_composited_content
        ? LayerCompositeRequest::overFramebuffer(
              state,
              blend_mode,
              texture_id,
              *session->current_target,
              *session->next_target,
              tint,
              tint_mode,
              session->target_to_composition)
        : LayerCompositeRequest::overColor(
              state,
              blend_mode,
              texture_id,
              session->background,
              *session->current_target,
              tint,
              tint_mode,
              session->target_to_composition);
    if (!m_layer_composite_pass->composite(request)) {
        return false;
    }

    if (session->has_composited_content) {
        std::swap(session->current_target, session->next_target);
    } else {
        session->has_composited_content = true;
    }
    return true;
}

void CompositionCompositor::finalize(
    bool preserve_output_target,
    Framebuffer& output_target,
    Session* session,
    const Framebuffer** out_final_output) {
    const Framebuffer* final_output =
        session ? session->current_target : nullptr;
    if (!final_output) {
        m_current_output = nullptr;
        if (out_final_output) {
            *out_final_output = nullptr;
        }
        return;
    }

    if (preserve_output_target && final_output != &output_target) {
        GlHelpers::blitFramebufferColor(
            *final_output,
            0, 0,
            final_output->getWidth(), final_output->getHeight(),
            output_target,
            0, 0,
            output_target.getWidth(), output_target.getHeight(),
            GL_NEAREST);
        if (session) {
            session->current_target = &output_target;
        }
        final_output = &output_target;
    }

    m_current_output = final_output;
    if (out_final_output) {
        *out_final_output = final_output;
    }
}

void CompositionCompositor::setCurrentOutput(const Framebuffer* output) {
    m_current_output = output;
}

const Framebuffer* CompositionCompositor::currentOutput() const {
    if (!m_current_output || !m_current_output->isValid()) {
        return nullptr;
    }
    return m_current_output;
}

} // namespace AnimationAPP
