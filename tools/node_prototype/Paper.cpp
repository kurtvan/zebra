// A frame with four samples a pixel, and a plain copy of it. See Paper.hpp.

#include "Paper.hpp"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stb_image_write.h>
#pragma clang diagnostic pop

#include <vector>

namespace gv::prototype {

namespace {
constexpr int kSamples = 4;
}

Paper::Paper()
{
    glGenFramebuffers(1, &m_smooth);
    glGenRenderbuffers(1, &m_smoothColour);
    glGenRenderbuffers(1, &m_smoothDepth);
    glGenFramebuffers(1, &m_flat);
    glGenRenderbuffers(1, &m_flatColour);
}

void Paper::Resize(int width, int height)
{
    if (width == m_width && height == m_height)
        return;

    m_width = width;
    m_height = height;
    glBindRenderbuffer(GL_RENDERBUFFER, m_smoothColour);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, kSamples, GL_RGBA8, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, m_smoothDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, kSamples, GL_DEPTH24_STENCIL8, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, m_flatColour);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);

    glBindFramebuffer(GL_FRAMEBUFFER, m_smooth);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                              m_smoothColour);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
                              m_smoothDepth);
    glBindFramebuffer(GL_FRAMEBUFFER, m_flat);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_flatColour);
}

void Paper::Begin(int width, int height)
{
    Resize(width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, m_smooth);
    glViewport(0, 0, width, height);
    glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
}

void Paper::Settle()
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_smooth);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_flat);
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
}

void Paper::CopyToWindow()
{
    Settle();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_flat);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
}

auto Paper::SavePng(const std::string& path) -> bool
{
    Settle();
    std::vector<unsigned char> pixels(static_cast<std::size_t>(m_width) *
                                      static_cast<std::size_t>(m_height) * 3);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_flat);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, m_width, m_height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    stbi_flip_vertically_on_write(1);
    return stbi_write_png(path.c_str(), m_width, m_height, 3, pixels.data(), m_width * 3) != 0;
}

} // namespace gv::prototype
