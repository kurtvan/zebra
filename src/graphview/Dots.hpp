#pragma once

// A display's dots: each is a big pixel, black or white and never between, and stays in line with
// the ones round it. Pure.

#include "graphview/Face.hpp"
#include "graphview/Sketch.hpp"
#include "graphview/View.hpp"

#include <cstdint>
#include <vector>

namespace gv::graphview {

/// Where a display's dots are on a face.
struct DotsPlace {
    Rect face{};          //!< Moved a little, so each dot is exactly one of the big pixels.
    int wide{0}, tall{0}; //!< As it's seen now: narrower while its node is turned.
    Canvas canvas{};      //!< What to draw it on, as it is straight on.
};

/// A paper's size in big pixels.
struct BigPixelsAcross {
    float wide{1.0f}, tall{1.0f};
};

/// For a screen on a face `height` above its node's middle.
auto PlaceDots(const Rect& screen,
               float height,
               const Mat4& body,
               const View& view,
               BigPixelsAcross paper) -> DotsPlace;

/// The dots themselves.
class Dots
{
public:
    /// None yet.
    Dots() = default;
    explicit Dots(const DotsPlace& place);

    /// Starts another display, all white, in the memory of the last one.
    void Start(const DotsPlace& place);

    void Paint(const Mark& mark);

    auto Wide() const -> int
    {
        return m_wide;
    }
    auto Tall() const -> int
    {
        return m_tall;
    }
    /// From the bottom left. Outside there's nothing.
    auto IsBlack(int x, int y) const -> bool;
    /// Row by row from the bottom: 255 for a black dot, 0 for a white one.
    auto Bytes() const -> const std::vector<std::uint8_t>&
    {
        return m_dots;
    }

private:
    void PaintLine(const Mark& line);
    void PaintDisc(const Mark& disc);
    void PaintBox(const Mark& box);
    void PaintTriangle(const Mark& triangle);
    auto Squeezed(Spot spot) const -> Spot;
    void Put(int x, int y, float ink);

    int m_wide{0}, m_tall{0};
    float m_squeezeX{1.0f}, m_squeezeY{1.0f}; //!< From what it was drawn on to how it's seen.
    std::vector<std::uint8_t> m_dots{};
};

} // namespace gv::graphview
