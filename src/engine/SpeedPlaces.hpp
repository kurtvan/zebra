#pragma once

// Keeps where each Speed node of the live scene has got to between frames. Only the live scene
// moves: a scene that goes live starts at the start. Pure; the engine hands the places to the
// nodes in SignalInputs::travels. Tested in tests/nodes/test_speed.cpp.

#include "engine/LiveNodeStates.hpp"

#include <string>

namespace gv::engine {

class SpeedPlaces
{
public:
    /// Moves each Speed node in `graph` (the live scene `scene`'s, with no groups) on to this
    /// frame, worked out from `inputs`, which AddTo has filled.
    void
    Advance(const std::string& scene, const model::Graph& graph, const model::SignalInputs& inputs);

    /// Adds `scene`'s places to `inputs`; none if it isn't the scene they belong to.
    void AddTo(const std::string& scene, model::SignalInputs& inputs) const;

private:
    LiveNodeStates<model::Travel> m_places;
    /// The last Advance's signals: what Start again's wire has to have risen from.
    model::SignalValues m_seen;
};

} // namespace gv::engine
