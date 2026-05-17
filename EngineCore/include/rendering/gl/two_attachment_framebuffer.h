#pragma once

#include "core/gl_includes.h"
#include "rendering/gl/texture.h"
#include "rendering/gl/texture_desc.h"

#include <string>

namespace AnimationAPP {

class TwoAttachmentFramebuffer {
public:
    TwoAttachmentFramebuffer() = default;
    ~TwoAttachmentFramebuffer();

    TwoAttachmentFramebuffer(const TwoAttachmentFramebuffer&) = delete;
    TwoAttachmentFramebuffer& operator=(const TwoAttachmentFramebuffer&) = delete;
    TwoAttachmentFramebuffer(TwoAttachmentFramebuffer&& other) noexcept;
    TwoAttachmentFramebuffer& operator=(TwoAttachmentFramebuffer&& other) noexcept;

    [[nodiscard]] bool create(
        const std::string& debug_name,
        const TextureDesc& color0_desc,
        const TextureDesc& color1_desc);
    [[nodiscard]] bool recreate();
    void destroy();

    void bind(bool set_viewport = true) const;
    void clear(float r, float g, float b, float a, float mask);

    GLuint getID() const { return m_fbo_id; }
    int getWidth() const { return m_width; }
    int getHeight() const { return m_height; }
    [[nodiscard]] bool isValid() const {
        return m_fbo_id != 0 && m_color0.isValid() && m_color1.isValid();
    }

    Texture2D* getColor0Texture() { return &m_color0; }
    const Texture2D* getColor0Texture() const { return &m_color0; }
    Texture2D* getColor1Texture() { return &m_color1; }
    const Texture2D* getColor1Texture() const { return &m_color1; }

private:
    [[nodiscard]] bool checkStatus() const;

    GLuint m_fbo_id = 0;
    Texture2D m_color0;
    Texture2D m_color1;
    TextureDesc m_color0_desc;
    TextureDesc m_color1_desc;
    int m_width = 0;
    int m_height = 0;
    std::string m_name;
};

} // namespace AnimationAPP
