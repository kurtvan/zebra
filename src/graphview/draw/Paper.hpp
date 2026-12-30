#pragma once

// What a frame is drawn on: a picture of its own, never the window.

#include "graphview/draw/Owned.hpp"

namespace gv::graphview {

class Paper
{
public:
    enum class Kind
    {
        Plain, //!< Ground until drawn on, and never see-through.
        Small  //!< For big pixels: clear until drawn on, and it notes which surface each pixel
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

    /// Its colours, the bottom row first. It stays the same texture when the size changes.
    auto Colours() const -> GLuint
    {
        return m_colours;
    }

private:
    void Resize(int width, int height);
    Kind m_kind{Kind::Plain};
    OwnedFramebuffer m_frame;
    OwnedTexture m_colours;
    OwnedRenderbuffer m_depth;
    OwnedTexture m_surfaces;  //!< Small only.
    OwnedFramebuffer m_inked; //!< Small only: a frame of the colours alone.
    int m_width{0}, m_height{0};
};

} // namespace gv::graphview
