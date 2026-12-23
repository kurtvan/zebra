// Compiles a scene's graph (CompileProgram) and flattens it into what a lane draws (LanePlanOf),
// plus the helpers that ask what a scene's first entry shows (Playable, NeedsNewInstances).

#include "engine/RenderPlan.hpp"

#include "model/Groups.hpp"
#include "model/nodes/IsfShaderNode.hpp"

#include <algorithm>
#include <iterator>
#include <set>
#include <tuple>

namespace gv::engine {

using model::Graph;
using model::Node;
using model::NodeType;

namespace {

/// The input a switcher passes: the selected one if it's wired, else its first wired input. -1 if none is.
auto PassingInput(const Graph& graph, const Node& switcher, const SwitcherSelection& selection) -> int
{
    const int count = model::ParamsOf<model::SwitcherParams>(switcher).inputCount;
    if (auto it = selection.find(switcher.id); it != selection.end() && graph.WireInto(switcher.id, it->second) != nullptr)
        return it->second;
    for (int i = 0; i < count; ++i)
    {
        if (graph.WireInto(switcher.id, i) != nullptr)
            return i;
    }
    return -1;
}

/// Follows switchers to the node that actually feeds them.
auto ThroughSwitchers(const Graph& graph, const Node* node, const SwitcherSelection& selection) -> const Node*
{
    for (int steps = 0; node != nullptr && node->type == NodeType::Switcher && steps <= static_cast<int>(graph.nodes.size()); ++steps)
    {
        const int input = PassingInput(graph, *node, selection);
        node = input >= 0 ? graph.Upstream(node->id, input) : nullptr;
    }
    return node;
}

/// The Draw field or Raymarch, the nodes whose settings its field reads, and what's wired into them: all a
/// FieldStep needs to redo its numbers each frame.
auto FieldGraph(const Graph& graph, const Node& draw, const field::FieldProgram& program) -> Graph
{
    std::set<std::string> seen{draw.id};
    for (const auto& source : program.uniforms)
        seen.insert(source.node);

    Graph part;
    std::set<std::string> kept = seen;
    for (const auto& wire : graph.wires)
    {
        const Node* from = graph.Find(wire.fromNode);
        const bool movesSetting =
            seen.contains(wire.toNode) && from != nullptr &&
            model::OutputKind(*from, wire.fromOutput) == model::PortKind::Number;
        if (!movesSetting)
            continue;

        part.wires.push_back(wire);
        kept.insert(wire.fromNode);
    }

    std::ranges::copy_if(graph.nodes, std::back_inserter(part.nodes),
                         [&](const Node& node) { return kept.contains(node.id); });
    return part;
}

/// Draw field or Raymarch `node`'s step, or nullopt while no field is wired into it (it draws nothing, like an
/// unfinished chain).
auto FieldStepOf(const Graph& graph, const Node& node) -> std::optional<FieldStep>
{
    const model::Wire* wire = graph.WireInto(node.id, 0);
    if (wire == nullptr)
        return std::nullopt;

    auto program = field::Compile(graph, wire->fromNode, wire->fromOutput);
    if (!program.error.empty())
        return std::nullopt;

    FieldStep step{.node = node.id,
                   .function = field::FunctionGlsl(program, "gvField"),
                   .graph = FieldGraph(graph, node, program)};

    if (node.type == NodeType::Raymarch)
        step.terrain = model::ParamsOf<model::RaymarchParams>(node);
    else
        step.look = model::ParamsOf<model::DrawFieldParams>(node);
    std::ranges::sort(step.look.stops, {}, &model::ColourStop::at);

    const model::IsfResolution resolution =
        step.terrain ? step.terrain->resolution : step.look.resolution;
    step.uniforms = field::UniformValues(program, graph, {});
    step.divisor = model::IsfDivisor(resolution);
    step.modulated = std::ranges::any_of(step.graph.nodes, [&](const Node& seen) {
        return !model::WiredParams(step.graph, seen).empty();
    });
    step.program = std::move(program);
    return step;
}

/// A modulated Draw field's window and range, or Raymarch's settings, and their field's, moved by this frame's
/// `signals`.
void ModulateField(FieldStep& step, const model::SignalValues& signals)
{
    const Node* node = step.graph.Find(step.node);
    if (node == nullptr)
        return;
    step.uniforms = field::UniformValues(step.program, step.graph, signals);
    if (step.terrain)
    {
        step.terrain = model::ParamsOf<model::RaymarchParams>(model::ModulatedNode(step.graph, *node, signals));
        return;
    }
    auto look = model::ParamsOf<model::DrawFieldParams>(model::ModulatedNode(step.graph, *node, signals));
    look.stops = std::move(step.look.stops); // already in order; not params
    step.look = std::move(look);
}

/// What a pass needs of a node a Number wire moves: its id, type, settings and depths, not its
/// place on the canvas (PassModulation::node).
auto ModulatedCopy(const Node& node) -> Node
{
    return {node.id, node.type, 0.f, 0.f, true, node.params, node.depths};
}

void AddFieldStep(std::vector<VideoStep>& steps, const Graph& graph, const Node& node)
{
    auto field = FieldStepOf(graph, node);

    if (field)
        steps.push_back({.field = std::move(field)});
}

void AddCameraStep(std::vector<VideoStep>& steps, const Graph& graph, const Node& node)
{
    const auto& params = model::ParamsOf<model::CameraParams>(node);
    CameraStep camera{node.id, scene3d::CameraGraph(graph, node), scene3d::SceneOf(graph, node),
                      model::IsfDivisor(params.resolution)};

    camera.modulated = std::ranges::any_of(camera.graph.nodes, [&](const Node& seen) {
        return !model::WiredParams(camera.graph, seen).empty();
    });
    steps.push_back({.camera = std::move(camera)});
}

/// An ISF shader whose file is missing, broken with no earlier version, or uses a feature that
/// can't run yet (model::IsfFileAt) is left out, so the video passes through it and it's never
/// compiled.
void AddIsfStep(std::vector<VideoStep>& steps, const Graph& graph, const Node& node)
{
    const auto& params = model::ParamsOf<model::IsfShaderParams>(node);
    auto file = model::IsfFileAt(params.path);
    const bool runnable = file.shader != nullptr && file.unsupported.empty();

    if (!runnable)
        return;

    IsfStep isf{node.id, params.path, std::move(file.shader), params.values,
                model::IsfDivisor(params.resolution)};
    steps.push_back({.isf = std::move(isf)});

    // Its wired params are recorded as an effect's are; Modulated() takes the uniforms' values
    // from the modulated copy.
    auto wired = model::WiredParams(graph, node);

    if (!wired.empty())
        steps.back().modulations.push_back({0, ModulatedCopy(node), std::move(wired)});
}

/// An Image is a step of its own: it starts the picture.
void AddImageStep(std::vector<VideoStep>& steps, const Node& node)
{
    const auto& params = model::ParamsOf<model::ImageParams>(node);
    steps.push_back({.image = ImageStep{node.id, params.path, params.fit}});
}

/// An effect joins the effects before it, in one pass.
void AddEffect(std::vector<VideoStep>& steps, const Graph& graph, const Node& node)
{
    const bool startsPass = steps.empty() || steps.back().isf || steps.back().camera ||
                            steps.back().field || steps.back().image;

    if (startsPass)
        steps.emplace_back();

    VideoStep& pass = steps.back();
    pass.effects.push_back(model::Def(node.type).pass(node));
    pass.effectNodes.push_back(node.id);

    PassModulation modulation{pass.effects.size() - 1, ModulatedCopy(node),
                              model::WiredParams(graph, node)};

    if (!modulation.signals.empty())
        pass.modulations.push_back(std::move(modulation));
}

/// Appends `node` to `steps`: an effect joins the effects before it; an ISF shader, a Camera, a
/// field picture or an Image is a step of its own.
void AddStep(std::vector<VideoStep>& steps, const Graph& graph, const Node& node)
{
    switch (node.type)
    {
        case NodeType::Camera:
            return AddCameraStep(steps, graph, node);
        case NodeType::DrawField:
        case NodeType::Raymarch:
            return AddFieldStep(steps, graph, node);
        case NodeType::IsfShader:
            return AddIsfStep(steps, graph, node);
        case NodeType::Image:
            return AddImageStep(steps, node);
        default:
            return AddEffect(steps, graph, node);
    }
}

/// A picture's path, walked back from the node feeding a preset input or the viewport.
struct Walked
{
    std::vector<VideoStep> steps;
    const Node* source{nullptr}; //!< The video source it starts at; null when a generator or a preset starts it.
    const Node* preset{nullptr}; //!< The preset whose finished frame it starts from, if one does.
};

/// Walks back from `node` through effects, ISF shaders and switchers (following each one's selected input) to
/// the video source, generator or preset the picture starts at. Nullopt: the chain is unfinished.
auto Walk(const Graph& graph, const Node* node, const SwitcherSelection& selection) -> std::optional<Walked>
{
    std::vector<const Node*> filters; // effects and ISF shaders, the last one first
    bool generator = false;
    for (int steps = 0; node != nullptr && steps <= static_cast<int>(graph.nodes.size()); ++steps)
    {
        if (model::MakesOwnPicture(*node))
        {
            filters.push_back(node);
            generator = true;
            break;
        }
        if (model::IsEffect(node->type) || node->type == NodeType::IsfShader)
        {
            filters.push_back(node);
            node = graph.Upstream(node->id, 0); // an ISF shader's other image inputs read black for now
        }
        else if (node->type == NodeType::Switcher)
        {
            node = ThroughSwitchers(graph, node, selection);
        }
        else
        {
            break;
        }
    }
    const bool preset = !generator && node != nullptr && node->type == NodeType::MilkdropPreset;
    if (!generator && !preset && (node == nullptr || node->type != NodeType::VideoSource))
        return std::nullopt; // an unfinished chain carries no picture
    Walked walked;
    walked.source = generator || preset ? nullptr : node;
    walked.preset = preset ? node : nullptr;
    std::for_each(filters.rbegin(), filters.rend(), [&](const Node* filter) { AddStep(walked.steps, graph, *filter); });
    return walked;
}

/// CompileProgram for a graph with no groups.
auto CompileFlatProgram(const Graph& graph, const SwitcherSelection& selection) -> RenderProgram
{
    RenderProgram program;
    const Node* viewport = graph.Viewport();
    if (viewport == nullptr)
        return program;
    auto viewed = Walk(graph, graph.Upstream(viewport->id, 0), selection);
    if (!viewed)
        return program;
    auto useSource = [&](const Node* source) {
        if (source != nullptr)
        {
            program.sourceNode = source->id;
            program.source = model::ParamsOf<model::VideoSourceParams>(*source).source;
        }
    };
    if (viewed->preset == nullptr)
    {
        // No preset: the picture goes straight onto the viewport.
        useSource(viewed->source);
        program.picture.emplace();
        program.picture->steps = std::move(viewed->steps);
        return program;
    }
    const Node* top = viewed->preset;

    // Every preset the viewport's reaches, compiled with the presets and sources feeding each of its inputs.
    struct Found
    {
        PresetStep step;
        std::vector<std::string> from;      // per input: the preset feeding it, or empty
        std::vector<const Node*> sources;   // per input: the video source it starts at, or null
    };
    std::map<std::string, Found> found; // by node id: the order ties are broken in
    std::vector<const Node*> queue{top};
    while (!queue.empty())
    {
        const Node* preset = queue.back();
        queue.pop_back();
        if (found.count(preset->id) != 0)
            continue;
        Found& compiled = found[preset->id];
        compiled.step.presetNode = preset->id;
        compiled.step.presetPath = model::ParamsOf<model::MilkdropPresetParams>(*preset).path;
        if (const model::Wire* audio = graph.WireInto(preset->id, model::kPresetAudioInput))
            compiled.step.audio = audio->fromNode;

        // Each wired picture input, in input order (texture inputs by name).
        std::vector<const model::Wire*> wires;
        for (const auto& wire : graph.wires)
        {
            if (wire.toNode == preset->id && wire.toInput != model::kPresetAudioInput)
                wires.push_back(&wire);
        }
        std::sort(wires.begin(), wires.end(), [](const model::Wire* a, const model::Wire* b) {
            return std::tie(a->toInput, a->textureName) < std::tie(b->toInput, b->textureName);
        });
        for (const model::Wire* wire : wires)
        {
            StepInput input;
            input.layer = static_cast<model::PresetLayer>(wire->toInput);
            input.textureName = wire->textureName;
            const Node* source = nullptr;
            auto walked = Walk(graph, graph.Find(wire->fromNode), selection);
            if (walked && walked->preset != nullptr)
            {
                // Another preset's frame, through the effects on its way here.
                input.feed = Feed::Step;
                input.video = std::move(walked->steps);
                queue.push_back(walked->preset);
            }
            else if (walked && (walked->source != nullptr || StartsPicture(walked->steps)))
            {
                // (A generator that can't run is left out of its steps: it feeds nothing, rather than the video.)
                input.feed = Feed::Video;
                input.video = std::move(walked->steps);
                source = walked->source;
            }
            compiled.from.push_back(input.feed == Feed::Step ? walked->preset->id : std::string());
            compiled.sources.push_back(source);
            compiled.step.inputs.push_back(std::move(input));
        }
    }

    // Upstream first: each time, the first preset by id whose feeding presets are all placed. The viewport's is
    // last, since every other one feeds it. One that never gets placed is on a loop.
    std::map<std::string, int> placed;
    while (placed.size() < found.size())
    {
        auto ready = std::find_if(found.begin(), found.end(), [&](const auto& entry) {
            return placed.count(entry.first) == 0 && std::all_of(entry.second.from.begin(), entry.second.from.end(), [&](const std::string& id) {
                       return id.empty() || placed.count(id) != 0;
                   });
        });
        if (ready == found.end())
        {
            const auto looped = std::find_if(found.begin(), found.end(), [&](const auto& entry) { return placed.count(entry.first) == 0; });
            const Node* node = graph.Find(looped->first);
            program = {};
            program.errors.push_back({node->id, model::Label(*node) + ": its picture comes back into its own inputs, making a loop. "
                                                                     "Loops of presets can't be drawn yet."});
            return program;
        }
        Found& compiled = ready->second;
        for (size_t i = 0; i < compiled.step.inputs.size(); ++i)
        {
            if (!compiled.from[i].empty())
                compiled.step.inputs[i].step = placed.at(compiled.from[i]);
            useSource(compiled.sources[i]);
        }
        placed[ready->first] = static_cast<int>(program.steps.size());
        program.steps.push_back(std::move(compiled.step));
    }
    program.after = std::move(viewed->steps);
    return program;
}

} // namespace

auto CompileProgram(const Graph& graph, const SwitcherSelection& selection) -> RenderProgram
{
    if (model::HasGroups(graph))
        return CompileFlatProgram(model::Flatten(graph), selection); // groups draw as their nodes

    return CompileFlatProgram(graph, selection);
}

auto AudioKey(const std::string& scene, const std::string& preset) -> std::string
{
    return scene + "/" + preset;
}

auto LanePlanOf(const RenderProgram& program, const std::string& scene) -> LanePlan
{
    LanePlan plan;
    plan.picture = program.ShowsPicture();
    if (program.picture)
        plan.branches.push_back(*program.picture);
    for (const PresetStep& step : program.steps)
    {
        LaneStep lane{step.presetNode, step.presetPath.string(), {}, {}, AudioKey(scene, step.presetNode)};
        for (const StepInput& input : step.inputs)
        {
            if (input.feed == Feed::Video)
                lane.branches.push_back({input.video, input.layer, input.textureName});
            else if (input.feed == Feed::Step)
                lane.feeds.push_back({input.layer, input.textureName, input.step, input.video});
        }
        plan.chain.push_back(std::move(lane));
    }
    if (!plan.chain.empty())
    {
        // The top preset is the plan's own; the chain is what's rendered before it.
        plan.branches = std::move(plan.chain.back().branches);
        plan.feeds = std::move(plan.chain.back().feeds);
        plan.audio = std::move(plan.chain.back().audio);
        plan.presetNode = std::move(plan.chain.back().presetNode);
        plan.chain.pop_back();
    }
    plan.after = program.after;
    return plan;
}

auto ProgramPresets(const model::Scene& scene, int item) -> std::vector<std::filesystem::path>
{
    std::vector<std::filesystem::path> paths;
    for (const PresetStep& step : CompileProgram(scene.graph, SelectionForItem(scene.graph, item)).steps)
        paths.push_back(step.presetPath);
    return paths;
}

auto Modulated(const std::vector<VideoStep>& steps, const model::SignalValues& signals, const model::SignalValues* previous)
    -> std::vector<VideoStep>
{
    std::vector<VideoStep> modulated = steps;
    for (auto& step : modulated)
    {
        if (step.camera && step.camera->modulated)
        {
            const CameraStep& camera = *step.camera;
            if (const Node* node = camera.graph.Find(camera.node))
                step.camera->scene = scene3d::SceneOf(camera.graph, *node, signals);
        }
        if (step.field && step.field->modulated)
            ModulateField(*step.field, signals);
        // One path for every modulated node: a modulated copy, rendered as the node itself would be. An effect
        // compiles it to its pass; an ISF shader's uniforms take its values. A preset's variables can come
        // from the same copy once they're params.
        for (const auto& modulation : step.modulations)
        {
            const Node node = model::ModulatedNode(modulation.node, modulation.signals, signals, previous);
            if (step.isf)
                step.isf->values = model::ParamsOf<model::IsfShaderParams>(node).values;
            else
                step.effects.at(modulation.effect) = model::Def(node.type).pass(node);
        }
    }
    return modulated;
}

auto StartsPicture(const std::vector<VideoStep>& steps) -> bool
{
    if (steps.empty())
        return false;

    const VideoStep& first = steps.front();
    const bool generator = first.isf && model::IsfImageInputs(*first.isf->shader).empty();

    return first.camera || first.field || first.image || generator;
}

auto HasModulations(const std::vector<VideoStep>& steps) -> bool
{
    return std::any_of(steps.begin(), steps.end(), [](const VideoStep& step) {
        return !step.modulations.empty() || (step.camera && step.camera->modulated) || (step.field && step.field->modulated);
    });
}

namespace {

/// True when the first entry of `scene` shows a picture with no preset on the viewport.
auto ShowsPictureAtFirstEntry(const model::Scene& scene) -> bool
{
    const SwitcherSelection firstEntry = SelectionForItem(scene.graph, 0);

    return CompileProgram(scene.graph, firstEntry).ShowsPicture();
}

} // namespace

auto Playable(const model::Scene& scene) -> bool
{
    if (scene.Missing(0))
        return false;

    const bool showsPreset = !scene.FirstPreset().empty();

    return showsPreset || ShowsPictureAtFirstEntry(scene);
}

auto NeedsNewInstances(const model::Scene& before, const model::Scene& after) -> bool
{
    const bool presetChanged = before.FirstPreset() != after.FirstPreset();

    if (presetChanged)
        return true;

    const bool chainChanged = ProgramPresets(before, 0) != ProgramPresets(after, 0);

    if (chainChanged)
        return true;

    // Same (or no) preset: a picture appearing or going away changes what kind of instance shows it.
    return ShowsPictureAtFirstEntry(before) != ShowsPictureAtFirstEntry(after);
}

auto SelectionForItem(const Graph& graph, int item) -> SwitcherSelection
{
    if (model::HasGroups(graph))
        return SelectionForItem(model::Flatten(graph), item); // a switcher may be inside a group

    const Node* top = model::ViewportStart(graph); // through the effects on its way to the viewport
    if (top == nullptr || top->type != NodeType::Switcher)
        return {};
    const int count = model::ParamsOf<model::SwitcherParams>(*top).inputCount;
    int wired = 0;
    for (int i = 0; i < count; ++i)
    {
        if (graph.WireInto(top->id, i) == nullptr)
            continue;
        if (wired++ == item)
            return {{top->id, i}};
    }
    return {};
}

} // namespace gv::engine
