#pragma once

// The Speed node's motion: a place from 0 to 1 that keeps moving at a speed. Pure; the engine
// keeps each place between frames (engine/SpeedPlaces). Its NodeDef is in SpeedNode.cpp.

#include "model/nodes/NodeDef.hpp"

#include <optional>

namespace gv::model {

/// `from` moved on by `step` seconds at `speed` turns a second, doing `end` at 0 and 1. However
/// far that is, it lands where many small steps would.
auto MoveOn(const Travel& from, double speed, double step, SpeedEnd end) -> Travel;

/// Where a Speed node is at `seconds`, from where it was on the last frame. At its start when
/// there's no last frame, or as Start again turns on.
auto TravelOn(const std::optional<Travel>& last, const SpeedParams& params, double seconds)
    -> Travel;

/// Where the Speed node `node` was on the last frame; none if it has just started.
auto LastTravel(const SignalInputs& inputs, const std::string& node) -> std::optional<Travel>;

} // namespace gv::model
