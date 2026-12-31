#pragma once

// Which of the pictures on blocks can be seen just now. Only those are worth making, and only those
// are drawn. Pure.

#include "graphview/Places.hpp"

#include <string>
#include <vector>

namespace gv::graphview {

struct PictureSeen {
    std::string picture; //!< Node::picture.
    Rect inWindow{};     //!< What it covers: -1..1 across and up the window.
};

struct PicturesSeen {
    std::vector<PictureSeen> places{};
    std::string underPointer{}; //!< The picture of the node the pointer is on, if any.
};

/// How strongly the screen on a node's front shows, 0..1: a group's goes before it opens. 0 on a
/// collapsed node, and on one that's turned away.
auto ScreenStrength(const Node& node, const PlacedNode& placed) -> float;

/// Those in a window this many of the graph's own pixels high. None on a node that's out of the
/// window, or so small that it's only its block.
auto SeePictures(const Graph& graph, const View& view, float pixelsHigh)
    -> std::vector<PictureSeen>;

/// The picture on the node there in the window (-1..1), or "".
auto PictureUnder(const Graph& graph, const View& view, float across, float up) -> std::string;

} // namespace gv::graphview
