#pragma once

// What the live scene's nodes of one type remember between frames, for the ones that move on by
// themselves (SmoothGlides, SpeedPlaces). Only the live scene's are kept: a scene that goes live
// starts afresh. Pure.

#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <map>
#include <string>

namespace gv::engine {

template<typename State>
class LiveNodeStates
{
public:
    /// Keeps `step(node, signals)` for each node of `type` in `graph`, the live scene `scene`'s.
    /// Returns the signals it worked them out from.
    template<typename Step>
    auto Advance(const std::string& scene,
                 const model::Graph& graph,
                 model::NodeType type,
                 const model::SignalInputs& inputs,
                 Step step) -> model::SignalValues
    {
        model::SignalValues signals = model::EvaluateSignals(graph, inputs);
        std::map<std::string, State> next;

        for (const auto& node : graph.nodes)
        {
            if (node.type == type)
                next[node.id] = step(node, signals);
        }

        m_scene = scene;
        m_states = std::move(next);

        return signals;
    }

    /// Puts `scene`'s states in `states`; leaves it alone if they belong to another scene.
    void AddTo(const std::string& scene, std::map<std::string, State>& states) const
    {
        if (scene == m_scene)
            states = m_states;
    }

private:
    std::string m_scene;
    std::map<std::string, State> m_states; //!< By node id.
};

} // namespace gv::engine
