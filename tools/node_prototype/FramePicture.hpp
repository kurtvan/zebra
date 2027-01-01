#pragma once

// A frame once its graph is drawn: what the bars over it are drawn on, and what's shown in the
// window or saved.

#include <OpenGL/gl3.h>

#include <string>
#include <vector>

namespace gv::prototype {

class FramePicture
{
public:
    FramePicture();

    /// From here on, it's this picture that's drawn on, shown and saved.
    void Open(GLuint picture, int width, int height);
    void CopyToWindow() const;
    /// Red, green and blue, row by row from the bottom.
    auto Pixels() const -> std::vector<unsigned char>;
    auto SavePng(const std::string& path) const -> bool;

private:
    GLuint m_frame{0};
    int m_width{0}, m_height{0};
};

} // namespace gv::prototype
