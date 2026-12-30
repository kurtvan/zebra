// Shows and saves frames. See FramePicture.hpp.

#include "FramePicture.hpp"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stb_image_write.h>
#pragma clang diagnostic pop

namespace gv::prototype {

FramePicture::FramePicture()
{
    glGenFramebuffers(1, &m_frame);
}

void FramePicture::Open(GLuint picture, int width, int height)
{
    m_width = width;
    m_height = height;
    glBindFramebuffer(GL_FRAMEBUFFER, m_frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, picture, 0);
    glViewport(0, 0, width, height);
}

void FramePicture::CopyToWindow() const
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_frame);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
}

auto FramePicture::Pixels() const -> std::vector<unsigned char>
{
    std::vector<unsigned char> pixels(static_cast<std::size_t>(m_width) *
                                      static_cast<std::size_t>(m_height) * 3);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_frame);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, m_width, m_height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    return pixels;
}

auto FramePicture::SavePng(const std::string& path) const -> bool
{
    const std::vector<unsigned char> pixels = Pixels();
    stbi_flip_vertically_on_write(1);
    return stbi_write_png(path.c_str(), m_width, m_height, 3, pixels.data(), m_width * 3) != 0;
}

} // namespace gv::prototype
