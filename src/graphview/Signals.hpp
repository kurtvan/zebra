#pragma once

// The numbers that run along wires, and what they do to the sliders they reach. Only Number wires
// carry anything here: the others are only drawn. Pure.

#include "graphview/Graph.hpp"

namespace gv::graphview {

/// The beat, 0..1: it jumps up on each hit and falls after it.
auto BeatAt(double seconds) -> float;
/// How many hits there have been. Each lasts until the next.
auto HitAt(double seconds) -> int;
/// Where the slider at place `which` among a node's own, from the top, is now. 0: there's none.
auto SliderNow(const Graph& graph, const Node& node, int which) -> float;
/// The LFO now, 0..1.
auto LfoNow(const Graph& graph) -> float;

/// Works out each setting's `now` at `seconds`, from its slider and the wire into it. The LFO and
/// the band give a number, and a group passes on the numbers its own sliders have. As in Zebra, a
/// signal moves a slider by (signal - 0.5) x its amount x its whole range.
void MoveSettings(Graph& graph, double seconds);

} // namespace gv::graphview
