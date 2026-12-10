// --smoke-edits and --smoke-layer: scripted edits during a smoke run (scenes, presets, the
// canvas, preset layers) that exercise the engine's live updates.

#include "app/App.hpp"

#include "common/log.hpp"
#include "library/PresetParsing.hpp"

namespace gv::app {

namespace {

/// Smoke edits: sets every Saturation node feeding the `item`-th preset of a preset switcher (both of its
/// classic look chains, so the scene stays classic-shaped).
void SetEntrySaturation(gv::model::Graph& graph, int item, float saturation)
{
    const auto selection = gv::engine::SelectionForItem(graph, item);
    if (selection.empty())
        return;
    const auto* preset = graph.Upstream(selection.begin()->first, selection.begin()->second);
    if (preset == nullptr)
        return;
    for (const auto& wire : graph.wires)
    {
        if (wire.toNode != preset->id)
            continue;
        for (auto* node = graph.Find(wire.fromNode); node != nullptr && gv::model::IsEffect(node->type);)
        {
            if (node->type == gv::model::NodeType::Saturation)
                gv::model::ParamsOf<gv::model::SaturationParams>(*node).saturation = saturation;
            const auto* up = graph.Upstream(node->id, 0);
            node = up != nullptr ? graph.Find(up->id) : nullptr;
        }
    }
}

} // namespace

void App::ApplySmokeLayer(gv::model::Performance& performance)
{
    using gv::model::PresetLayer;
    const std::string& layer = m_options.smokeLayer;
    const bool texture = layer == "texture" || layer.rfind("texture:", 0) == 0;
    if (!texture && layer != "before-composite" && layer != "on-top")
    {
        GV_LOG_ERROR(kLogCategory, "smoke: unknown --smoke-layer \"%s\" (before-composite, on-top, texture or texture:<name>)", layer.c_str());
        return;
    }
    for (auto& scene : performance.scenes)
    {
        auto& graph = scene.graph;
        for (auto& wire : graph.wires)
        {
            const auto* node = graph.Find(wire.toNode);
            if (node == nullptr || node->type != gv::model::NodeType::MilkdropPreset || wire.toInput != static_cast<int>(PresetLayer::Feedback))
                continue;
            if (!texture)
            {
                const auto input = layer == "on-top" ? PresetLayer::OnTop : PresetLayer::BeforeComposite;
                if (graph.WireInto(wire.toNode, static_cast<int>(input)) != nullptr)
                    continue; // that input is taken (the overlay)
                wire.toInput = static_cast<int>(input);
                GV_LOG_INFO(kLogCategory, "smoke layer: scene %s: video into %s", scene.id.c_str(), layer.c_str());
                continue;
            }
            std::string name = layer.size() > 8 ? layer.substr(8) : std::string();
            if (name.empty())
            {
                const auto textures = gv::library::PresetTextures(gv::model::ParamsOf<gv::model::MilkdropPresetParams>(*node).path);
                if (textures.empty())
                    continue;
                name = textures.front();
            }
            wire.toInput = static_cast<int>(PresetLayer::Texture);
            wire.textureName = name;
            GV_LOG_INFO(kLogCategory, "smoke layer: scene %s: video into texture \"%s\"", scene.id.c_str(), name.c_str());
        }
    }
}

void App::SmokeToggleTexture(double elapsed)
{
    using gv::model::PresetLayer;
    if (m_options.smokeCutSeconds <= 0)
        return;
    const double phase = std::fmod(elapsed, m_options.smokeCutSeconds) / m_options.smokeCutSeconds;
    const int step = static_cast<int>(elapsed / m_options.smokeCutSeconds) * 3 + (phase < 1.0 / 3 ? 0 : phase < 2.0 / 3 ? 1 : 2);
    if (step == m_smokeToggleStep || step % 3 == 0)
        return;
    m_smokeToggleStep = step;
    const int live = m_engine.LiveScene();
    if (live < 0)
        return;
    auto edited = m_document.Get();
    auto& scene = edited.scenes[static_cast<size_t>(live)];
    const bool detach = step % 3 == 1;
    for (auto& wire : scene.graph.wires)
    {
        const auto* to = scene.graph.Find(wire.toNode);
        if (to == nullptr || to->type != gv::model::NodeType::MilkdropPreset)
            continue; // switcher inputs use the same numbers
        if (detach && wire.toInput == static_cast<int>(PresetLayer::Texture))
        {
            m_smokeDetached[scene.id] = wire.textureName;
            wire.toInput = static_cast<int>(PresetLayer::Feedback);
            wire.textureName.clear();
            Edit(std::move(edited), "Smoke Layer", {});
            GV_LOG_INFO(kLogCategory, "smoke layer: scene %d: texture input detached", live);
            return;
        }
        if (!detach && wire.toInput == static_cast<int>(PresetLayer::Feedback) && m_smokeDetached.count(scene.id) > 0)
        {
            wire.toInput = static_cast<int>(PresetLayer::Texture);
            wire.textureName = m_smokeDetached[scene.id];
            m_smokeDetached.erase(scene.id);
            Edit(std::move(edited), "Smoke Layer", {});
            GV_LOG_INFO(kLogCategory, "smoke layer: scene %d: texture input attached again", live);
            return;
        }
    }
}

void App::SmokeCanvasEdit(int step, int live)
{
    using namespace gv::model;
    const auto started = Clock::now();
    m_selectedScene = live; // so the canvas draws the scene being edited
    if (step == 15 && VideoFilesOf(m_document.Get().scenes[static_cast<size_t>(live)].graph).empty() && !m_document.Get().VideoFiles().empty())
    {
        auto edited = m_document.Get();
        AssignVideo(edited, live, edited.VideoFiles().front());
        Edit(std::move(edited), "Assign Video", {});
    }
    const Graph& graph = m_document.Get().scenes[static_cast<size_t>(live)].graph;
    auto firstWire = [&](auto&& match) -> std::optional<Wire> {
        for (const auto& wire : graph.wires)
        {
            if (match(wire))
                return wire;
        }
        return std::nullopt;
    };
    auto isEffect = [&](const std::string& id) {
        const Node* node = graph.Find(id);
        return node != nullptr && IsEffect(node->type);
    };
    auto isPreset = [&](const std::string& id) {
        const Node* node = graph.Find(id);
        return node != nullptr && node->type == NodeType::MilkdropPreset;
    };
    std::string what = "nothing to do";
    std::vector<GraphError> errors;
    if (step == 15)
    {
        if (const auto wire = firstWire([&](const Wire& w) { return isEffect(w.fromNode) && isEffect(w.toNode); }))
        {
            what = "added a Contrast node between " + wire->fromNode + " and " + wire->toNode;
            errors = EditGraph(live, [&](Graph& g) {
                const Node* to = g.Find(wire->toNode);
                const std::string id = AddNode(g, NodeType::Contrast, to->x, to->y + 120.0f);
                ParamsOf<ContrastParams>(*g.Find(id)).contrast = 1.6f;
                Connect(g, wire->fromNode, id, 0);
                Connect(g, id, wire->toNode, wire->toInput, wire->textureName);
            }, "Add Contrast", {});
        }
    }
    else if (step == 16)
    {
        auto into = [&](PresetLayer layer) {
            return firstWire([&](const Wire& w) { return isPreset(w.toNode) && w.toInput == static_cast<int>(layer); });
        };
        auto wire = into(PresetLayer::OnTop);
        if (!wire)
            wire = into(PresetLayer::Feedback);
        if (wire)
        {
            what = "rewired " + wire->fromNode + " from input " + std::to_string(wire->toInput) + " to before composite";
            errors = EditGraph(live, [&](Graph& g) {
                Disconnect(g, wire->toNode, wire->toInput);
                Connect(g, wire->fromNode, wire->toNode, static_cast<int>(PresetLayer::BeforeComposite));
            }, "Rewire", {});
        }
    }
    else if (step == 17)
    {
        for (const auto& node : graph.nodes)
        {
            if (node.type != NodeType::MilkdropPreset)
                continue;
            const auto textures = gv::library::PresetTextures(ParamsOf<MilkdropPresetParams>(node).path);
            const auto chain = firstWire([&](const Wire& w) { return w.toNode == node.id && isEffect(w.fromNode); });
            if (textures.empty() || !chain)
                continue;
            what = "wired " + chain->fromNode + " into " + node.id + "'s texture " + textures.front();
            errors = EditGraph(live, [&](Graph& g) {
                Connect(g, chain->fromNode, node.id, static_cast<int>(PresetLayer::Texture), textures.front());
            }, "Connect Texture", {});
            break;
        }
    }
    else if (step == 18)
    {
        // An effect with an effect upstream: remove it and wire its input to where it went.
        for (const auto& node : graph.nodes)
        {
            const Node* upstream = IsEffect(node.type) ? graph.Upstream(node.id, 0) : nullptr;
            if (upstream == nullptr || !IsEffect(upstream->type))
                continue;
            std::vector<Wire> out;
            for (const auto& wire : graph.wires)
            {
                if (wire.fromNode == node.id)
                    out.push_back(wire);
            }
            const std::string id = node.id;
            const std::string from = upstream->id;
            what = "deleted " + id + " and wired " + from + " past it";
            errors = EditGraph(live, [&](Graph& g) {
                RemoveNode(g, id);
                for (const auto& wire : out)
                    Connect(g, from, wire.toNode, wire.toInput, wire.textureName);
            }, "Delete Node", {});
            break;
        }
    }
    m_smokeCanvasEditAt = std::chrono::duration<double>(Clock::now() - m_smokeStart).count();
    m_smokeCanvasHeldBefore = m_engine.GetStats().heldTicks;
    GV_LOG_INFO(kLogCategory, "smoke edit (canvas): scene %d: %s%s (%.2f ms on the main thread)", live, what.c_str(), errors.empty() ? "" : " - REFUSED",
                std::chrono::duration<double, std::milli>(Clock::now() - started).count());
    for (const auto& error : errors)
        GV_LOG_INFO(kLogCategory, "  refused: %s", error.message.c_str());
    if (!errors.empty())
        m_smokeCanvasRefusals++;
}

void App::SmokeEdits(double elapsed)
{
    const int step = static_cast<int>(elapsed) - 3;
    if (step < 0 || step == m_smokeEditStep)
        return;
    m_smokeEditStep = step;
    auto edited = m_document.Get();
    const int live = m_engine.LiveScene();
    const int count = static_cast<int>(edited.scenes.size());
    switch (step)
    {
        case 0:
            gv::model::MoveScene(edited, count - 1, 0);
            Edit(std::move(edited), "Move Scene", {});
            GV_LOG_INFO(kLogCategory, "smoke edit: moved the last scene to the top; live is now %d", m_engine.LiveScene());
            break;
        case 1:
            if (live >= 0)
            {
                const auto other = edited.scenes[static_cast<size_t>((live + 2) % count)].FirstPreset();
                gv::model::ReplacePreset(edited, live, 0, other);
                Edit(std::move(edited), "Change Preset", {});
                GV_LOG_INFO(kLogCategory, "smoke edit: changed the live scene's preset (scene %d)", live);
            }
            break;
        case 2:
            if (live >= 0)
            {
                auto& graph = edited.scenes[static_cast<size_t>(live)].graph;
                if (const auto files = edited.VideoFiles(); gv::model::VideoFilesOf(graph).empty() && !files.empty())
                    gv::model::AssignVideo(edited, live, files.front());
                for (auto& node : graph.nodes)
                {
                    if (node.type == gv::model::NodeType::Opacity)
                        gv::model::ParamsOf<gv::model::OpacityParams>(node).opacity = 0.3f;
                }
                Edit(std::move(edited), "Change Opacity", {});
                GV_LOG_INFO(kLogCategory, "smoke edit: changed the live scene's opacity");
            }
            break;
        case 3:
            if (live >= 0)
            {
                gv::model::DeleteScene(edited, live);
                Edit(std::move(edited), "Delete Scene", {});
                GV_LOG_INFO(kLogCategory, "smoke edit: deleted the live scene; live is now %d (its instance keeps rendering)", m_engine.LiveScene());
            }
            break;
        case 4:
            while (m_document.CanUndo())
                Undo();
            GV_LOG_INFO(kLogCategory, "smoke edit: undid everything; %zu scenes, dirty=%d", m_document.Get().scenes.size(), m_document.IsDirty());
            break;
        case 5:
        case 7:
        {
            // Preset switcher jumps: into a scene switching presets at its third entry, then within it to
            // the second (with that entry's look changed while live).
            const auto playlist = std::find_if(edited.scenes.begin(), edited.scenes.end(), [](const auto& s) { return s.SwitchesEntries() && s.entries.size() >= 3; });
            if (playlist == edited.scenes.end())
                break;
            const int scene = static_cast<int>(playlist - edited.scenes.begin());
            if (step == 5)
            {
                TriggerItem(scene, 2);
                m_selectedScene = scene;
                GV_LOG_INFO(kLogCategory, "smoke edit: jumped into scene %d at preset 3", scene);
            }
            else
            {
                GV_LOG_INFO(kLogCategory, "smoke edit: scene %d live=%d on preset %d", scene, m_engine.LiveScene(), m_engine.Scene(scene).playlistItem + 1);
                SetEntrySaturation(playlist->graph, 1, 0.f);
                Edit(std::move(edited), "Change Saturation", {});
                TriggerItem(scene, 1);
                GV_LOG_INFO(kLogCategory, "smoke edit: jumped within scene %d to preset 2 (black and white)", scene);
            }
            break;
        }
        case 11:
            // Dropping a preset on the preview: replaces the preset entry on screen in the live scene.
            if (live >= 0 && edited.scenes[static_cast<size_t>(live)].SwitchesEntries())
            {
                const auto preset = edited.scenes[0].FirstPreset();
                const int item = gv::model::ReplacePreset(edited, live, m_engine.LiveItem(), preset);
                Edit(std::move(edited), "Replace Switcher Preset", {});
                if (item > 0)
                    TriggerItem(live, item);
                GV_LOG_INFO(kLogCategory, "smoke edit: replaced preset %d of live scene %d with %s", item + 1, live, preset.filename().c_str());
            }
            break;
        case 15:
        case 16:
        case 17:
        case 18:
            if (live >= 0)
                SmokeCanvasEdit(step, live);
            break;
        case 19:
            while (m_document.CanUndo())
                Undo();
            GV_LOG_INFO(kLogCategory, "smoke edit: undid the canvas edits too; %zu scenes, dirty=%d", m_document.Get().scenes.size(), m_document.IsDirty());
            break;
        case 9:
        case 13:
            for (int scene = 0; scene < static_cast<int>(edited.scenes.size()); ++scene)
            {
                if (edited.scenes[static_cast<size_t>(scene)].SwitchesEntries())
                    GV_LOG_INFO(kLogCategory, "smoke edit: scene %d live=%d on preset %d", scene, m_engine.LiveScene(), m_engine.Scene(scene).playlistItem + 1);
            }
            break;
        default:
            break;
    }
}

} // namespace gv::app
