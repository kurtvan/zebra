#pragma once

// The marks a display is made of: lines, discs, boxes and triangles, in black and white. A drawing
// makes them once for every style. Dots.hpp puts them on whole pixels, DisplayPainter.hpp draws
// them smoothly. Pure.

#include <vector>

namespace gv::prototype {

struct Spot {
    float x{0.0f}, y{0.0f};

    auto operator==(const Spot&) const -> bool = default;
};

struct Mark {
    enum class Kind
    {
        Line,    //!< From `a` to `b`, `thick` across, with round ends.
        Disc,    //!< Round `a`, as far as `b` each way.
        Box,     //!< From its bottom left `a` to its top right `b`.
        Triangle //!< `a`, `b`, `c`.
    };

    Kind kind{Kind::Line};
    Spot a{}, b{}, c{};
    float thick{1.0f};
    float ink{1.0f};      //!< How dark: 1 black, 0 white, between them grey.
    float greyHalf{0.0f}; //!< Above 0, a disc goes from black to white over this much of its half
                          //!< width on either side of its middle.
};

/// How big a display is. With whole dots its sizes are in dots and a line is 1. Otherwise they're
/// in any unit.
struct Canvas {
    float wide{1.0f}, tall{1.0f};
    float line{1.0f}; //!< How thick one is.
    bool isDots{false};
};

class Sketch
{
public:
    explicit Sketch(const Canvas& canvas);

    auto Wide() const -> float
    {
        return m_canvas.wide;
    }
    auto Tall() const -> float
    {
        return m_canvas.tall;
    }
    auto Line() const -> float
    {
        return m_canvas.line;
    }
    auto IsDots() const -> bool
    {
        return m_canvas.isDots;
    }
    /// The nearest size that's whole dots, and no smaller than a line. Alike things given one come
    /// out alike.
    auto Whole(float size) const -> float;

    void AddLine(Spot from, Spot to, float lines = 1.0f);
    /// A square as wide as a line.
    void AddDot(Spot middle);
    void AddDisc(Spot middle, float radius, float ink = 1.0f);
    /// With an edge of ink, black on the left and white on the right.
    void AddHalfDisc(Spot middle, float radius, float greyHalf);
    void AddBox(Spot bottomLeft, Spot topRight, float ink = 1.0f);
    /// Its edge, inside the box, over paper or a shade.
    void AddFrame(Spot bottomLeft, Spot topRight, float inside = 0.0f);
    void AddTriangle(Spot a, Spot b, Spot c, float ink = 1.0f);

    auto Marks() const -> const std::vector<Mark>&
    {
        return m_marks;
    }

private:
    /// Dots are round about the middle of one.
    auto OnDot(Spot spot) const -> Spot;

    Canvas m_canvas{};
    std::vector<Mark> m_marks{};
};

} // namespace gv::prototype
