#pragma once

// From what the 3D graph's hands ask for (graphview/Wishes.hpp) to edits of the show: the same ones
// the 2D graph makes, through the same functions, so also the same undo steps. Graph3DPane.cpp
// calls it every frame.

#include "app/nodes/NodeUi.hpp"
#include "graphview/Wishes.hpp"

#include <functional>
#include <vector>

namespace gv::app {

/// Does what `wishes` say to the scene of `app`, in order. What a wish is about can be gone by now:
/// then it's left out. Returns whether the scene may be different.
auto CarryOut(const std::vector<graphview::Wish>& wishes, NodeContext& app) -> bool;

/// Reads a slider and says what it should be. True: it changed.
using ChangeSlider = std::function<bool(const ValueSliderSpec& spec, double& value)>;

/// Has `change` look at the slider called `name`, or the amount under it, and sets it to what that
/// makes of it. Returns whether it changed. A slider that's gone isn't there to look at.
auto EditSlider(const graphview::SliderName& name, NodeContext& app, const ChangeSlider& change)
    -> bool;

} // namespace gv::app
