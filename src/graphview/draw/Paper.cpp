// The frame. See Paper.hpp.

#include "graphview/draw/Paper.hpp"

#include "graphview/draw/Program.hpp"

#include <array>
#include <bit>

namespace gv::graphview {

namespace {

/// Gives `texture` this size.
void SizeTexture(GLuint texture, GLint kept, GLenum given, GLenum type, int width, int height)
{
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, kept, width, height, 0, given, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

} // namespace

void Paper::Resize(int width, int height)
{
    if (width == m_width && height == m_height)
        return;

    m_width = width;
    m_height = height;
    SizeTexture(m_colours, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, m_depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);

    glBindFramebuffer(GL_FRAMEBUFFER, m_frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_colours, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
                              m_depth);
    if (m_kind != Kind::Small)
        return;

    SizeTexture(m_surfaces, GL_RG32UI, GL_RG_INTEGER, GL_UNSIGNED_INT, width, height);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, m_surfaces, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_inked);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_colours, 0);
}

void Paper::Begin(int width, int height)
{
    Resize(width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, m_frame);
    glViewport(0, 0, width, height);
    if (m_kind == Kind::Small)
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    else
        glClearColor(kPaper.x, kPaper.y, kPaper.z, 1.0f);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    if (m_kind != Kind::Small)
        return;

    const std::array<GLuint, 4> nothingFarAway{0, std::bit_cast<GLuint>(1.0f), 0, 0};
    NoteSurfaces(true);
    glClearBufferuiv(GL_COLOR, 1, nothingFarAway.data());
    NoteSurfaces(false);
}

void Paper::NoteSurfaces(bool notes) const
{
    if (m_kind != Kind::Small)
        return;

    constexpr std::array<GLenum, 2> kBoth{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glDrawBuffers(notes ? 2 : 1, kBoth.data());
}

void Paper::BeginInking() const
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_inked);
    glViewport(0, 0, m_width, m_height);
}

void Paper::ReadIn(int colours, int surfaces) const
{
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(surfaces));
    glBindTexture(GL_TEXTURE_2D, m_surfaces);
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(colours));
    glBindTexture(GL_TEXTURE_2D, m_colours);
}

} // namespace gv::graphview
