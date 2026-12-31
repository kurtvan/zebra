// The 3D graph's edits. See Graph3DEdits.hpp.

#include "app/Graph3DEdits.hpp"

#include "app/BlockRows.hpp"
#include "app/Graph3DWires.hpp"
#include "app/LevelContext.hpp"
#include "app/NodeMoves.hpp"
#include "model/Groups.hpp"

#include <cmath>
#include <optional>
#include <span>

namespace gv::app {

using graphview::NodeName;
using graphview::SliderName;

namespace {

/// Edits the nodes in the groups `path`, as the app edits those in the scene: an edit in there is
/// one of the outermost group.
class LevelEditor final : public LevelContext
{
public:
    using Change = std::function<void(model::Node&)>;

    LevelEditor(NodeContext& app,
                const model::Graph& graph,
                const model::SignalValues& signals,
                std::span<const std::string> path)
        : LevelContext(app, graph, signals)
        , m_app(app)
        , m_path(path)
    {
    }

    void Edit(const model::Node& node,
              const char* label,
              const char* field,
              const Change& change) override
    {
        if (m_path.empty())
            return m_app.Edit(node, label, field, change);

        const model::Node* group = m_app.SceneGraph().Find(m_path.front());
        if (group == nullptr)
            return;

        // Sliders of two nodes in one group are two undo steps.
        std::string inGroup = field;
        for (const std::string& id : m_path.subspan(1))
            inGroup += ":" + id;
        inGroup += ":" + node.id;

        const std::string id = node.id;
        const auto changeInside = [&](model::Node& outer) {
            model::Graph& inner = *model::ParamsOf<model::GroupParams>(outer).inner;
            model::Graph* graph = model::GraphInside(inner, m_path.subspan(1));
            if (graph == nullptr)
                return;

            model::Node* edited = graph->Find(id);
            if (edited != nullptr)
                change(*edited);
        };
        m_app.Edit(*group, label, inGroup.c_str(), changeInside);
    }

private:
    NodeContext& m_app;
    std::span<const std::string> m_path;
};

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
    LevelEditor context(app, *graph, noSignals, name.node.path);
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

/// To a whole point, as the 2D graph does.
auto MoveNode(const graphview::MoveWish& wish, NodeContext& app) -> bool
{
    const std::vector<std::string>& path = wish.node.path;
    const model::Graph* level = model::GraphInside(app.SceneGraph(), path);
    const model::Node* node = level != nullptr ? level->Find(wish.node.node) : nullptr;
    if (node == nullptr)
        return false;

    const std::vector<MovedNode> moved{
        {node->id, std::floor(node->x + wish.across), std::floor(node->y + wish.down)}};
    const auto move = [&](model::Graph& graph) {
        model::Graph* inside = model::GraphInside(graph, path);
        if (inside != nullptr)
            MoveNodes(*inside, moved);
    };
    app.EditGraph(move, MoveLabel(moved.size()));
    return true;
}

} // namespace

auto CarryOut(const std::vector<graphview::Wish>& wishes, NodeContext& app) -> bool
{
    bool isChanged = false;
    for (const graphview::Wish& wish : wishes)
    {
        if (const auto* slide = std::get_if<graphview::SlideWish>(&wish))
            isChanged = Slide(*slide, app) || isChanged;
        else if (std::holds_alternative<graphview::EndDrag>(wish))
            app.EndEdit();
        else if (const auto* move = std::get_if<graphview::MoveWish>(&wish))
            isChanged = MoveNode(*move, app) || isChanged;
        else
            isChanged = EditWire(wish, app) || isChanged;
    }
    return isChanged;
}

} // namespace gv::app
