#pragma once

// The shape of a pin in the 3D graph, by what its wire carries: the 2D graph's shapes
// (app/WireLook.hpp) in big pixels. Pure.

#include "graphview/Graph.hpp"

#include <array>
#include <cstddef>

namespace gv::graphview {

/// Some rows of a pin that are alike, in big pixels from its left and from its foot.
struct PinStrip {
    int left{0}, bottom{0}, right{0}, top{0};

    auto operator==(const PinStrip&) const -> bool = default;
};

/// So many pixels across, a pin has a shape. Smaller ones are square.
inline constexpr int kFewestForShape = 5;
/// The finest a shape gets. A bigger pin is the same with bigger pixels.
inline constexpr int kFinestShape = 15;

/// The strips of one pin. They're made for each one in every frame, so nothing's allocated.
class PinStrips
{
public:
    void Add(const PinStrip& strip)
    {
        m_strips.at(m_count++) = strip;
    }
    /// The last one added. Null: there's none yet.
    auto Last() -> PinStrip*
    {
        return m_count > 0 ? &m_strips.at(m_count - 1) : nullptr;
    }
    auto begin() const -> const PinStrip*
    {
        return m_strips.data();
    }
    auto end() const -> const PinStrip*
    {
        return m_strips.data() + m_count;
    }

private:
    std::array<PinStrip, kFinestShape> m_strips{};
    std::size_t m_count{0};
};

/// A pin `across` pixels wide and tall, an odd number up to kFinestShape, from its foot up. A
/// picture's is a dot, a number's a diamond, audio's a square, a 3D object's a triangle that points
/// the way the wire flows, and a field's a hexagon. The middle row is always the whole width: wires
/// end there.
auto StripsOf(Carries carries, int across) -> PinStrips;

} // namespace gv::graphview
