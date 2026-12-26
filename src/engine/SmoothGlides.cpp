// Moves on the live scene's Smooth nodes once a frame, by the same sum their outputs use.

#include "engine/SmoothGlides.hpp"

#include "model/nodes/SmoothNode.hpp"

namespace gv::engine {

void SmoothGlides::Advance(const std::string& scene,
                           const model::Graph& graph,
                           const model::SignalInputs& inputs)
{
    const model::SignalValues signals = model::EvaluateSignals(graph, inputs);
    std::map<std::string, model::Glide> next;

    for (const auto& node : graph.nodes)
    {
        if (node.type != model::NodeType::Smooth)
            continue;

        const model::Node moved = model::ModulatedNode(graph, node, signals);
        next[node.id] = model::GlideOn(model::LastGlide(inputs, node.id),
                                       model::ParamsOf<model::SmoothParams>(moved), inputs.seconds);
    }

    m_scene = scene;
    m_glides = std::move(next);
}

void SmoothGlides::AddTo(const std::string& scene, model::SignalInputs& inputs) const
{
    if (scene == m_scene)
        inputs.glides = m_glides;
}

} // namespace gv::engine
