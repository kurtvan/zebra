// --smoke-edits and --smoke-layer: scripted edits during a smoke run (scenes, presets, preset
// layers) that exercise the engine's live updates. The canvas's edits are in AppSmokeCanvas.cpp.

#include "app/App.hpp"

#include "common/log.hpp"
#include "library/PresetParsing.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace gv::app {

namespace {

using model::PresetLayer;

constexpr double kSmokeDragStart = 26.0; //!< Smoke seconds the scripted slider drag runs between.
constexpr double kSmokeDragEnd = 29.0;

/// Sets every Saturation node in the chain of effects that ends at `firstNode`.
void SetChainSaturation(model::Graph& graph, const std::string& firstNode, float saturation)
{
    auto* node = graph.Find(firstNode);
    while (node != nullptr && model::IsEffect(node->type))
    {
        if (node->type == model::NodeType::Saturation)
            model::ParamsOf<model::SaturationParams>(*node).saturation = saturation;

        const auto* upstream = graph.Upstream(node->id, 0);
        node = upstream != nullptr ? graph.Find(upstream->id) : nullptr;
    }
}

/// Sets every Saturation node feeding the `item`-th preset of a preset switcher (both of its
/// classic look chains, so the scene stays classic-shaped).
void SetEntrySaturation(model::Graph& graph, int item, float saturation)
{
    const auto selection = engine::SelectionForItem(graph, item);
    if (selection.empty())
        return;

    const auto& [switcherId, selected] = *selection.begin();
    const auto* preset = graph.Upstream(switcherId, selected.input);
    if (preset == nullptr)
        return;

    for (const auto& wire : graph.wires)
    {
        if (wire.toNode == preset->id)
            SetChainSaturation(graph, wire.fromNode, saturation);
    }
}

/// The first wire into a preset's `layer` input (switcher inputs use the same numbers, so the
/// node is checked too).
auto FirstWireIntoPreset(model::Graph& graph, PresetLayer layer) -> model::Wire*
{
    for (auto& wire : graph.wires)
    {
        const auto* to = graph.Find(wire.toNode);
        const bool intoPreset = to != nullptr && to->type == model::NodeType::MilkdropPreset;
        if (intoPreset && wire.toInput == static_cast<int>(layer))
            return &wire;
    }
    return nullptr;
}

/// Which third of which cut `elapsed` falls in, counted from the run's start: cut * 3 + third.
auto ThirdOfCutAt(double elapsed, double cutSeconds) -> int
{
    const int cut = static_cast<int>(elapsed / cutSeconds);
    const double phase = std::fmod(elapsed, cutSeconds) / cutSeconds;

    if (phase < 1.0 / 3)
        return cut * 3;
    if (phase < 2.0 / 3)
        return cut * 3 + 1;
    return cut * 3 + 2;
}

auto IsTextureLayer(const std::string& layer) -> bool
{
    return layer == "texture" || layer.rfind("texture:", 0) == 0;
}

/// --smoke-layer before-composite or on-top: moves a feedback wire into that input, unless
/// something is wired there already (the overlay).
void MoveVideoToLayerInput(model::Scene& scene, model::Wire& wire, const std::string& layer)
{
    const auto input = layer == "on-top" ? PresetLayer::OnTop : PresetLayer::BeforeComposite;
    const bool inputTaken = scene.graph.WireInto(wire.toNode, static_cast<int>(input)) != nullptr;
    if (inputTaken)
        return;

    wire.toInput = static_cast<int>(input);
    GV_LOG_INFO(kLogCategory, "smoke layer: scene %s: video into %s", scene.id.c_str(),
                layer.c_str());
}

/// --smoke-layer texture or texture:<name>: moves a feedback wire into the preset's named
/// texture, or its first one.
void MoveVideoToTexture(model::Scene& scene, model::Wire& wire, const std::string& layer)
{
    std::string name = layer.size() > 8 ? layer.substr(8) : std::string();
    if (name.empty())
    {
        const auto& preset = *scene.graph.Find(wire.toNode);
        const auto& path = model::ParamsOf<model::MilkdropPresetParams>(preset).path;
        const auto textures = library::PresetTextures(path);
        if (textures.empty())
            return;

        name = textures.front();
    }

    wire.toInput = static_cast<int>(PresetLayer::Texture);
    wire.textureName = name;
    GV_LOG_INFO(kLogCategory, "smoke layer: scene %s: video into texture \"%s\"", scene.id.c_str(),
                name.c_str());
}

/// Moves each of the scene's feedback videos into the `layer` input.
void MoveFeedbackVideos(model::Scene& scene, const std::string& layer)
{
    for (auto& wire : scene.graph.wires)
    {
        const auto* node = scene.graph.Find(wire.toNode);
        const bool intoPreset = node != nullptr && node->type == model::NodeType::MilkdropPreset;
        const bool isFeedback = wire.toInput == static_cast<int>(PresetLayer::Feedback);
        if (!intoPreset || !isFeedback)
            continue;

        if (IsTextureLayer(layer))
            MoveVideoToTexture(scene, wire, layer);
        else
            MoveVideoToLayerInput(scene, wire, layer);
    }
}

/// The first setting on `graph` a slider moves: its node's id and index in ParamsFor.
auto FindSliderSetting(const model::Graph& graph) -> std::optional<std::pair<std::string, int>>
{
    for (const auto& node : graph.nodes)
    {
        const auto params = model::ParamsFor(node);

        for (size_t i = 0; i < params.size(); ++i)
        {
            const auto& param = params[i];
            const bool slider = param.kind == model::ParamKind::Slider && !param.lost &&
                                !param.integer && param.set != nullptr;
            if (slider)
                return std::pair{node.id, static_cast<int>(i)};
        }
    }
    return std::nullopt;
}

} // namespace

void App::ApplySmokeLayer(model::Performance& performance)
{
    const std::string& layer = m_options.smokeLayer;
    const bool known = IsTextureLayer(layer) || layer == "before-composite" || layer == "on-top";
    if (!known)
    {
        GV_LOG_ERROR(kLogCategory,
                     "smoke: unknown --smoke-layer \"%s\" "
                     "(before-composite, on-top, texture or texture:<name>)",
                     layer.c_str());
        return;
    }

    for (auto& scene : performance.scenes)
        MoveFeedbackVideos(scene, layer);
}

void App::SmokeToggleTexture(double elapsed)
{
    if (m_options.smokeCutSeconds <= 0)
        return;

    const int step = ThirdOfCutAt(elapsed, m_options.smokeCutSeconds);
    const bool alreadyDone = step == m_smokeToggleStep;
    const bool cutJustStarted = step % 3 == 0;
    if (alreadyDone || cutJustStarted)
        return;

    m_smokeToggleStep = step;
    const int live = m_engine.LiveScene();
    if (live < 0)
        return;

    const bool detach = step % 3 == 1;
    if (detach)
        DetachLiveTexture(live);
    else
        AttachLiveTextureAgain(live);
}

void App::DetachLiveTexture(int live)
{
    auto edited = m_document.Get();
    auto& scene = edited.scenes[static_cast<size_t>(live)];
    auto* wire = FirstWireIntoPreset(scene.graph, PresetLayer::Texture);
    if (wire == nullptr)
        return;

    m_smokeDetached[scene.id] = wire->textureName;
    wire->toInput = static_cast<int>(PresetLayer::Feedback);
    wire->textureName.clear();

    Edit(std::move(edited), "Smoke Layer", {});
    GV_LOG_INFO(kLogCategory, "smoke layer: scene %d: texture input detached", live);
}

void App::AttachLiveTextureAgain(int live)
{
    auto edited = m_document.Get();
    auto& scene = edited.scenes[static_cast<size_t>(live)];
    const bool wasDetached = m_smokeDetached.count(scene.id) > 0;
    auto* wire = FirstWireIntoPreset(scene.graph, PresetLayer::Feedback);
    if (!wasDetached || wire == nullptr)
        return;

    wire->toInput = static_cast<int>(PresetLayer::Texture);
    wire->textureName = m_smokeDetached[scene.id];
    m_smokeDetached.erase(scene.id);

    Edit(std::move(edited), "Smoke Layer", {});
    GV_LOG_INFO(kLogCategory, "smoke layer: scene %d: texture input attached again", live);
}

void App::SmokeEdits(double elapsed)
{
    const int step = static_cast<int>(elapsed) - 3;
    const bool waiting = step < 0 || step == m_smokeEditStep;
    if (waiting)
        return;

    m_smokeEditStep = step;
    const int live = m_engine.LiveScene();
    const bool sceneIsLive = live >= 0;
    switch (step)
    {
        case 0:
            return SmokeMoveLastSceneToTop();
        case 1:
            if (sceneIsLive)
                SmokeChangeLivePreset(live);
            return;
        case 2:
            if (sceneIsLive)
                SmokeChangeLiveOpacity(live);
            return;
        case 3:
            if (sceneIsLive)
                SmokeDeleteLiveScene(live);
            return;
        case 4:
            return SmokeUndoEverything("undid everything");
        case 5:
        case 7:
            return SmokeJumpIntoSwitcher(step);
        case 9:
        case 13:
            return LogSwitcherPositions();
        case 11:
            if (sceneIsLive)
                SmokeReplaceLiveSwitcherPreset(live);
            return;
        case 15:
        case 16:
        case 17:
        case 18:
            if (sceneIsLive)
                SmokeCanvasEdit(step, live);
            return;
        case 19:
            return SmokeUndoEverything("undid the canvas edits too");
        default:
            return;
    }
}

void App::SmokeMoveLastSceneToTop()
{
    auto edited = m_document.Get();
    const int count = static_cast<int>(edited.scenes.size());

    model::MoveScene(edited, count - 1, 0);
    Edit(std::move(edited), "Move Scene", {});

    GV_LOG_INFO(kLogCategory, "smoke edit: moved the last scene to the top; live is now %d",
                m_engine.LiveScene());
}

void App::SmokeChangeLivePreset(int live)
{
    auto edited = m_document.Get();
    const int count = static_cast<int>(edited.scenes.size());
    const auto other = edited.scenes[static_cast<size_t>((live + 2) % count)].FirstPreset();

    model::ReplacePreset(edited, live, 0, other);
    Edit(std::move(edited), "Change Preset", {});

    GV_LOG_INFO(kLogCategory, "smoke edit: changed the live scene's preset (scene %d)", live);
}

void App::SmokeChangeLiveOpacity(int live)
{
    auto edited = m_document.Get();
    auto& graph = edited.scenes[static_cast<size_t>(live)].graph;
    const auto files = edited.VideoFiles();
    const bool needsVideo = model::VideoFilesOf(graph).empty() && !files.empty();
    if (needsVideo)
        model::AssignVideo(edited, live, files.front());

    for (auto& node : graph.nodes)
    {
        if (node.type == model::NodeType::Opacity)
            model::ParamsOf<model::OpacityParams>(node).opacity = 0.3f;
    }
    Edit(std::move(edited), "Change Opacity", {});

    GV_LOG_INFO(kLogCategory, "smoke edit: changed the live scene's opacity");
}

void App::SmokeDeleteLiveScene(int live)
{
    auto edited = m_document.Get();
    model::DeleteScene(edited, live);
    Edit(std::move(edited), "Delete Scene", {});

    GV_LOG_INFO(kLogCategory,
                "smoke edit: deleted the live scene; live is now %d (its instance keeps rendering)",
                m_engine.LiveScene());
}

void App::SmokeUndoEverything(const char* what)
{
    while (m_document.CanUndo())
        Undo();

    GV_LOG_INFO(kLogCategory, "smoke edit: %s; %zu scenes, dirty=%d", what,
                m_document.Get().scenes.size(), m_document.IsDirty());
}

void App::SmokeJumpIntoSwitcher(int step)
{
    auto edited = m_document.Get();
    auto& scenes = edited.scenes;
    const auto switchesThreePresets = [](const model::Scene& scene) {
        return scene.SwitchesEntries() && scene.entries.size() >= 3;
    };
    const auto playlist = std::find_if(scenes.begin(), scenes.end(), switchesThreePresets);
    if (playlist == scenes.end())
        return;

    const int scene = static_cast<int>(playlist - scenes.begin());
    if (step == 5)
    {
        TriggerItem(scene, 2);
        m_selectedScene = scene;
        GV_LOG_INFO(kLogCategory, "smoke edit: jumped into scene %d at preset 3", scene);
        return;
    }

    GV_LOG_INFO(kLogCategory, "smoke edit: scene %d live=%d on preset %d", scene,
                m_engine.LiveScene(), m_engine.Scene(scene).playlistItem + 1);
    SetEntrySaturation(playlist->graph, 1, 0.f);
    Edit(std::move(edited), "Change Saturation", {});
    TriggerItem(scene, 1);
    GV_LOG_INFO(kLogCategory, "smoke edit: jumped within scene %d to preset 2 (black and white)",
                scene);
}

void App::SmokeReplaceLiveSwitcherPreset(int live)
{
    auto edited = m_document.Get();
    const bool liveSwitchesPresets = edited.scenes[static_cast<size_t>(live)].SwitchesEntries();
    if (!liveSwitchesPresets)
        return;

    const auto preset = edited.scenes[0].FirstPreset();
    const int item = model::ReplacePreset(edited, live, m_engine.LiveItem(), preset);
    Edit(std::move(edited), "Replace Switcher Preset", {});
    if (item > 0)
        TriggerItem(live, item);

    GV_LOG_INFO(kLogCategory, "smoke edit: replaced preset %d of live scene %d with %s", item + 1,
                live, preset.filename().c_str());
}

void App::LogSwitcherPositions()
{
    const auto& scenes = m_document.Get().scenes;
    for (int scene = 0; scene < static_cast<int>(scenes.size()); ++scene)
    {
        if (!scenes[static_cast<size_t>(scene)].SwitchesEntries())
            continue;

        GV_LOG_INFO(kLogCategory, "smoke edit: scene %d live=%d on preset %d", scene,
                    m_engine.LiveScene(), m_engine.Scene(scene).playlistItem + 1);
    }
}

void App::SmokeHoldInputWhenDue(double elapsed)
{
    const int live = m_engine.LiveScene();
    const bool due = m_options.smokeHoldInput > 0 && !m_smokeHeldInput && elapsed >= 1.0;
    if (!due || live < 0)
        return;

    m_smokeHeldInput = true;
    const auto& nodes = m_document.Get().scenes[static_cast<size_t>(live)].graph.nodes;
    const auto isSwitcher = [](const model::Node& node) {
        return node.type == model::NodeType::Switcher;
    };
    const auto switcher = std::ranges::find_if(nodes, isSwitcher);
    if (switcher != nodes.end())
        ToggleSwitcherHold(live, switcher->id, m_options.smokeHoldInput - 1);
}

void App::SmokeDragSliderWhenDue(double elapsed)
{
    const bool dragging = elapsed >= kSmokeDragStart && elapsed < kSmokeDragEnd;
    const int live = m_engine.LiveScene();

    if (dragging && live >= 0)
        return SmokeDragSliderFrame(live, elapsed);

    const bool dragEnded = m_smokeDragFrames > 0 && !dragging;
    if (!dragEnded)
        return;

    EndEdit();
    GV_LOG_INFO(kLogCategory, "smoke edit: dragged a slider for %d frames", m_smokeDragFrames);
    m_smokeDragFrames = -m_smokeDragFrames; // logged once
}

void App::SmokeDragSliderFrame(int live, double elapsed)
{
    const auto& graph = m_document.Get().scenes[static_cast<size_t>(live)].graph;
    const auto setting = FindSliderSetting(graph);
    if (!setting)
        return;

    const auto& [nodeId, index] = *setting;
    const double along = std::fmod(elapsed - kSmokeDragStart, 1.0);
    const auto change = [&, nodeId = nodeId, index = index](model::Graph& edited) {
        auto* node = edited.Find(nodeId);
        const auto& param = model::ParamsFor(*node)[static_cast<size_t>(index)];
        param.set(*node, param, param.low + static_cast<float>(along) * (param.high - param.low));
    };

    EditGraph(live, change, "Drag Slider", "smoke-drag:" + nodeId);
    ++m_smokeDragFrames;
}

} // namespace gv::app
