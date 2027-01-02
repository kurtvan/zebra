// Finding each node's own picture in a compiled scene (PictureSources.hpp).

#include "engine/PictureSources.hpp"

#include "engine/NodeCosts.hpp"

#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace gv::engine {

namespace {

/// Adds the nodes `steps` draw, and those on the paths into their other picture inputs.
void AddDrawnNodes(std::set<std::string>& drawn, const std::vector<VideoStep>& steps)
{
    for (const VideoStep& step : steps)
    {
        for (const std::string& node : StepNodes(step))
            drawn.insert(node);

        for (const ImageBranch& branch : ImageBranches(step))
        {
            if (branch.feed != Feed::Nothing)
                AddDrawnNodes(drawn, branch.steps);
        }
    }
}

/// Every node `program` draws: its presets, its videos and the steps between them.
auto DrawnNodes(const RenderProgram& program) -> std::set<std::string>
{
    std::set<std::string> drawn;

    for (const ShownVideo& video : program.videos)
        drawn.insert(video.node);

    for (const PresetStep& preset : program.steps)
    {
        drawn.insert(preset.presetNode);

        for (const StepInput& input : preset.inputs)
        {
            if (input.feed != Feed::Nothing)
                AddDrawnNodes(drawn, input.video);
        }
    }

    if (program.picture)
        AddDrawnNodes(drawn, program.picture->steps);

    AddDrawnNodes(drawn, program.after);

    for (const ImageBranch& branch : program.kept)
        AddDrawnNodes(drawn, branch.steps);

    return drawn;
}

/// Before a source the outgoing side of a fade draws. No node id starts with it.
constexpr std::string_view kOutgoingMark = "<outgoing> ";

} // namespace

auto FadingFrom(const std::string& node) -> std::string
{
    return "<fading from> " + node;
}

auto BothSides(PictureSources incoming, const PictureSources& outgoing) -> PictureSources
{
    PictureSources both = std::move(incoming);

    for (const auto& [node, source] : outgoing)
    {
        const bool onBothSides = both.contains(node);
        const std::string key = onBothSides ? FadingFrom(node) : node;
        both[key] = std::string(kOutgoingMark) + source;
    }

    return both;
}

auto OutgoingSourceOf(const std::string& source) -> std::optional<std::string>
{
    if (!source.starts_with(kOutgoingMark))
        return std::nullopt;

    return source.substr(kOutgoingMark.size());
}

auto PictureSourcesOf(const RenderProgram& program,
                      const model::Graph& graph,
                      const SwitcherSelection& selection) -> PictureSources
{
    const std::set<std::string> drawn = DrawnNodes(program);
    PictureSources sources;

    for (const model::Node& node : graph.nodes)
    {
        const bool isViewport = node.type == model::NodeType::Viewport;

        if (isViewport && !drawn.empty())
        {
            sources[node.id] = kFinishedPicture;
            continue;
        }

        const model::Node* source =
            drawn.contains(node.id) ? &node : ThroughSwitchers(graph, &node, selection);

        if (source != nullptr && drawn.contains(source->id))
            sources[node.id] = source->id;
    }

    return sources;
}

} // namespace gv::engine
