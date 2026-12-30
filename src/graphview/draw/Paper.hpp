#pragma once

// What a frame is drawn on before it reaches the window, so it can be saved with no window.

#include "graphview/draw/Owned.hpp"

#include <string>
#include <vector>

namespace gv::graphview {

class Paper
{
public:
    enum class Kind
    {
        Plain,
        Small //!< For big pixels: clear until drawn on, and it notes which surface each pixel
              //!< shows.
    };

    explicit Paper(Kind kind)
        : m_kind(kind)
    {
    }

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
    void CopyToWindow();
    /// Red, green and blue, row by row from the bottom.
    auto Pixels() const -> std::vector<unsigned char>;
    auto SavePng(const std::string& path) -> bool;

private:
    void Resize(int width, int height);
    void ResizeSmall();

    Kind m_kind{Kind::Plain};
    OwnedFramebuffer m_frame;
    OwnedRenderbuffer m_colour, m_depth;
    OwnedTexture m_colours, m_surfaces; //!< Small: textures, so shaders can read them.
    OwnedFramebuffer m_inked;           //!< Small: a frame of the colours alone.
    int m_width{0}, m_height{0};
};

} // namespace gv::graphview
