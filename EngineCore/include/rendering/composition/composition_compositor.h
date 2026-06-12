#pragma once

#include "common/blend_mode.h"
#include "rendering/composition/layer_composite_pass.h"
#include "gpu/framebuffer.h"

#include <cstddef>
#include <vector>

namespace AnimationAPP {

class CompositionCompositor {
public:
    struct Session {
        glm::vec4 background = glm::vec4(0.0f);
        glm::mat3 target_to_composition = glm::mat3(1.0f);
        Framebuffer* current_target = nullptr;
        Framebuffer* next_target = nullptr;
        bool has_composited_content = false;
    };

    explicit CompositionCompositor(LayerCompositePass* layer_composite_pass);

    bool initialize();
    void shutdown();

    bool ensureOutputSize(int width, int height);
    Framebuffer* outputTarget();
    void reserveDepth(std::size_t depth_count);

    bool begin(
        Framebuffer& output_target,
        const glm::vec4& background,
        std::size_t render_depth,
        const glm::mat3& target_to_composition,
        Session* out_session);
    bool compositeTexture(
        const LayerRenderTransform& state,
        GLuint texture_id,
        BlendMode blend_mode,
        LayerCompositeTintMode tint_mode,
        const glm::vec4& tint,
        Session* session);
    void finalize(
        bool preserve_output_target,
        Framebuffer& output_target,
        Session* session,
        const Framebuffer** out_final_output);

    void setCurrentOutput(const Framebuffer* output);
    const Framebuffer* currentOutput() const;

private:
    LayerCompositePass* m_layer_composite_pass = nullptr;
    Framebuffer m_output_target;
    std::vector<Framebuffer> m_scratch_by_depth;
    const Framebuffer* m_current_output = nullptr;
};

} // namespace AnimationAPP
