#include "rendering/gl/framebuffer.h"
#include "rendering/renderer.h"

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
{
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
    }
    return *this;
}

bool Framebuffer::create(const std::string& debugName, int width, int height, bool withDepth,
    GLint internalFormat, GLenum format,
    GLenum dataType, GLint filter, GLint wrap)
{
    if (width <= 0 || height <= 0) {
        SDL_Log("Framebuffer::create - Invalid dimensions: %dx%d", width, height);
        return false;
    }

	setName(debugName);

    destroy(); // Clean up existing resources

    m_width = width;
    m_height = height;
    m_hasDepth = withDepth;
    
    // Store format for recreation
    m_internalFormat = internalFormat;
    m_format = format;
    m_type = dataType;
    m_filter = filter;
    m_wrap = wrap;

    // 1. Create color texture with explicit Data Type
    // explicit dataType allows for GL_FLOAT or GL_HALF_FLOAT
    if (!m_colorTexture.create(debugName + "_fbotex", width, height, nullptr, internalFormat, format, dataType)) {
        SDL_Log("Framebuffer::create - Failed to create color texture");
        return false;
    }

    // 2. Set texture parameters (Filtering & Wrapping)
    // Now controllable via arguments rather than hardcoded
    m_colorTexture.setParameters(filter, filter, wrap, wrap);

    // Create framebuffer object
    glGenFramebuffers(1, &m_fboID);
    if (m_fboID == 0) {
        SDL_Log("Framebuffer::create - Failed to generate framebuffer");
        m_colorTexture.destroy();
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, m_fboID);

    // Attach color texture
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
        GL_TEXTURE_2D, m_colorTexture.getID(), 0);

    // Create depth renderbuffer if requested
    if (m_hasDepth) {
        glGenRenderbuffers(1, &m_depthRBO);
        glBindRenderbuffer(GL_RENDERBUFFER, m_depthRBO);

        // Note: You generally don't need float depth unless you are doing specific 
        // depth precision work, so GL_DEPTH24_STENCIL8 remains a safe default.
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);

        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
            GL_RENDERBUFFER, m_depthRBO);
    }

    // Check framebuffer status
    if (!checkStatus()) {
        SDL_Log("Framebuffer::create - Framebuffer incomplete");
        destroy();
        return false;
    }

    // Restore default framebuffer
    bindDefault();

    checkGLError("Framebuffer::create");

    m_created = true;

    // Auto-register with GLResourceManager if managed by shared_ptr
    if (auto self = weak_from_this().lock()) {
        GLResourceManager::instance().registerResource(self);
    }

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
    if (!m_created) {
        return false;
    }

    int width = m_width;
    int height = m_height;
    bool hasDepth = m_hasDepth;

    return create(m_name, width, height, hasDepth, m_internalFormat, m_format, m_type, m_filter, m_wrap);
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
        SDL_Log("Framebuffer status error: %s", statusStr);
        return false;
    }

    return true;
}

} // namespace AnimationAPP
