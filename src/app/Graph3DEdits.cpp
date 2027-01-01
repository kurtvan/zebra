// The 3D graph's edits. See Graph3DEdits.hpp.

#include "app/Graph3DEdits.hpp"

#include "app/BlockRows.hpp"
#include "app/Graph3DSelection.hpp"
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

/// Does what `wish` says. Returns whether the scene may be different.
auto Grant(const graphview::Wish& wish, const std::optional<WiredInAt>& onWire, NodeContext& app)
    -> bool
{
    if (const auto* slide = std::get_if<graphview::SlideWish>(&wish))
        return Slide(*slide, app);
    if (const auto* move = std::get_if<graphview::MoveWish>(&wish))
        return MoveNodesBy(*move, onWire, app);
    if (const auto* fold = std::get_if<graphview::FoldWish>(&wish))
        return Fold(*fold, app);
    if (const auto* collapse = std::get_if<graphview::CollapseWish>(&wish))
        return Collapse(*collapse, app);
    if (!std::holds_alternative<graphview::EndDrag>(wish))
        return EditWire(wish, app);

    app.EndEdit();
    return false;
}

} // namespace

auto CarryOut(const std::vector<graphview::Wish>& wishes,
              NodeContext& app,
              const std::optional<WiredInAt>& onWire,
              const BlockScreens& screens) -> CarriedOut
{
    CarriedOut done;
    for (const graphview::Wish& wish : wishes)
    {
        const auto* picked = std::get_if<graphview::PickedWish>(&wish);
        if (picked != nullptr)
            done.made = EditSelection(*picked, app, screens);
        if (picked != nullptr && picked->act == graphview::PickedAct::Arrange)
            done.isArranged = true;

        const bool isChanged = picked != nullptr || Grant(wish, onWire, app);
        done.isChanged = done.isChanged || isChanged;
    }
    return done;
}

} // namespace gv::app
