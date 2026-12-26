#pragma once

// The Smooth node's motion: a number gliding to its input like a spring. Pure; the engine keeps each
// glide between frames (engine/SmoothGlides). Its NodeDef is in SmoothNode.cpp.

#include "model/nodes/NodeDef.hpp"

#include <optional>

namespace gv::model {

/// Where the glide `from` has got to at `seconds`, heading for params.input. Exact for any step, so
/// stepping in small or big steps agrees. No `from`: there already, at rest.
auto GlideOn(const std::optional<Glide>& from, const SmoothParams& params, double seconds) -> Glide;

/// Where the Smooth node `node` was on the last frame; none if it has just started.
auto LastGlide(const SignalInputs& inputs, const std::string& node) -> std::optional<Glide>;

/// Whether `graph` has a Smooth node, so there are glides to keep.
auto HasSmooth(const Graph& graph) -> bool;

} // namespace gv::model
