#include "rendering/gl/framebuffer.h"
#include "rendering/renderer.h"
#include "rendering/render_debug.h"

#include <utility>

namespace AnimationAPP {

Framebuffer::Framebuffer()
    : m_fboID(0)
    , m_depthRBO(0)
    , m_width(0)
    , m_height(0)
    , m_hasDepth(false)
    , m_created(false)
{
}

Framebuffer::~Framebuffer()
{
    destroy();
}

Framebuffer::Framebuffer(Framebuffer&& other) noexcept
    : m_fboID(std::exchange(other.m_fboID, 0))
    , m_depthRBO(std::exchange(other.m_depthRBO, 0))
    , m_colorTexture(std::move(other.m_colorTexture))
    , m_width(std::exchange(other.m_width, 0))
    , m_height(std::exchange(other.m_height, 0))
    , m_hasDepth(other.m_hasDepth)
    , m_created(std::exchange(other.m_created, false))
    , m_desc(other.m_desc)
    , m_name(std::move(other.m_name))
{
    other.m_desc = FramebufferDesc{};
}

Framebuffer& Framebuffer::operator=(Framebuffer&& other) noexcept
{
    if (this != &other) {
        destroy();

        m_fboID = std::exchange(other.m_fboID, 0);
        m_depthRBO = std::exchange(other.m_depthRBO, 0);
        m_colorTexture = std::move(other.m_colorTexture);
        m_width = std::exchange(other.m_width, 0);
        m_height = std::exchange(other.m_height, 0);
        m_hasDepth = other.m_hasDepth;
        m_created = std::exchange(other.m_created, false);
        m_desc = other.m_desc;
        m_name = std::move(other.m_name);
        other.m_desc = FramebufferDesc{};
    }
    return *this;
}

bool Framebuffer::create(const std::string& debugName, int width, int height, bool withDepth,
    GLint internalFormat, GLenum format,
    GLenum dataType, GLint filter, GLint wrap)
{
    FramebufferDesc desc;
    desc.with_depth = withDepth;
    desc.color.target = GL_TEXTURE_2D;
    desc.color.width = width;
    desc.color.height = height;
    desc.color.internal_format = internalFormat;
    desc.color.format = format;
    desc.color.type = dataType;
    desc.color.min_filter = filter;
    desc.color.mag_filter = filter;
    desc.color.wrap_s = wrap;
    desc.color.wrap_t = wrap;
    return create(debugName, desc);
}

bool Framebuffer::create(const std::string& debugName, const FramebufferDesc& desc)
{
    if (desc.color.width <= 0 || desc.color.height <= 0) {
        ENGINE_LOG(
            "Framebuffer::create - Invalid dimensions: %dx%d",
            desc.color.width,
            desc.color.height);
        return false;
    }

	setName(debugName);

    destroy(); // Clean up existing resources

    m_width = desc.color.width;
    m_height = desc.color.height;
    m_hasDepth = desc.with_depth;
    m_desc = desc;

    // 1. Create color texture with explicit Data Type
    // explicit dataType allows for GL_FLOAT or GL_HALF_FLOAT
    if (!m_colorTexture.create(debugName + "_fbotex", desc.color, nullptr)) {
        ENGINE_LOG("Framebuffer::create - Failed to create color texture");
        return false;
    }

    // 2. Set texture parameters (Filtering & Wrapping)
    // Now controllable via arguments rather than hardcoded
    m_colorTexture.setParameters(
        desc.color.min_filter,
        desc.color.mag_filter,
        desc.color.wrap_s,
        desc.color.wrap_t);

    // Create framebuffer object
    glGenFramebuffers(1, &m_fboID);
    if (m_fboID == 0) {
        ENGINE_LOG("Framebuffer::create - Failed to generate framebuffer");
        m_colorTexture.destroy();
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, m_fboID);
    render_debug_label_gl_object(GL_FRAMEBUFFER, m_fboID, m_name.c_str());

    // Attach color texture
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
        GL_TEXTURE_2D, m_colorTexture.getID(), 0);

    // Create depth renderbuffer if requested
    if (m_hasDepth) {
        glGenRenderbuffers(1, &m_depthRBO);
        if (m_depthRBO == 0) {
            ENGINE_LOG("Framebuffer::create - Failed to generate depth renderbuffer [%s]", m_name.c_str());
            destroy();
            return false;
        }
        glBindRenderbuffer(GL_RENDERBUFFER, m_depthRBO);
        const std::string depth_name = m_name + "_depth";
        render_debug_label_gl_object(GL_RENDERBUFFER, m_depthRBO, depth_name.c_str());

        // Note: You generally don't need float depth unless you are doing specific 
        // depth precision work, so GL_DEPTH24_STENCIL8 remains a safe default.
        glRenderbufferStorage(
            GL_RENDERBUFFER,
            GL_DEPTH24_STENCIL8,
            desc.color.width,
            desc.color.height);

        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
            GL_RENDERBUFFER, m_depthRBO);
    }

    // Check framebuffer status
    if (!checkStatus()) {
        ENGINE_LOG("Framebuffer::create - Framebuffer incomplete");
        destroy();
        return false;
    }

    // Restore default framebuffer
    bindDefault();

    checkGLError("Framebuffer::create");

    m_created = true;

    return true;
}

void Framebuffer::bind(bool setViewport, int bindMode) const
{
    if (m_fboID != 0) {
        glBindFramebuffer(bindMode, m_fboID);
        if (setViewport) {
            glViewport(0, 0, m_width, m_height);
        }
    }
}

void Framebuffer::bindDefault()
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Framebuffer::clear(float r, float g, float b, float a)
{
    if (m_fboID == 0) {
        return;
    }

    bind(false);  // Don't set viewport for clear
    glClearColor(r, g, b, a);
    GLbitfield clearBits = GL_COLOR_BUFFER_BIT;
    if (m_hasDepth) {
        clearBits |= GL_DEPTH_BUFFER_BIT;
    }
    glClear(clearBits);
    
    // Restore default framebuffer to not corrupt caller's GL state
    bindDefault();
}

void Framebuffer::destroy()
{
    if (m_depthRBO != 0) {
        glDeleteRenderbuffers(1, &m_depthRBO);
        m_depthRBO = 0;
    }

    if (m_fboID != 0) {
        glDeleteFramebuffers(1, &m_fboID);
        m_fboID = 0;
    }

    m_colorTexture.destroy();
    m_created = false;
}

bool Framebuffer::recreate()
{
    if (m_desc.color.width <= 0 || m_desc.color.height <= 0) {
        ENGINE_LOG("Framebuffer::recreate - Missing descriptor for %s", m_name.c_str());
        return false;
    }

    const FramebufferDesc desc = m_desc;
    const std::string name = m_name;
    const bool recreated = create(m_name, m_desc);
    if (!recreated) {
        m_desc = desc;
        m_name = name;
        ENGINE_LOG("Framebuffer::recreate - Failed to recreate framebuffer [%s]", m_name.c_str());
    }
    return recreated;
}

bool Framebuffer::checkStatus() const
{
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        const char* statusStr = "Unknown";
        switch (status) {
            case GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT:
                statusStr = "Incomplete attachment";
                break;
            case GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT:
                statusStr = "Missing attachment";
                break;
#ifndef USING_GLES
            case GL_FRAMEBUFFER_INCOMPLETE_DRAW_BUFFER:
                statusStr = "Incomplete draw buffer";
                break;
            case GL_FRAMEBUFFER_INCOMPLETE_READ_BUFFER:
                statusStr = "Incomplete read buffer";
                break;
#endif
            case GL_FRAMEBUFFER_UNSUPPORTED:
                statusStr = "Unsupported format";
                break;
        }
        ENGINE_LOG("Framebuffer status error [%s]: %s", m_name.c_str(), statusStr);
        return false;
    }

    return true;
}

} // namespace AnimationAPP
