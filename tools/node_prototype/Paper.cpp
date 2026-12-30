// The frame, and a plain copy of it once it's finished. See Paper.hpp.

#include "Paper.hpp"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stb_image_write.h>
#pragma clang diagnostic pop

#include <array>
#include <bit>
#include <vector>

namespace gv::prototype {

Paper::Paper(Kind kind)
    : m_kind(kind)
{
    glGenFramebuffers(1, &m_frame);
    glGenRenderbuffers(1, &m_colour);
    glGenRenderbuffers(1, &m_depth);
    glGenFramebuffers(1, &m_flat);
    glGenRenderbuffers(1, &m_flatColour);
    glGenTextures(1, &m_colours);
    glGenTextures(1, &m_surfaces);
    glGenFramebuffers(1, &m_inked);
}

void Paper::Resize(int width, int height)
{
    if (width == m_width && height == m_height)
        return;

    m_width = width;
    m_height = height;
    const int samples = m_kind == Kind::Smooth ? 4 : 0;
    glBindRenderbuffer(GL_RENDERBUFFER, m_colour);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, m_depth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, m_flatColour);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);

    glBindFramebuffer(GL_FRAMEBUFFER, m_flat);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_flatColour);
    glBindFramebuffer(GL_FRAMEBUFFER, m_frame);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_colour);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
                              m_depth);
    if (m_kind == Kind::Small)
        ResizeSmall();
}

void Paper::ResizeSmall()
{
    const auto resize = [&](GLuint texture, GLint kept, GLenum given, GLenum type) {
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, kept, m_width, m_height, 0, given, type, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    };
    resize(m_colours, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
    resize(m_surfaces, GL_RG32UI, GL_RG_INTEGER, GL_UNSIGNED_INT);

    glBindFramebuffer(GL_FRAMEBUFFER, m_inked);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_colours, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_colours, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, m_surfaces, 0);
}

void Paper::Begin(int width, int height)
{
    Resize(width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, m_frame);
    glViewport(0, 0, width, height);
    const float solid = m_kind == Kind::Small ? 0.0f : 1.0f;
    glClearColor(solid, solid, solid, solid);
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

void Paper::Finish()
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_frame);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_flat);
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
}

void Paper::CopyToWindow()
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_flat);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
}

auto Paper::SavePng(const std::string& path) -> bool
{
    std::vector<unsigned char> pixels(static_cast<std::size_t>(m_width) *
                                      static_cast<std::size_t>(m_height) * 3);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_flat);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, m_width, m_height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    stbi_flip_vertically_on_write(1);
    return stbi_write_png(path.c_str(), m_width, m_height, 3, pixels.data(), m_width * 3) != 0;
}

} // namespace gv::prototype
