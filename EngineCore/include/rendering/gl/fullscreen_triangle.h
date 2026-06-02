#pragma once

#include "core/gl_includes.h"

namespace AnimationAPP {

class FullscreenTriangle {
public:
    FullscreenTriangle() = default;
    ~FullscreenTriangle();

    FullscreenTriangle(const FullscreenTriangle&) = delete;
    FullscreenTriangle& operator=(const FullscreenTriangle&) = delete;
    FullscreenTriangle(FullscreenTriangle&& other) noexcept;
    FullscreenTriangle& operator=(FullscreenTriangle&& other) noexcept;

    bool initialize();
    bool recreate();
    void shutdown();
    void draw() const;
    bool isValid() const { return m_vao != 0; }
    GLuint id() const { return m_vao; }

private:
    GLuint m_vao = 0;
};

} // namespace AnimationAPP
