#pragma once

// Keeps where each Smooth node of the live scene has got to between frames. Only the live scene
// glides: a scene that goes live starts on its input, at rest. Pure; the engine hands the glides to
// the nodes in SignalInputs::glides. Tested in tests/nodes/test_smooth.cpp.

#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <map>
#include <string>

namespace gv::engine {

class SmoothGlides
{
public:
    /// Keeps where each Smooth node in `graph` (the live scene `scene`'s, with no groups) is this
    /// frame, worked out from `inputs`, which AddTo has filled.
    void
    Advance(const std::string& scene, const model::Graph& graph, const model::SignalInputs& inputs);

    /// Adds `scene`'s glides to `inputs`; none if it isn't the scene they belong to.
    void AddTo(const std::string& scene, model::SignalInputs& inputs) const;

private:
    std::string m_scene;
    std::map<std::string, model::Glide> m_glides; //!< By Smooth node id.
};

} // namespace gv::engine
