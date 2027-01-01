// A node carried over the 3D graph's wires. See Graph3DWireDrops.hpp.

#include "app/Graph3DWireDrops.hpp"

#include "app/BlockRows.hpp"
#include "app/Graph3DWires.hpp"
#include "app/Help.hpp"
#include "app/LevelContext.hpp"
#include "app/Widgets.hpp"
#include "app/WireInWords.hpp"
#include "model/Groups.hpp"

namespace gv::app {

using graphview::NodeName;
using graphview::PinName;

namespace {

struct TwoPins {
    PinName in{}, out{};
};

auto NamesOf(const model::Insertion& pins, const model::Node& node, const NodeName& name) -> TwoPins
{
    const auto& output = model::Outputs(node)[static_cast<std::size_t>(pins.output)];
    const std::string input = PinIdInto(node, {.toInput = pins.input});
    return {{name, input, true}, {name, OutputPinId(output), false}};
}

auto Green() -> graphview::Vec3
{
    return {kGreen.x, kGreen.y, kGreen.z};
}

} // namespace

/// Trying one checks the whole scene, so it's done once.
auto Graph3DWireDrops::PinsOn(const model::Wire& wire,
                              const NodeName& node,
                              const model::Graph& scene) -> std::optional<model::Insertion>
{
    const bool isSame = node == m_node && scene == m_scene;
    if (!isSame)
    {
        m_node = node;
        m_scene = scene;
        m_tried.clear();
    }

    const model::Node& to = *model::GraphInside(scene, node.path)->Find(wire.toNode);
    const auto [tried, isNew] = m_tried.try_emplace(to.id + " " + PinIdInto(to, wire));
    if (isNew)
        tried->second = model::FindInsertion(scene, node.path, node.node, wire);
    return tried->second;
}

auto Graph3DWireDrops::Find(graphview::Hands& hands,
                            const NodeOverWires& node,
                            const model::Graph& scene,
                            NodeContext& app) -> std::optional<WiredInAt>
{
    const ImGuiIO& io = ImGui::GetIO();
    const bool isJustMoving = io.KeySuper || io.KeyCtrl;
    const std::vector<std::string>& path = node.name.path;
    const model::Graph* level = model::GraphInside(scene, path);
    if (isJustMoving || level == nullptr || !model::CanTakeWire(*level, node.name.node))
        return std::nullopt;

    const model::Node& carried = *level->Find(node.name.node);
    for (const graphview::WireSeen& seen : hands.WiresThrough(node.box))
    {
        const model::Wire* wire = WireInto(scene, seen.into);
        const auto pins = wire != nullptr ? PinsOn(*wire, node.name, scene) : std::nullopt;
        if (!pins)
            continue;

        // Inside a group the model has no wire for one that goes to the group's own pin.
        const TwoPins names = NamesOf(*pins, carried, node.name);
        if (hands.IsWired(names.out))
            continue;

        const model::SignalValues noSignals;
        LevelContext context(app, *level, noSignals);
        hands.Light(seen, {names.in, names.out}, Green());
        ShowTip("%s", WordsForWiringIn(carried, *pins, context, node.isNew).c_str());
        return WiredInAt{path, {carried.id, *wire, *pins}};
    }
    return std::nullopt;
}

auto Graph3DWireDrops::FindForCarried(graphview::Hands& hands, NodeContext& app)
    -> std::optional<WiredInAt>
{
    const std::optional<graphview::CarriedNode> carried = hands.NodeCarried();
    if (!carried)
        return std::nullopt;

    return Find(hands, {carried->name, carried->box, false}, app.SceneGraph(), app);
}

} // namespace gv::app
