// Moves on the live scene's Smooth nodes once a frame, by the same sum their outputs use.

#include "engine/SmoothGlides.hpp"

#include "model/nodes/SmoothNode.hpp"

namespace gv::engine {

void SmoothGlides::Advance(const std::string& scene,
                           const model::Graph& graph,
                           const model::SignalInputs& inputs)
{
    const auto glide = [&](const model::Node& node, const model::SignalValues& signals) {
        const model::Node moved = model::ModulatedNode(graph, node, signals);

        return model::GlideOn(model::LastGlide(inputs, node.id),
                              model::ParamsOf<model::SmoothParams>(moved), inputs.seconds);
    };

    m_glides.Advance(scene, graph, model::NodeType::Smooth, inputs, glide);
}

void SmoothGlides::AddTo(const std::string& scene, model::SignalInputs& inputs) const
{
    m_glides.AddTo(scene, inputs.glides);
}

} // namespace gv::engine
