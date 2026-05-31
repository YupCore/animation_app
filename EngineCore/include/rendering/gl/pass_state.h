#pragma once

#include "core/gl_includes.h"

namespace AnimationAPP::gl_pass {

inline constexpr GLuint kSourceTextureUnit = 0u;
inline constexpr GLuint kBrushTextureUnit = 0u;
inline constexpr GLuint kScratchTextureUnit = 1u;
inline constexpr GLuint kNoiseTextureUnit = 2u;
inline constexpr GLuint kMaskTextureUnit = 2u;
inline constexpr GLuint kMaskTextureArrayUnit = 3u;
inline constexpr GLuint kCanvasStateTextureUnit = 6u;
inline constexpr GLuint kSmudgeStateTextureUnit = 7u;
inline constexpr GLuint kSmudgeStateValidTextureUnit = 8u;

struct GlRect {
    GLint x = 0;
    GLint y = 0;
    GLsizei width = 0;
    GLsizei height = 0;
};

void setOverwriteState(bool framebuffer_srgb);
void setAlphaOverBlendState();
void setPremultipliedAlphaOverBlendState();
void setAdditiveBlendState();
void setMaxBlendState();
void bindTexture2D(GLuint unit, GLuint texture_id);
void bindTextureArray(GLuint unit, GLuint texture_id);
GlRect topLeftRectToGlRect(int target_height, int x, int y, int width, int height);
void enableTopLeftScissor(int target_height, int x, int y, int width, int height);
void disableScissor();

} // namespace AnimationAPP::gl_pass
