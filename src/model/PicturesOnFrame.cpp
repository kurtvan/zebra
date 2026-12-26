// The walk up from the Viewport and the pick of PicturesOnFrame.hpp.

#include "model/PicturesOnFrame.hpp"

#include "model/Groups.hpp"
#include "model/PictureDrag.hpp"
#include "model/nodes/NodeDef.hpp"

#include <algorithm>
#include <ranges>
#include <set>

namespace gv::model {

namespace {

/// Walks a flat graph up from the Viewport, front first, so a picture used twice counts where it's
/// in front.
class FrontToBack
{
public:
    FrontToBack(const Graph& graph, const ShowsInput& showsInput)
        : m_graph(graph)
        , m_showsInput(showsInput)
    {
    }

    void Visit(const Node* node)
    {
        if (node == nullptr || !m_visited.insert(node->id).second)
            return;

        if (Def(node->type).onFrame != nullptr)
        {
            found.push_back(node->id); // what goes into it is placed on its own frame
            return;
        }

        switch (node->type)
        {
            case NodeType::Blend: // B is over A
                Visit(m_graph.Upstream(node->id, 1));
                return Visit(m_graph.Upstream(node->id, 0));
            case NodeType::Switcher:
                return VisitShownInputs(*node);
            case NodeType::IsfShader: // any of its pictures may be drawn on the frame
                return VisitAllInputs(*node);
            default:
                break;
        }

        if (node->type == NodeType::Viewport || ChangesPicture(node->type))
            Visit(m_graph.Upstream(node->id, 0));
    }

    std::vector<std::string> found;

private:
    void VisitAllInputs(const Node& node)
    {
        for (int input = Def(node.type).inputCount(node) - 1; input >= 0; --input)
            Visit(m_graph.Upstream(node.id, input));
    }

    void VisitShownInputs(const Node& switcher)
    {
        for (int input = 0; input < ParamsOf<SwitcherParams>(switcher).inputCount; ++input)
        {
            if (m_showsInput(switcher, input))
                Visit(m_graph.Upstream(switcher.id, input));
        }
    }

    const Graph& m_graph;
    const ShowsInput& m_showsInput;
    std::set<std::string> m_visited;
};

} // namespace

auto PicturesOnOutput(const Graph& graph, const ShowsInput& showsInput) -> std::vector<std::string>
{
    const FlatGraph flat = FlattenGroups(graph);
    FrontToBack walk(flat.graph, showsInput);
    walk.Visit(flat.graph.Viewport());

    // One inside a group isn't on the canvas, so it can't be selected.
    const auto isInGroup = [&](const std::string& node) { return flat.origin.at(node) != node; };
    std::erase_if(walk.found, isInGroup);
    std::ranges::reverse(walk.found);
    return std::move(walk.found);
}

auto PickPicture(std::span<const PictureOnFrame> backToFront,
                 FramePoint point,
                 float frameHeight,
                 const std::string& selected) -> std::string
{
    std::vector<std::string> underPoint;

    for (const auto& [node, placement] : backToFront | std::views::reverse)
    {
        if (IsOnPicture(placement, point, frameHeight))
            underPoint.push_back(node);
    }

    if (underPoint.empty())
        return {};

    const auto current = std::ranges::find(underPoint, selected);
    const bool goesBehind = current != underPoint.end() && current + 1 != underPoint.end();
    return goesBehind ? *(current + 1) : underPoint.front();
}

} // namespace gv::model
