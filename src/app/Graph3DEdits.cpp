// The 3D graph's edits. See Graph3DEdits.hpp.

#include "app/Graph3DEdits.hpp"

#include "app/BlockRows.hpp"
#include "app/Deleting.hpp"
#include "app/Graph3DWires.hpp"
#include "app/LevelEditor.hpp"
#include "app/NodeMoves.hpp"
#include "model/Groups.hpp"

#include <algorithm>
#include <cmath>

namespace gv::app {

using graphview::NodeName;
using graphview::SliderName;

namespace {

/// `node`'s slider whose row is `row`, also one that isn't there without a wire from outside its
/// group.
auto FindSlider(const model::Node& node, const std::string& row, NodeContext& context)
    -> std::optional<Control>
{
    for (Control& control : NodeControls(node, context))
    {
        if (control.kind == Control::Kind::Slider && RowIdOf(node, control) == row)
            return std::move(control);
    }

    for (int param = 0; param < static_cast<int>(model::ParamsFor(node).size()); ++param)
    {
        Control control = ParamSlider(node, param);
        if (control.kind == Control::Kind::Slider && RowIdOf(node, control) == row)
            return control;
    }
    return std::nullopt;
}

auto Slide(const graphview::SlideWish& wish, NodeContext& app) -> bool
{
    return EditSlider(wish.slider, app, [&](const ValueSliderSpec& spec, double& value) {
        const double wanted = ValueAlongSlider(spec, wish.share);
        const bool isSame = static_cast<float>(wanted) == static_cast<float>(value);
        value = wanted;
        return !isSame;
    });
}

} // namespace

auto EditSlider(const SliderName& name, NodeContext& app, const ChangeSlider& change) -> bool
{
    const model::Graph* graph = model::GraphInside(app.SceneGraph(), name.node.path);
    const model::Node* found = graph != nullptr ? graph->Find(name.node.node) : nullptr;
    if (found == nullptr)
        return false;

    const model::Node node = *found; // an edit replaces the graph
    const model::SignalValues noSignals;
    LevelEditor context(app, *graph, noSignals, name.node);
    const std::optional<Control> slider = FindSlider(node, name.row, context);
    if (!slider || (name.isAmount && slider->param < 0))
        return false;

    double value = name.isAmount ? model::DepthOf(node, slider->param) : slider->get(node);
    if (!change(name.isAmount ? AmountSliderSpec() : SliderSpecOf(node, *slider), value))
        return false;

    if (name.isAmount)
        SetAmount(node, *slider, static_cast<float>(value), context);
    else
        SetSlider(node, *slider, value, context);
    return true;
}

namespace {

/// The groups round these, which are all on one level.
auto PathOf(const std::vector<NodeName>& nodes) -> std::vector<std::string>
{
    return nodes.empty() ? std::vector<std::string>{} : nodes.front().path;
}

auto Fold(const graphview::FoldWish& wish, NodeContext& app) -> bool
{
    const model::Graph* graph = model::GraphInside(app.SceneGraph(), wish.node.path);
    const model::Node* node = graph != nullptr ? graph->Find(wish.node.node) : nullptr;
    const std::optional<std::string> heading = HeadingOfRow(wish.row);
    if (node == nullptr || !heading)
        return false;

    const model::SignalValues noSignals;
    LevelEditor context(app, *graph, noSignals, wish.node);
    if (wish.onlyOpens && context.IsFoldOpen(*node, *heading))
        return false;

    context.ToggleFold(*node, *heading);
    return true;
}

/// As the 2D graph's arrow and menu do it.
auto Collapse(const graphview::CollapseWish& wish, NodeContext& app) -> bool
{
    const model::Graph* graph = model::GraphInside(app.SceneGraph(), wish.node.path);
    const model::Node* found = graph != nullptr ? graph->Find(wish.node.node) : nullptr;
    if (found == nullptr)
        return false;

    const model::Node node = *found; // an edit replaces the graph
    const model::SignalValues noSignals;
    LevelEditor context(app, *graph, noSignals, wish.node);
    context.EditOnce(node, node.expanded ? "Collapse Node" : "Expand Node",
                     [](model::Node& changed) { changed.expanded = !changed.expanded; });
    return true;
}

/// Does the wire edit of `wish`, or says why not.
auto EditWire(const graphview::Wish& wish, NodeContext& app) -> bool
{
    const std::optional<WireEdit> edit = WireEditFor(wish, app.SceneGraph());
    if (!edit)
        return false;

    std::vector<model::GraphError> refused = WhyNot(*edit, app.SceneGraph());
    if (refused.empty())
        app.EditGraph(edit->change, edit->label);
    else
        app.ShowErrors(std::move(refused));
    return true;
}

/// Where `wish` moves its nodes that are on this level: to whole points, as the 2D graph does.
auto MovedBy(const graphview::MoveWish& wish, const model::Graph& level) -> std::vector<MovedNode>
{
    std::vector<MovedNode> moved;
    for (const NodeName& name : wish.nodes)
    {
        const model::Node* node = level.Find(name.node);
        if (node != nullptr)
            moved.push_back(
                {node->id, std::floor(node->x + wish.across), std::floor(node->y + wish.down)});
    }
    return moved;
}

/// All as one edit. One by itself goes on a wire, if `onWire` has it.
auto MoveNodesBy(const graphview::MoveWish& wish,
                 const std::optional<WiredInAt>& onWire,
                 NodeContext& app) -> bool
{
    const std::vector<std::string> path = PathOf(wish.nodes);
    const model::Graph* level = model::GraphInside(app.SceneGraph(), path);
    const std::vector<MovedNode> moved =
        level != nullptr ? MovedBy(wish, *level) : std::vector<MovedNode>{};
    if (moved.empty())
        return false;

    const bool wiresIn =
        onWire && onWire->path == path && moved.size() == 1 && onWire->on.node == moved.front().id;
    const auto move = [&](model::Graph& graph) {
        model::Graph& inside = *model::GraphInside(graph, path);
        if (wiresIn)
            MoveAndWireIn(inside, moved.front(), onWire->on);
        else
            MoveNodes(inside, moved);
    };
    app.EditGraph(move, wiresIn ? kWireInLabel : MoveLabel(moved.size()));
    return true;
}

/// Whether one of the group's own pins or sliders leads to the node, which is in it.
auto IsPartOfGroup(const NodeName& name, const model::Graph& scene) -> bool
{
    const model::Node* group = GroupRound(scene, name.path);
    if (group == nullptr)
        return false;

    const auto& params = model::ParamsOf<model::GroupParams>(*group);
    const auto leadsTo = [&](const model::GroupPort& port) { return port.node == name.node; };
    return std::ranges::any_of(params.inputs, leadsTo) ||
           std::ranges::any_of(params.outputs, leadsTo) ||
           std::ranges::any_of(params.settings, leadsTo);
}

/// Why it can't be deleted, in words for the artist. Empty: it can.
auto WhyItStays(const NodeName& name, const model::Graph& scene) -> std::vector<model::GraphError>
{
    if (name.node == graphview::kInputsNode || name.node == graphview::kOutputsNode)
        return {{"", "A group's own pins can't be deleted. To delete the whole group, press Esc "
                     "to go out of it first."}};
    if (IsPartOfGroup(name, scene))
        return {{"", "One of the group's own pins or sliders leads to this node, so it can't be "
                     "deleted in here yet. Ungroup it in the 2D graph first."}};

    Deletion wanted{.nodes = {name.node}};
    return LeaveOutWhatStays(*model::GraphInside(scene, name.path), wanted);
}

auto DeleteNode(const NodeName& name, NodeContext& app) -> bool
{
    if (model::GraphInside(app.SceneGraph(), name.path) == nullptr)
        return false;

    std::vector<model::GraphError> errors = WhyItStays(name, app.SceneGraph());
    if (!errors.empty())
    {
        app.ShowErrors(std::move(errors));
        return false;
    }

    const Deletion deletion{.nodes = {name.node}};
    const auto remove = [&](model::Graph& scene) {
        DeleteFrom(*model::GraphInside(scene, name.path), deletion);
    };
    app.EditGraph(remove, DeleteLabel(deletion));
    return true;
}

} // namespace

auto CarryOut(const std::vector<graphview::Wish>& wishes,
              NodeContext& app,
              const std::optional<WiredInAt>& onWire) -> bool
{
    bool isChanged = false;
    for (const graphview::Wish& wish : wishes)
    {
        if (const auto* slide = std::get_if<graphview::SlideWish>(&wish))
            isChanged = Slide(*slide, app) || isChanged;
        else if (std::holds_alternative<graphview::EndDrag>(wish))
            app.EndEdit();
        else if (const auto* move = std::get_if<graphview::MoveWish>(&wish))
            isChanged = MoveNodesBy(*move, onWire, app) || isChanged;
        else if (const auto* gone = std::get_if<graphview::DeleteNodeWish>(&wish))
            isChanged = DeleteNode(gone->node, app) || isChanged;
        else if (const auto* fold = std::get_if<graphview::FoldWish>(&wish))
            isChanged = Fold(*fold, app) || isChanged;
        else if (const auto* collapse = std::get_if<graphview::CollapseWish>(&wish))
            isChanged = Collapse(*collapse, app) || isChanged;
        else
            isChanged = EditWire(wish, app) || isChanged;
    }
    return isChanged;
}

} // namespace gv::app
