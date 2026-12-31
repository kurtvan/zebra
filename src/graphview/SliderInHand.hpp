#pragma once

// A slider being dragged, or typed into: which one, found again in every frame's graph, and where
// a hand on it has it. Pure.

#include "graphview/Places.hpp"
#include "graphview/Wishes.hpp"

#include <optional>
#include <string>

namespace gv::graphview {

struct SliderInHand {
    Picked node{};
    SliderPlace place{};
    std::string row{};   //!< Row::id.
    float grabbed{0.0f}; //!< From its knob's middle to the hand. 0: not taken by the knob.
};

/// The slider of `node` at this point on its face, or nullopt.
auto TakeSlider(const Graph& graph, const Picked& node, Vec3 onFace) -> std::optional<SliderInHand>;

/// It in `now`, another frame's graph. Nullopt: it's gone, or can't be slid any more.
auto FindAgain(const Graph& was, const SliderInHand& slider, const Graph& now)
    -> std::optional<SliderInHand>;

/// A slider at a group's edge, inside, is the group's own.
auto NameOf(const Graph& graph, const SliderInHand& slider) -> SliderName;

auto GrooveOf(const Graph& graph, const SliderInHand& slider) -> Rect;
/// How far along its groove a hand at `x` on the node's face has it, 0..1.
auto ShareAt(const Graph& graph, const SliderInHand& slider, float x) -> float;

} // namespace gv::graphview
