#pragma once

// What a frame is drawn on before it reaches the window: smooth edges, and it can be saved with no
// window.

#include <OpenGL/gl3.h>

#include <string>

namespace gv::prototype {

class Paper
{
public:
    enum class Kind
    {
        Smooth, //!< Four samples a pixel.
        Plain,
        Small //!< For big pixels: clear until drawn on, and it notes which surface each pixel
              //!< shows.
    };

    explicit Paper(Kind kind);

    /// Gets ready to draw a frame this big, and wipes it.
    void Begin(int width, int height);
    /// From here on, what's drawn on a Small paper notes its surface too, or doesn't. Only for
    /// shaders that have a second output for it.
    void NoteSurfaces(bool notes) const;
    /// Gets ready to draw over the picture while reading its surfaces.
    void BeginInking() const;
    /// Hands a Small paper's colours and surfaces to shaders, as these two textures. The colours
    /// are the one left bound.
    void ReadIn(int colours, int surfaces) const;
    /// Smooths the finished frame's edges. Call before copying or saving it.
    void Finish();
    void CopyToWindow();
    auto SavePng(const std::string& path) -> bool;

private:
    void Resize(int width, int height);
    void ResizeSmall();

    Kind m_kind{Kind::Plain};
    GLuint m_frame{0}, m_colour{0}, m_depth{0};
    GLuint m_colours{0}, m_surfaces{0}; //!< Small: textures, so shaders can read them.
    GLuint m_inked{0};                  //!< Small: a frame of the colours alone.
    GLuint m_flat{0}, m_flatColour{0};
    int m_width{0}, m_height{0};
};

} // namespace gv::prototype
