// The 3D graph's edits. See Graph3DEdits.hpp.

#include "app/Graph3DEdits.hpp"

#include "app/BlockRows.hpp"
#include "app/Graph3DWires.hpp"
#include "app/LevelEditor.hpp"
#include "app/NodeMoves.hpp"
#include "model/Groups.hpp"

#include <cmath>

namespace gv::app {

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

/// To a whole point, as the 2D graph does. It goes on a wire, if `onWire` has it.
auto MoveNode(const graphview::MoveWish& wish,
              const std::optional<WiredInAt>& onWire,
              NodeContext& app) -> bool
{
    const std::vector<std::string>& path = wish.node.path;
    const model::Graph* level = model::GraphInside(app.SceneGraph(), path);
    const model::Node* node = level != nullptr ? level->Find(wish.node.node) : nullptr;
    if (node == nullptr)
        return false;

    const MovedNode moved{node->id, std::floor(node->x + wish.across),
                          std::floor(node->y + wish.down)};
    const bool wiresIn = onWire && onWire->path == path && onWire->on.node == moved.id;
    const auto move = [&](model::Graph& graph) {
        model::Graph& inside = *model::GraphInside(graph, path);
        if (wiresIn)
            MoveAndWireIn(inside, moved, onWire->on);
        else
            MoveNodes(inside, {moved});
    };
    app.EditGraph(move, wiresIn ? kWireInLabel : MoveLabel(1));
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
            isChanged = MoveNode(*move, onWire, app) || isChanged;
        else
            isChanged = EditWire(wish, app) || isChanged;
    }
    return isChanged;
}

} // namespace gv::app
