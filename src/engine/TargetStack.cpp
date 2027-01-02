// Render targets borrowed for a moment and given back in stack order (see TargetStack.hpp).

#include "engine/TargetStack.hpp"

#include "common/metrics/GlObjects.hpp"

namespace gv::engine {

void SizeTexture(GLuint texture, int width, int height, TexelFormat format)
{
    const bool isBytes = format == TexelFormat::Bytes;
    const GLint storage = isBytes ? GL_RGBA8 : GL_RGBA16F;
    const GLenum type = isBytes ? GL_UNSIGNED_BYTE : GL_HALF_FLOAT;

    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, storage, width, height, 0, GL_RGBA, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void SizeTarget(const RenderTarget& target, int width, int height, TexelFormat format)
{
    SizeTexture(target.texture, width, height, format);

    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.texture, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

TargetStack::~TargetStack()
{
    for (auto& sized : m_targets)
    {
        gl::DeleteFramebuffers(1, &sized.target.fbo);
        gl::DeleteTextures(1, &sized.target.texture);
    }
}

auto TargetStack::Take(int width, int height) -> RenderTarget
{
    if (m_taken == m_targets.size())
    {
        SizedTarget made;
        gl::GenTextures(1, &made.target.texture);
        gl::GenFramebuffers(1, &made.target.fbo);
        m_targets.push_back(made);
    }

    SizedTarget& sized = m_targets[m_taken++];
    const bool sizeChanged = sized.width != width || sized.height != height;

    if (sizeChanged)
    {
        SizeTarget(sized.target, width, height, m_format);
        sized.width = width;
        sized.height = height;
    }

    return sized.target;
}

} // namespace gv::engine
