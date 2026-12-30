#pragma once

// The marks a display is made of: lines, discs, boxes and triangles, in black and white. Sizes are
// in dots, and Dots.hpp fills them in. Pure.

#include <vector>

namespace gv::graphview {

struct Spot {
    float x{0.0f}, y{0.0f};

    auto operator==(const Spot&) const -> bool = default;
};

struct Mark {
    enum class Kind
    {
        Line,    //!< From `a` to `b`, one dot thick.
        Disc,    //!< Round `a`, as far as `b` each way.
        Box,     //!< From its bottom left `a` to its top right `b`.
        Triangle //!< `a`, `b`, `c`.
    };

    Kind kind{Kind::Line};
    Spot a{}, b{}, c{};
    float ink{1.0f};      //!< How dark: 1 black, 0 white, between them grey.
    float greyHalf{0.0f}; //!< Above 0, a disc goes from black to white over this much of its half
                          //!< width on either side of its middle.
};

/// How big a display is, in dots.
struct Canvas {
    float wide{1.0f}, tall{1.0f};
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
    /// The nearest size that's whole dots, and at least one. Alike things given one come
    /// out alike.
    static auto Whole(float size) -> float;

    void AddLine(Spot from, Spot to);
    /// One dot.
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
    static auto OnDot(Spot spot) -> Spot;

    Canvas m_canvas{};
    std::vector<Mark> m_marks{};
};

} // namespace gv::graphview
