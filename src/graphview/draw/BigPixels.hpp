#pragma once

// What makes the big pixels: ink outlines for the small drawing of the shapes, and enlarging it
// over the picture behind. Shapes note which surface each pixel shows; where two different ones
// meet, a pixel is inked. That makes every line exactly one pixel wide, with square corners.

#include "graphview/draw/Paper.hpp"
#include "graphview/draw/Program.hpp"

namespace gv::graphview {

class BigPixels
{
public:
    BigPixels();

    /// Inks the edges of everything drawn on `small` so far.
    void DrawOutlines(const Paper& small) const;
    /// Lays `small` over the paper being drawn on, each of its pixels `times` as big, with its
    /// depths. What it left clear stays as it was.
    void Enlarge(const Paper& small, int times) const;

private:
    Program m_outlines, m_enlarge;
    GLuint m_empty{0};
};

} // namespace gv::graphview
