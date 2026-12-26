// Moves on the live scene's Smooth nodes once a frame, by the same sum their outputs use.

#include "engine/SmoothGlides.hpp"

#include "model/nodes/SmoothNode.hpp"

#include <algorithm>

namespace gv::engine {

void SmoothGlides::Advance(const std::string& scene,
                           const model::Graph& graph,
                           const model::SignalInputs& inputs)
{
    const auto isSmooth = [](const model::Node& node) {
        return node.type == model::NodeType::Smooth;
    };
    std::map<std::string, model::Glide> next;

    if (std::ranges::any_of(graph.nodes, isSmooth))
    {
        const model::SignalValues signals = model::EvaluateSignals(graph, inputs);

        for (const auto& node : graph.nodes)
        {
            if (!isSmooth(node))
                continue;

            const model::Node moved = model::ModulatedNode(graph, node, signals);
            const auto last = inputs.glides.find(node.id);
            const std::optional<model::Glide> from =
                last != inputs.glides.end() ? std::optional(last->second) : std::nullopt;

            next[node.id] =
                model::GlideOn(from, model::ParamsOf<model::SmoothParams>(moved), inputs.seconds);
        }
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
