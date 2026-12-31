#pragma once

// The wires of the made-up graph (DemoGraph.hpp): which can go where, and changing them. In Zebra
// the show's own rules say so (app/WireEdits.hpp).

#include "graphview/WireInHand.hpp"

#include <vector>

namespace gv::prototype {

/// `node` and all those it feeds (`isDownstream`), or that feed it, through however many others.
/// The wire at place `without` doesn't count.
auto NodesAlong(const graphview::Level& level, int node, bool isDownstream, int without)
    -> std::vector<bool>;
/// Whether the wire in hand can go in `pin`: an input and an output of the same kind, and no loop.
auto CanTake(const graphview::Level& level,
             const graphview::WireInHand& wire,
             const graphview::Pin& pin) -> bool;

/// Wires an input and an output, in place of what the input had.
void Connect(graphview::Level& level, const graphview::Pin& one, const graphview::Pin& other);
void Unplug(graphview::Level& level, int wire);

/// Gives sliders with a Number wire their amount, takes it from the rest, and makes nodes as
/// tall as that needs. Their tops stay where they are.
void FitToWires(graphview::Level& level);

} // namespace gv::prototype
