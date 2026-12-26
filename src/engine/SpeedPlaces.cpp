// Moves on the live scene's Speed nodes once a frame, by the same sum their outputs use.

#include "engine/SpeedPlaces.hpp"

#include "model/nodes/SpeedNode.hpp"

namespace gv::engine {

void SpeedPlaces::Advance(const std::string& scene,
                          const model::Graph& graph,
                          const model::SignalInputs& inputs)
{
    const auto move = [&](const model::Node& node, const model::SignalValues& signals) {
        const auto wired = model::WiredParams(graph, node);
        const model::Node moved = model::ModulatedNode(node, wired, signals, &m_seen);

        return model::TravelOn(model::LastTravel(inputs, node.id),
                               model::ParamsOf<model::SpeedParams>(moved), inputs.seconds);
    };

    m_seen = m_places.Advance(scene, graph, model::NodeType::Speed, inputs, move);
}

void SpeedPlaces::AddTo(const std::string& scene, model::SignalInputs& inputs) const
{
    m_places.AddTo(scene, inputs.travels);
}

} // namespace gv::engine
