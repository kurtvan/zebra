#pragma once

// The shape of a pin in the 3D graph, by what its wire carries: the 2D graph's shapes
// (app/WireLook.hpp) in big pixels. Pure.

#include "graphview/Graph.hpp"

#include <vector>

namespace gv::graphview {

/// Some rows of a pin that are alike, in big pixels from its left and from its foot.
struct PinStrip {
    int left{0}, bottom{0}, right{0}, top{0};

    auto operator==(const PinStrip&) const -> bool = default;
};

/// So many pixels across, a pin has a shape. Smaller ones are square.
inline constexpr int kFewestForShape = 5;

/// A pin `across` pixels wide and tall, an odd number, from its foot up. A picture's is a dot, a
/// number's a diamond, audio's a square, a 3D object's a triangle that points the way the wire
/// flows, and a field's a hexagon. The row in the middle is always the whole width: wires end there.
auto StripsOf(Carries carries, int across) -> std::vector<PinStrip>;

} // namespace gv::graphview
