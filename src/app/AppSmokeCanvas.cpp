// --smoke-edits on the node canvas: four edits on the live scene's graph through the same gate
// the canvas uses (EditGraph), each timed and logged, and counted if it's refused.

#include "app/App.hpp"

#include "common/log.hpp"
#include "library/PresetParsing.hpp"

#include <optional>

namespace gv::app {

namespace {

using model::Graph;
using model::NodeType;
using model::PresetLayer;
using model::Wire;

/// The first of the graph's wires that `matches`.
template<typename Match>
auto FirstWire(const Graph& graph, Match&& matches) -> std::optional<Wire>
{
    for (const auto& wire : graph.wires)
    {
        if (matches(wire))
            return wire;
    }
    return std::nullopt;
}

auto IsEffectNode(const Graph& graph, const std::string& id) -> bool
{
    const auto* node = graph.Find(id);
    return node != nullptr && model::IsEffect(node->type);
}

auto IsPresetNode(const Graph& graph, const std::string& id) -> bool
{
    const auto* node = graph.Find(id);
    return node != nullptr && node->type == NodeType::MilkdropPreset;
}

/// The first wire into a preset's `layer` input.
auto FirstWireIntoPreset(const Graph& graph, PresetLayer layer) -> std::optional<Wire>
{
    return FirstWire(graph, [&](const Wire& wire) {
        return IsPresetNode(graph, wire.toNode) && wire.toInput == static_cast<int>(layer);
    });
}

/// The wires leaving `node`.
auto WiresOutOf(const Graph& graph, const std::string& node) -> std::vector<Wire>
{
    std::vector<Wire> out;
    for (const auto& wire : graph.wires)
    {
        if (wire.fromNode == node)
            out.push_back(wire);
    }
    return out;
}

auto SecondsSince(App::Clock::time_point start) -> double
{
    return std::chrono::duration<double>(App::Clock::now() - start).count();
}

} // namespace

void App::SmokeCanvasEdit(int step, int live)
{
    const auto started = Clock::now();
    m_selectedScene = live; // so the canvas draws the scene being edited
    if (step == 15)
        GiveSceneAVideo(live);

    CanvasEdit edit;
    if (step == 15)
        edit = AddContrastMidChain(live);
    else if (step == 16)
        edit = RewireVideoBeforeComposite(live);
    else if (step == 17)
        edit = WireChainIntoTexture(live);
    else if (step == 18)
        edit = DeleteEffectAndBridge(live);

    m_smokeCanvasEditAt = SecondsSince(m_smokeStart);
    m_smokeCanvasHeldBefore = m_engine.GetStats().heldTicks;
    LogCanvasEdit(live, edit, SecondsSince(started) * 1000.0);
}

void App::GiveSceneAVideo(int scene)
{
    const auto& performance = m_document.Get();
    const auto& graph = performance.scenes[static_cast<size_t>(scene)].graph;
    const bool sceneHasVideo = !model::VideoFilesOf(graph).empty();
    const bool showHasVideo = !performance.VideoFiles().empty();
    if (sceneHasVideo || !showHasVideo)
        return;

    auto edited = performance;
    model::AssignVideo(edited, scene, edited.VideoFiles().front());
    Edit(std::move(edited), "Assign Video", {});
}

auto App::AddContrastMidChain(int live) -> CanvasEdit
{
    const Graph& graph = m_document.Get().scenes[static_cast<size_t>(live)].graph;
    const auto wire = FirstWire(graph, [&](const Wire& w) {
        return IsEffectNode(graph, w.fromNode) && IsEffectNode(graph, w.toNode);
    });
    if (!wire)
        return {};

    const auto addContrast = [&](Graph& g) {
        const auto* to = g.Find(wire->toNode);
        const std::string id = model::AddNode(g, NodeType::Contrast, to->x, to->y + 120.0f);
        model::ParamsOf<model::ContrastParams>(*g.Find(id)).contrast = 1.6f;
        model::Connect(g, wire->fromNode, id, 0);
        model::Connect(g, id, wire->toNode, wire->toInput, wire->textureName);
    };

    return {
        .what = "added a Contrast node between " + wire->fromNode + " and " + wire->toNode,
        .errors = EditGraph(live, addContrast, "Add Contrast", {}),
    };
}

auto App::RewireVideoBeforeComposite(int live) -> CanvasEdit
{
    const Graph& graph = m_document.Get().scenes[static_cast<size_t>(live)].graph;
    auto wire = FirstWireIntoPreset(graph, PresetLayer::OnTop);
    if (!wire)
        wire = FirstWireIntoPreset(graph, PresetLayer::Feedback);
    if (!wire)
        return {};

    const auto rewire = [&](Graph& g) {
        model::Disconnect(g, wire->toNode, wire->toInput);
        model::Connect(g, wire->fromNode, wire->toNode,
                       static_cast<int>(PresetLayer::BeforeComposite));
    };

    return {
        .what = "rewired " + wire->fromNode + " from input " + std::to_string(wire->toInput) +
                " to before composite",
        .errors = EditGraph(live, rewire, "Rewire", {}),
    };
}

auto App::WireChainIntoTexture(int live) -> CanvasEdit
{
    const Graph& graph = m_document.Get().scenes[static_cast<size_t>(live)].graph;
    for (const auto& node : graph.nodes)
    {
        if (node.type != NodeType::MilkdropPreset)
            continue;

        const auto& path = model::ParamsOf<model::MilkdropPresetParams>(node).path;
        const auto textures = library::PresetTextures(path);
        const auto chain = FirstWire(graph, [&](const Wire& w) {
            return w.toNode == node.id && IsEffectNode(graph, w.fromNode);
        });
        if (textures.empty() || !chain)
            continue;

        const std::string preset = node.id;
        const auto connect = [&](Graph& g) {
            model::Connect(g, chain->fromNode, preset, static_cast<int>(PresetLayer::Texture),
                           textures.front());
        };
        return {
            .what =
                "wired " + chain->fromNode + " into " + preset + "'s texture " + textures.front(),
            .errors = EditGraph(live, connect, "Connect Texture", {}),
        };
    }
    return {};
}

auto App::DeleteEffectAndBridge(int live) -> CanvasEdit
{
    // An effect with an effect upstream: remove it and wire its input to where it went.
    const Graph& graph = m_document.Get().scenes[static_cast<size_t>(live)].graph;
    for (const auto& node : graph.nodes)
    {
        const auto* upstream = model::IsEffect(node.type) ? graph.Upstream(node.id, 0) : nullptr;
        const bool effectAfterEffect = upstream != nullptr && model::IsEffect(upstream->type);
        if (!effectAfterEffect)
            continue;

        const std::vector<Wire> out = WiresOutOf(graph, node.id);
        const std::string id = node.id;
        const std::string from = upstream->id;
        const auto deleteAndBridge = [&](Graph& g) {
            model::RemoveNode(g, id);
            for (const auto& wire : out)
                model::Connect(g, from, wire.toNode, wire.toInput, wire.textureName);
        };
        return {
            .what = "deleted " + id + " and wired " + from + " past it",
            .errors = EditGraph(live, deleteAndBridge, "Delete Node", {}),
        };
    }
    return {};
}

void App::LogCanvasEdit(int live, const CanvasEdit& edit, double mainThreadMs)
{
    const bool refused = !edit.errors.empty();
    GV_LOG_INFO(kLogCategory, "smoke edit (canvas): scene %d: %s%s (%.2f ms on the main thread)",
                live, edit.what.c_str(), refused ? " - REFUSED" : "", mainThreadMs);

    for (const auto& error : edit.errors)
        GV_LOG_INFO(kLogCategory, "  refused: %s", error.message.c_str());

    if (refused)
        m_smokeCanvasRefusals++;
}

} // namespace gv::app
