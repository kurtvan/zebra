#pragma once

// What a frame is drawn on before it reaches the window: smooth edges, and it can be saved with no window.

#include <OpenGL/gl3.h>

#include <string>

namespace gv::prototype {

class Paper
{
public:
    Paper();

    /// Gets ready to draw a frame this big, and wipes it.
    void Begin(int width, int height);
    /// Smooths the finished frame's edges. Call before copying or saving it.
    void Finish();
    void CopyToWindow();
    auto SavePng(const std::string& path) -> bool;
    auto Target() const -> GLuint
    {
        return m_smooth;
    }

private:
    void Resize(int width, int height);

    GLuint m_smooth{0}, m_smoothColour{0}, m_smoothDepth{0};
    GLuint m_flat{0}, m_flatColour{0};
    int m_width{0}, m_height{0};
};

} // namespace gv::prototype
