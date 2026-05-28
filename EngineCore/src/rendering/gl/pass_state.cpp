#include "rendering/gl/pass_state.h"

namespace AnimationAPP::gl_pass {

namespace {

struct GlStateCache {
    bool initialized = false;
    bool blend_known = false;
    bool scissor_known = false;
    bool depth_test_known = false;
    bool cull_face_known = false;
    bool framebuffer_srgb_known = false;
    bool blend_enabled = false;
    bool scissor_enabled = false;
    bool depth_test_enabled = false;
    bool cull_face_enabled = false;
    bool framebuffer_srgb_enabled = false;
    bool color_mask_known = false;
    GLboolean color_mask_r = GL_TRUE;
    GLboolean color_mask_g = GL_TRUE;
    GLboolean color_mask_b = GL_TRUE;
    GLboolean color_mask_a = GL_TRUE;
    GLenum blend_src_rgb = GL_ONE;
    GLenum blend_dst_rgb = GL_ZERO;
    GLenum blend_src_alpha = GL_ONE;
    GLenum blend_dst_alpha = GL_ZERO;
    GLenum blend_eq_rgb = GL_FUNC_ADD;
    GLenum blend_eq_alpha = GL_FUNC_ADD;
    bool blend_func_known = false;
    bool blend_equation_known = false;
    bool scissor_rect_known = false;
    GLint scissor_x = 0;
    GLint scissor_y = 0;
    GLsizei scissor_w = 0;
    GLsizei scissor_h = 0;
};

GlStateCache g_cache;

void ensure_initialized() {
    if (g_cache.initialized) {
        return;
    }
    g_cache.initialized = true;
}

void set_capability(GLenum cap, bool enabled, bool* cache_value) {
    ensure_initialized();
    bool* known = nullptr;
    switch (cap) {
    case GL_BLEND:
        known = &g_cache.blend_known;
        break;
    case GL_SCISSOR_TEST:
        known = &g_cache.scissor_known;
        break;
    case GL_DEPTH_TEST:
        known = &g_cache.depth_test_known;
        break;
    case GL_CULL_FACE:
        known = &g_cache.cull_face_known;
        break;
    case GL_FRAMEBUFFER_SRGB:
        known = &g_cache.framebuffer_srgb_known;
        break;
    default:
        break;
    }
    if (known && *known && cache_value && *cache_value == enabled) {
        return;
    }
    if (enabled) {
        glEnable(cap);
    } else {
        glDisable(cap);
    }
    if (known) {
        *known = true;
    }
    if (cache_value) {
        *cache_value = enabled;
    }
}

void set_color_mask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) {
    ensure_initialized();
    if (g_cache.color_mask_known &&
        g_cache.color_mask_r == r &&
        g_cache.color_mask_g == g &&
        g_cache.color_mask_b == b &&
        g_cache.color_mask_a == a) {
        return;
    }
    glColorMask(r, g, b, a);
    g_cache.color_mask_known = true;
    g_cache.color_mask_r = r;
    g_cache.color_mask_g = g;
    g_cache.color_mask_b = b;
    g_cache.color_mask_a = a;
}

void set_blend_func_separate(
    GLenum src_rgb,
    GLenum dst_rgb,
    GLenum src_alpha,
    GLenum dst_alpha) {
    ensure_initialized();
    if (g_cache.blend_func_known &&
        g_cache.blend_src_rgb == src_rgb &&
        g_cache.blend_dst_rgb == dst_rgb &&
        g_cache.blend_src_alpha == src_alpha &&
        g_cache.blend_dst_alpha == dst_alpha) {
        return;
    }
    glBlendFuncSeparate(src_rgb, dst_rgb, src_alpha, dst_alpha);
    g_cache.blend_func_known = true;
    g_cache.blend_src_rgb = src_rgb;
    g_cache.blend_dst_rgb = dst_rgb;
    g_cache.blend_src_alpha = src_alpha;
    g_cache.blend_dst_alpha = dst_alpha;
}

void set_blend_func(GLenum src, GLenum dst) {
    ensure_initialized();
    if (g_cache.blend_func_known &&
        g_cache.blend_src_rgb == src &&
        g_cache.blend_dst_rgb == dst &&
        g_cache.blend_src_alpha == src &&
        g_cache.blend_dst_alpha == dst) {
        return;
    }
    glBlendFunc(src, dst);
    g_cache.blend_func_known = true;
    g_cache.blend_src_rgb = src;
    g_cache.blend_dst_rgb = dst;
    g_cache.blend_src_alpha = src;
    g_cache.blend_dst_alpha = dst;
}

void set_blend_equation_separate(GLenum rgb, GLenum alpha) {
    ensure_initialized();
    if (g_cache.blend_equation_known &&
        g_cache.blend_eq_rgb == rgb &&
        g_cache.blend_eq_alpha == alpha) {
        return;
    }
    glBlendEquationSeparate(rgb, alpha);
    g_cache.blend_equation_known = true;
    g_cache.blend_eq_rgb = rgb;
    g_cache.blend_eq_alpha = alpha;
}

void set_blend_equation(GLenum mode) {
    ensure_initialized();
    if (g_cache.blend_equation_known &&
        g_cache.blend_eq_rgb == mode &&
        g_cache.blend_eq_alpha == mode) {
        return;
    }
    glBlendEquation(mode);
    g_cache.blend_equation_known = true;
    g_cache.blend_eq_rgb = mode;
    g_cache.blend_eq_alpha = mode;
}

} // namespace

void setOverwriteState(bool framebuffer_srgb) {
    set_capability(GL_BLEND, false, &g_cache.blend_enabled);
    set_capability(GL_SCISSOR_TEST, false, &g_cache.scissor_enabled);
    set_capability(GL_DEPTH_TEST, false, &g_cache.depth_test_enabled);
    set_capability(GL_CULL_FACE, false, &g_cache.cull_face_enabled);
    set_capability(
        GL_FRAMEBUFFER_SRGB,
        framebuffer_srgb,
        &g_cache.framebuffer_srgb_enabled);
    set_color_mask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    g_cache.scissor_rect_known = false;
}

void setAlphaOverBlendState() {
    set_capability(GL_BLEND, true, &g_cache.blend_enabled);
    set_blend_func_separate(
        GL_SRC_ALPHA,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA);
    set_blend_equation_separate(GL_FUNC_ADD, GL_FUNC_ADD);
}

void setPremultipliedAlphaOverBlendState() {
    set_capability(GL_BLEND, true, &g_cache.blend_enabled);
    set_blend_func_separate(
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA);
    set_blend_equation_separate(GL_FUNC_ADD, GL_FUNC_ADD);
}

void setAdditiveBlendState() {
    set_capability(GL_BLEND, true, &g_cache.blend_enabled);
    set_blend_func(GL_ONE, GL_ONE);
    set_blend_equation(GL_FUNC_ADD);
}

void setMaxBlendState() {
    set_capability(GL_BLEND, true, &g_cache.blend_enabled);
    set_blend_func(GL_ONE, GL_ONE);
    set_blend_equation(GL_MAX);
}

void bindTexture2D(GLuint unit, GLuint texture_id) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture_id);
}

void bindTextureArray(GLuint unit, GLuint texture_id) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_id);
}

void enableTopLeftScissor(
    int target_height,
    int x,
    int y,
    int width,
    int height) {
    ensure_initialized();
    set_capability(GL_SCISSOR_TEST, true, &g_cache.scissor_enabled);
    const GLint scissor_y = target_height - y - height;
    if (!g_cache.scissor_rect_known ||
        g_cache.scissor_x != x ||
        g_cache.scissor_y != scissor_y ||
        g_cache.scissor_w != width ||
        g_cache.scissor_h != height) {
        glScissor(x, scissor_y, width, height);
        g_cache.scissor_rect_known = true;
        g_cache.scissor_x = x;
        g_cache.scissor_y = scissor_y;
        g_cache.scissor_w = width;
        g_cache.scissor_h = height;
    }
}

void disableScissor() {
    set_capability(GL_SCISSOR_TEST, false, &g_cache.scissor_enabled);
}

} // namespace AnimationAPP::gl_pass
