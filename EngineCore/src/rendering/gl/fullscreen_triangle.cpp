#include "rendering/gl/fullscreen_triangle.h"

#include <utility>

namespace AnimationAPP {

FullscreenTriangle::~FullscreenTriangle() {
    shutdown();
}

FullscreenTriangle::FullscreenTriangle(FullscreenTriangle&& other) noexcept
    : m_vao(std::exchange(other.m_vao, 0)) {}

FullscreenTriangle& FullscreenTriangle::operator=(FullscreenTriangle&& other) noexcept {
    if (this != &other) {
        shutdown();
        m_vao = std::exchange(other.m_vao, 0);
    }
    return *this;
}

bool FullscreenTriangle::initialize() {
    if (m_vao != 0) {
        return true;
    }
    glGenVertexArrays(1, &m_vao);
    return m_vao != 0;
}

bool FullscreenTriangle::recreate() {
    shutdown();
    return initialize();
}

void FullscreenTriangle::shutdown() {
    if (m_vao != 0) {
        glDeleteVertexArrays(1, &m_vao);
        m_vao = 0;
    }
}

void FullscreenTriangle::draw() const {
    if (m_vao == 0) {
        return;
    }
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

} // namespace AnimationAPP
