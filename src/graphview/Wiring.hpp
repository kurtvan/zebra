#pragma once

// Which pins there are, and which have a wire. Pure.

#include "graphview/Graph.hpp"

#include <optional>
#include <string>
#include <vector>

namespace gv::graphview {

struct Pin {
    int node{-1};
    int row{-1}; //!< -1: the node's own output.
    bool isInput{false};

    auto operator==(const Pin&) const -> bool = default;
};

/// Every pin of the level's node at this place.
auto PinsOf(const Level& level, int node) -> std::vector<Pin>;
/// What it takes or gives.
auto CarriedBy(const Level& level, const Pin& pin) -> Carries;
/// "Number": what a wire of this kind is called.
auto KindName(Carries carries) -> std::string;
/// What's written beside it.
auto NameOf(const Level& level, const Pin& pin) -> std::string;
/// The same with its kind: "Speed: Number". Only the kind, if that's its whole name.
auto NameWithKind(const Level& level, const Pin& pin) -> std::string;
/// "Speed takes a number": for when it's pointed at.
auto DescribePin(const Level& level, const Pin& pin) -> std::string;
/// The place in Level::wires of the wire into an input, or -1.
auto WireInto(const Level& level, const Pin& input) -> int;

/// Whether a wire goes in or out there. The one at place `without` doesn't count.
auto HasWire(const Level& level, const Pin& pin, int without) -> bool;

} // namespace gv::graphview
