#pragma once

// What makes the big pixels: ink outlines for the small drawing of the shapes, and enlarging it
// over the picture behind. Shapes note which surface each pixel shows; where two different ones
// meet, a pixel is inked. That makes every line exactly one pixel wide, with square corners.

#include "graphview/Backdrop.hpp"
#include "graphview/draw/Owned.hpp"
#include "graphview/draw/Paper.hpp"
#include "graphview/draw/Program.hpp"

namespace gv::graphview {

class BigPixels
{
public:
    BigPixels();

    /// As Program's.
    auto Problem() const -> std::string
    {
        return FirstProblem({m_outlines.Problem(), m_behind.Problem(), m_enlarge.Problem()});
    }

    /// Inks the edges of everything drawn on `small` so far. If it won't lie on white, wires have
    /// an edge too, and dark blocks a light one.
    void DrawOutlines(const Paper& small, bool isOnWhite) const;
    /// Fills the paper being drawn on, of this size, with what's behind.
    void LayBehind(const Backdrop& behind, int width, int height) const;
    /// Lays `small` over the paper being drawn on, each of its pixels `times` as big, with its
    /// depths. What it left clear stays as it was.
    void Enlarge(const Paper& small, int times) const;

private:
    Program m_outlines, m_behind, m_enlarge;
    OwnedVertexArray m_empty;
};

} // namespace gv::graphview
