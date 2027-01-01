#pragma once

// What lies flat over the graph to click on: the trail back up, and the button that turns every
// node. Where they are is Trail.hpp, which Hands goes by too. And the box
// that's dragged to pick nodes.

#include "graphview/Face.hpp"
#include "graphview/Graph.hpp"
#include "graphview/draw/Lettering.hpp"

namespace gv::graphview {

struct Signs {
    int level{0};           //!< The one being worked in, where the trail ends.
    Side side{Side::Front}; //!< The one every node shows, or is turning to.
};

/// How big the picture is, in points, and how thick the signs' lines are.
struct SignSize {
    float width{0.0f}, height{0.0f};
    float line{1.0f};
    bool isOnWhite{true}; //!< What's behind them.
};

/// Over all that's drawn already.
void DrawSigns(Lettering& lettering, const Graph& graph, const Signs& signs, const SignSize& size);

/// A box in points, from the picture's bottom left, of which only the edge is drawn.
struct FlatBox {
    Rect edge{};
    Vec3 colour{};
};

/// Over all that's drawn already, with its edge on whole big pixels.
void DrawFlatBox(Lettering& lettering, const FlatBox& box, const SignSize& size);

/// Draws everything written with `lettering` flat, over all that's there: in points, from the
/// picture's bottom left.
void DrawFlat(Lettering& lettering, const SignSize& size);

} // namespace gv::graphview
