// Compiles a scene's graph (CompileProgram) and flattens it into what a lane draws (LanePlanOf),
// plus the helpers that ask what a scene's first entry shows (Playable, NeedsNewInstances).

#include "engine/RenderPlan.hpp"

#include "engine/FieldTerrain.hpp"
#include "engine/MaterialPictures.hpp"
#include "engine/PicturePusher.hpp"
#include "model/Groups.hpp"
#include "model/MissingFiles.hpp"
#include "model/nodes/IsfShaderNode.hpp"

#include <algorithm>
#include <functional>
#include <iterator>
#include <ranges>
#include <set>
#include <tuple>

namespace gv::engine {

using model::Graph;
using model::Node;
using model::NodeType;

namespace {

/// The input a switcher passes: the selected one if it's wired, else the first wired one with all
/// its files, or just the first. -1 if none is wired.
auto PassingInput(const Graph& graph, const Node& switcher, const SwitcherSelection& selection)
    -> int
{
    const auto selected = selection.find(switcher.id);
    const bool isWired = selected != selection.end() &&
                         graph.WireInto(switcher.id, selected->second.input) != nullptr;

    if (isWired)
        return selected->second.input;

    const int count = model::ParamsOf<model::SwitcherParams>(switcher).inputCount;
    int firstWired = -1;

    for (int input = 0; input < count; ++input)
    {
        const Node* upstream = graph.Upstream(switcher.id, input);

        if (upstream == nullptr)
            continue;

        if (!model::DrawsFromMissingFile(graph, upstream->id))
            return input;

        if (firstWired < 0)
            firstWired = input;
    }

    return firstWired;
}

/// The input `switcher` still fades from, while it's wired and isn't the one passing. Else -1.
auto FadingOutInput(const Graph& graph, const Node& switcher, const SwitcherSelection& selection)
    -> int
{
    const auto selected = selection.find(switcher.id);
    const int from = selected != selection.end() ? selected->second.fadingOut : -1;
    const bool isWired = from >= 0 && graph.WireInto(switcher.id, from) != nullptr;
    const bool isOther = from != PassingInput(graph, switcher, selection);

    return isWired && isOther ? from : -1;
}

/// The node feeding the input `switcher` passes; null if none does.
auto PassingNode(const Graph& graph, const Node& switcher, const SwitcherSelection& selection)
    -> const Node*
{
    const int input = PassingInput(graph, switcher, selection);
    return input >= 0 ? graph.Upstream(switcher.id, input) : nullptr;
}

} // namespace

auto ImageBranches(const VideoStep& step) -> std::span<const ImageBranch>
{
    if (step.isf)
        return step.isf->images;

    if (step.blend)
        return step.blend->images;

    if (step.camera)
        return step.camera->images;

    return {};
}

auto ImageBranches(VideoStep& step) -> std::span<ImageBranch>
{
    if (step.isf)
        return step.isf->images;

    if (step.blend)
        return step.blend->images;

    if (step.camera)
        return step.camera->images;

    return {};
}

auto ThroughSwitchers(const Graph& graph, const Node* node, const SwitcherSelection& selection)
    -> const Node*
{
    for (size_t steps = 0; steps <= graph.nodes.size(); ++steps)
    {
        const bool isSwitcher = node != nullptr && node->type == NodeType::Switcher;

        if (!isSwitcher)
            return node;

        const int input = PassingInput(graph, *node, selection);
        node = input >= 0 ? graph.Upstream(node->id, input) : nullptr;
    }

    return nullptr; // switchers in a loop
}

namespace {

/// Adds the nodes whose settings `program` reads to `nodes`.
void AddNodesRead(std::set<std::string>& nodes, const field::FieldProgram& program)
{
    for (const auto& source : program.uniforms)
        nodes.insert(source.node);
}

/// The nodes `seen`, a node that draws fields and those whose settings the fields read, and what's
/// wired into them: all its step needs to redo its numbers each frame.
auto FieldGraph(const Graph& graph, const std::set<std::string>& seen) -> Graph
{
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

/// True if a Number wire moves a setting of one of `part`'s nodes (FieldGraph).
auto HasWiredSettings(const Graph& part) -> bool
{
    return std::ranges::any_of(
        part.nodes, [&](const Node& node) { return !model::WiredParams(part, node).empty(); });
}

/// Draw field or Raymarch `node`'s step, or nullopt while no field is wired into it (it draws
/// nothing, like an unfinished chain).
auto FieldStepOf(const Graph& graph, const Node& node) -> std::optional<FieldStep>
{
    const model::Wire* wire = graph.WireInto(node.id, 0);

    if (wire == nullptr)
        return std::nullopt;

    auto program = field::Compile(graph, wire->fromNode, wire->fromOutput);

    if (!program.error.empty())
        return std::nullopt;

    std::set<std::string> seen{node.id};
    AddNodesRead(seen, program);
    FieldStep step{.node = node.id, .graph = FieldGraph(graph, seen)};

    if (node.type == NodeType::Raymarch)
    {
        step.terrain = model::ParamsOf<model::RaymarchParams>(node);
        step.function = TerrainGlsl(program);
    }
    else
    {
        step.look = model::ParamsOf<model::DrawFieldParams>(node);
        step.function = field::FunctionGlsl(program, "gvField");
    }

    std::ranges::sort(step.look.stops, {}, &model::ColourStop::at);
    step.uniforms = field::UniformValues(program, graph, {});
    step.modulated = HasWiredSettings(step.graph);
    step.program = std::move(program);

    const model::IsfResolution resolution =
        step.terrain ? step.terrain->resolution : step.look.resolution;
    step.divisor = model::IsfDivisor(resolution);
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

/// The field wired into `node`'s input `input`; nullopt when none is, or it can't be compiled.
auto PushFieldInto(const Graph& graph, const Node& node, int input) -> std::optional<PushField>
{
    const model::Wire* wire = graph.WireInto(node.id, input);

    if (wire == nullptr)
        return std::nullopt;

    auto program = field::Compile(graph, wire->fromNode, wire->fromOutput);

    if (!program.error.empty())
        return std::nullopt;

    std::vector<float> numbers = field::UniformValues(program, graph, {});
    return PushField{std::move(program), std::move(numbers)};
}

/// A Push picture is a step of its own: the picture so far, pushed about.
void AddPushStep(std::vector<VideoStep>& steps, const Graph& graph, const Node& node)
{
    PushStep push{.node = node.id,
                  .settings = model::ParamsOf<model::PushPictureParams>(node),
                  .sideways = PushFieldInto(graph, node, model::kPushSidewaysInput),
                  .up = PushFieldInto(graph, node, model::kPushUpInput)};
    std::set<std::string> seen{node.id};

    if (push.sideways)
        AddNodesRead(seen, push.sideways->program);

    if (push.up)
        AddNodesRead(seen, push.up->program);

    push.function = PushGlsl(push.sideways, push.up);
    push.graph = FieldGraph(graph, seen);
    push.modulated = HasWiredSettings(push.graph);
    steps.push_back({.push = std::move(push)});
}

/// A modulated Push picture's settings, and its fields', moved by this frame's `signals`.
void ModulatePush(PushStep& push, const model::SignalValues& signals)
{
    const Node* node = push.graph.Find(push.node);

    if (node == nullptr)
        return;

    push.settings =
        model::ParamsOf<model::PushPictureParams>(model::ModulatedNode(push.graph, *node, signals));

    for (std::optional<PushField>* field : {&push.sideways, &push.up})
    {
        if (*field)
            (*field)->numbers = field::UniformValues((*field)->program, push.graph, signals);
    }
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

/// An ISF shader whose file is broken with no earlier version, or uses a feature that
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

/// A Text is a step of its own: it starts the picture. Its wired settings are redone as an ISF
/// shader's are (Modulated).
void AddTextStep(std::vector<VideoStep>& steps, const Graph& graph, const Node& node)
{
    steps.push_back({.text = TextStep{node.id, model::ParamsOf<model::TextParams>(node)}});
    auto wired = model::WiredParams(graph, node);

    if (!wired.empty())
        steps.back().modulations.push_back({0, ModulatedCopy(node), std::move(wired)});
}

/// A Place picture is a step of its own: the picture so far, placed on the frame.
void AddPlaceStep(std::vector<VideoStep>& steps, const Graph& graph, const Node& node)
{
    const auto& settings = model::ParamsOf<model::PlacePictureParams>(node);
    steps.push_back({.place = PlaceStep{node.id, settings}});
    auto wired = model::WiredParams(graph, node);

    if (!wired.empty())
        steps.back().modulations.push_back({0, ModulatedCopy(node), std::move(wired)});
}

/// True if `steps` end in a picture made to be laid over another: a Text, transparent around its
/// letters, a placed picture, transparent around it, a pushed one, which may be at its edges,
/// a Feedback, whose picture may have faded, effects that kept any of these, or a switcher's fade
/// from or to one.
auto EndsSeeThrough(const std::vector<VideoStep>& steps) -> bool
{
    if (steps.empty())
        return false;

    const VideoStep& last = steps.back();
    const bool isFade = last.blend && last.blend->isFade;
    const auto sideIsSeeThrough = [](const ImageBranch& side) {
        return EndsSeeThrough(side.steps);
    };

    return last.text || last.place || last.push || last.feedback || last.keepsAlpha ||
           (isFade && std::ranges::any_of(last.blend->images, sideIsSeeThrough));
}

/// An effect joins the effects before it, in one pass.
void AddEffect(std::vector<VideoStep>& steps, const Graph& graph, const Node& node)
{
    const bool startsPass = steps.empty() || steps.back().effects.empty();

    if (startsPass)
        steps.push_back({.keepsAlpha = EndsSeeThrough(steps)});

    VideoStep& pass = steps.back();
    pass.effects.push_back(model::Def(node.type).pass(node));
    pass.effectNodes.push_back(node.id);

    PassModulation modulation{pass.effects.size() - 1, ModulatedCopy(node),
                              model::WiredParams(graph, node)};

    if (!modulation.signals.empty())
        pass.modulations.push_back(std::move(modulation));
}

void AddBlendStep(std::vector<VideoStep>& steps, const Graph& graph, const Node& node)
{
    const auto& settings = model::ParamsOf<model::BlendParams>(node);
    steps.push_back({.blend = BlendStep{node.id, settings}});

    auto wired = model::WiredParams(graph, node);

    if (!wired.empty())
        steps.back().modulations.push_back({0, ModulatedCopy(node), std::move(wired)});
}

/// Appends `node` to `steps`: an effect joins the effects before it; an ISF shader, a Blend, a
/// Camera, a field picture, an Image, a Text, a Feedback, a Place picture or a Push picture is a
/// step of its own.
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
        case NodeType::Blend:
            return AddBlendStep(steps, graph, node);
        case NodeType::Text:
            return AddTextStep(steps, graph, node);
        case NodeType::PlacePicture:
            return AddPlaceStep(steps, graph, node);
        case NodeType::Feedback:
            steps.push_back({.feedback = FeedbackStep{node.id}});
            return;
        case NodeType::PushPicture:
            return AddPushStep(steps, graph, node);
        default:
            return AddEffect(steps, graph, node);
    }
}

/// A picture's path, walked back from the node feeding a preset input or the viewport.
struct Walked
{
    std::vector<VideoStep> steps;
    const Node* source{nullptr}; //!< The video source it starts at, if it starts at one.
    const Node* preset{nullptr}; //!< The preset whose finished frame it starts from, if one does.
    std::vector<const Node*> imagePresets{}; //!< The presets its steps' ImageBranches read.
    /// One of its steps' ImageBranches starts somewhere, even if nothing can be drawn there.
    bool isStarted{false};
};

/// A node a picture passes, or where a walk begins.
struct PathNode {
    const Node* node{nullptr};
    bool switched{false}; //!< A switcher further on may cut away from it.
    int imageInputs{0};   //!< The ImageBranches gone into on the way back to it.
};

auto Walk(const Graph& graph, PathNode from, const SwitcherSelection& selection)
    -> std::optional<Walked>;

auto StartsPath(const Graph& graph, const Node& node) -> bool
{
    // What a Feedback gives is an earlier frame's: what's wired into it has a path of its own.
    if (node.type == NodeType::Feedback)
        return graph.Upstream(node.id, 0) != nullptr;

    return model::MakesOwnPicture(node) || node.type == NodeType::MilkdropPreset ||
           node.type == NodeType::VideoSource;
}

/// The nodes a picture passes, the last first: effects, Place and Push pictures, ISF shaders and
/// Blends (followed through their first picture input), back to the node it starts at if the chain
/// is finished. Switchers are followed through their selected input; one that's fading starts the
/// picture itself.
auto NodesOnPath(const Graph& graph, PathNode at, const SwitcherSelection& selection)
    -> std::vector<PathNode>
{
    std::vector<PathNode> path;

    for (size_t steps = 0; at.node != nullptr && steps <= graph.nodes.size(); ++steps)
    {
        const bool isSwitcher = at.node->type == NodeType::Switcher;

        if (isSwitcher && FadingOutInput(graph, *at.node, selection) >= 0)
        {
            path.push_back(at);
            break;
        }

        if (isSwitcher)
        {
            at.node = PassingNode(graph, *at.node, selection);
            at.switched = true;
            continue;
        }

        const bool starts = StartsPath(graph, *at.node);
        const bool passes = model::ChangesPicture(at.node->type);

        if (starts || passes)
            path.push_back(at);

        if (starts || !passes)
            break;

        at.node = graph.Upstream(at.node->id, 0);
    }

    return path;
}

auto HasPicture(const std::optional<Walked>& path) -> bool
{
    return path &&
           (path->preset != nullptr || path->source != nullptr || StartsPicture(path->steps));
}

/// Gives `input` (a preset's or an ISF shader's) what feeds the picture of `path`.
template<typename Input>
void FeedInput(Input& input, const Walked& path)
{
    input.feed = path.preset != nullptr ? Feed::Step : Feed::Video;
    input.preset = path.preset != nullptr ? path.preset->id : "";
    input.source = path.source != nullptr ? path.source->id : "";
}

/// Gives `branch` the picture of `path`, if it has one, and `walked` the presets it reads.
void FeedImageBranch(ImageBranch& branch, std::optional<Walked> path, Walked& walked)
{
    walked.isStarted |= path.has_value();

    if (!HasPicture(path))
        return;

    FeedInput(branch, *path);
    branch.steps = std::move(path->steps);

    if (path->preset != nullptr)
        walked.imagePresets.push_back(path->preset);

    walked.imagePresets.insert(walked.imagePresets.end(), path->imagePresets.begin(),
                               path->imagePresets.end());
}

/// The names of the picture inputs of `step`, an ISF shader or a Blend, in order.
auto PictureInputNames(const VideoStep& step) -> std::vector<std::string>
{
    if (step.blend)
        return {"A", "B"};

    std::vector<std::string> names;

    for (const auto* input : model::IsfImageInputs(*step.isf->shader))
        names.push_back(input->name);

    return names;
}

/// Walks the path into each picture input of `node`, whose ISF or Blend step was just added to
/// `walked`, except its first when `firstIsFed`: that's the picture so far, or else it reads
/// transparent black. True if the step needs no picture before it: it has no picture inputs, or one
/// of these has a picture. A picture wired into several inputs is compiled once for each, so a long
/// run of nodes that each take the one before twice doubles the plan at every node.
auto AddImageBranches(Walked& walked,
                      const Graph& graph,
                      const SwitcherSelection& selection,
                      const PathNode& node,
                      bool firstIsFed) -> bool
{
    const auto inputs = PictureInputNames(walked.steps.back());
    std::vector<ImageBranch> images;
    bool anyFed = false;

    for (size_t i = firstIsFed ? 1 : 0; i < inputs.size(); ++i)
    {
        ImageBranch branch{.input = inputs[i]};

        if (i > 0)
        {
            const Node* upstream = graph.Upstream(node.node->id, static_cast<int>(i));
            const PathNode from{upstream, node.switched, node.imageInputs + 1};
            FeedImageBranch(branch, Walk(graph, from, selection), walked);
        }

        anyFed |= branch.feed != Feed::Nothing;
        images.push_back(std::move(branch));
    }

    VideoStep& step = walked.steps.back();

    if (step.blend)
        step.blend->images = std::move(images);
    else
        step.isf->images = std::move(images);

    return inputs.empty() || anyFed;
}

/// Walks the path of each picture on the objects of Camera `node`, whose step was just added to
/// `walked`.
void AddMaterialPictures(Walked& walked,
                         const Graph& graph,
                         const SwitcherSelection& selection,
                         const PathNode& node)
{
    CameraStep& camera = *walked.steps.back().camera;

    for (const std::string& picture : scene3d::PicturesOn(camera.scene))
    {
        ImageBranch branch{.input = picture};
        const PathNode from{graph.Find(picture), node.switched, node.imageInputs + 1};
        FeedImageBranch(branch, Walk(graph, from, selection), walked);
        camera.images.push_back(std::move(branch));
    }
}

/// The picture `input` of `switcher` feeds, as one side of its fade.
auto FadeBranch(Walked& walked,
                const Graph& graph,
                const SwitcherSelection& selection,
                const PathNode& switcher,
                int input) -> ImageBranch
{
    ImageBranch branch;
    const Node* upstream = graph.Upstream(switcher.node->id, input);
    FeedImageBranch(branch, Walk(graph, {upstream, true, switcher.imageInputs + 1}, selection),
                    walked);

    return branch;
}

/// A fading switcher starts the picture: both its inputs' pictures, mixed. False: neither has one.
auto AddFadeStep(Walked& walked,
                 const Graph& graph,
                 const SwitcherSelection& selection,
                 const PathNode& switcher) -> bool
{
    const int from = FadingOutInput(graph, *switcher.node, selection);
    const int to = PassingInput(graph, *switcher.node, selection);

    ImageBranch incoming = FadeBranch(walked, graph, selection, switcher, to);
    ImageBranch outgoing = FadeBranch(walked, graph, selection, switcher, from);
    const bool hasPicture = incoming.feed != Feed::Nothing || outgoing.feed != Feed::Nothing;

    if (hasPicture)
        walked.steps.push_back(
            {.blend = BlendStep{.node = switcher.node->id,
                                .settings = {.mode = model::BlendMode::Crossfade, .amount = 1.f},
                                .images = {std::move(outgoing), std::move(incoming)},
                                .isFade = true}});

    return hasPicture;
}

/// True for a node with nothing to draw from: its file is missing, or it's a preset node with no
/// preset chosen yet.
auto HasNothingToDraw(const Graph& graph, const Node& node) -> bool
{
    const bool isEmptyPreset = node.type == NodeType::MilkdropPreset &&
                               model::ParamsOf<model::MilkdropPresetParams>(node).path.empty();

    return isEmptyPreset || model::IsFileMissing(graph, node);
}

/// Compiles the one node `passed` onto `walked`'s steps. `hasPicture`: whether there's a picture
/// on the way so far. Returns whether there is one after it.
auto AddPassedStep(Walked& walked,
                   const Graph& graph,
                   const SwitcherSelection& selection,
                   const PathNode& passed,
                   bool hasPicture) -> bool
{
    const Node& node = *passed.node;

    if (node.type == NodeType::Switcher)
        return AddFadeStep(walked, graph, selection, passed);

    const size_t stepsBefore = walked.steps.size();
    AddStep(walked.steps, graph, node);

    const bool addedStep = walked.steps.size() > stepsBefore;
    const bool hasImageInputs = addedStep && (walked.steps.back().isf || walked.steps.back().blend);

    if (hasImageInputs)
        hasPicture |= AddImageBranches(walked, graph, selection, passed, hasPicture);
    else
        hasPicture |= StartsPicture(walked.steps);

    if (addedStep && walked.steps.back().camera)
        AddMaterialPictures(walked, graph, selection, passed);

    return hasPicture;
}

/// Compiles the nodes of `path` into `walked`'s steps, leaving out those before its picture starts.
/// False: it never does.
auto AddPathSteps(Walked& walked,
                  const Graph& graph,
                  const SwitcherSelection& selection,
                  const std::vector<PathNode>& path) -> bool
{
    bool hasPicture = walked.source != nullptr || walked.preset != nullptr;

    for (auto passed = path.rbegin(); passed != path.rend(); ++passed)
    {
        const Node& node = *passed->node;
        const bool alreadyStarted = &node == walked.source || &node == walked.preset;

        // A node with nothing to draw from starts no picture, and a shader on the way whose file
        // is missing lets the picture through.
        if (alreadyStarted || HasNothingToDraw(graph, node))
            continue;

        hasPicture = AddPassedStep(walked, graph, selection, *passed, hasPicture);

        if (!hasPicture)
            walked.steps.clear();
    }

    return hasPicture;
}

/// Walks back from `from` to the video source, generator or preset the picture starts at, and
/// compiles the steps on the way. An ISF shader or Blend whose first picture input is unfinished
/// starts the picture itself when another one has a picture. Nullopt: the chain is unfinished and
/// carries no picture. One that starts at a node with nothing to draw from (HasNothingToDraw) is
/// finished, but has no picture (HasPicture).
auto Walk(const Graph& graph, PathNode from, const SwitcherSelection& selection)
    -> std::optional<Walked>
{
    const bool loops = from.imageInputs > static_cast<int>(graph.nodes.size());
    const auto path = loops ? std::vector<PathNode>{} : NodesOnPath(graph, from, selection);

    if (path.empty())
        return std::nullopt;

    const Node* start = path.back().node;
    const bool drawsNothing = HasNothingToDraw(graph, *start);
    const bool startsAtPreset = start->type == NodeType::MilkdropPreset && !drawsNothing;
    const bool startsAtVideo = start->type == NodeType::VideoSource && !drawsNothing;

    // A switcher's next preset would have to load on the live lane, so none is drawn into an image
    // input.
    if (startsAtPreset && path.back().switched && from.imageInputs > 0)
        return std::nullopt;

    Walked walked;
    walked.source = startsAtVideo ? start : nullptr;
    walked.preset = startsAtPreset ? start : nullptr;
    const bool hasPicture = AddPathSteps(walked, graph, selection, path);

    const bool isFinished =
        hasPicture || drawsNothing || StartsPath(graph, *start) || walked.isStarted;

    if (!isFinished)
        return std::nullopt;

    return walked;
}

/// A preset the viewport's picture reaches.
struct FoundPreset {
    PresetStep step;
    std::vector<std::string> from; //!< The presets whose frames it reads.
};

/// By node id: the order ties are broken in.
using FoundPresets = std::map<std::string, FoundPreset>;

/// The wires into `preset`'s picture inputs, in input order (texture inputs by name).
auto PictureWires(const Graph& graph, const Node& preset) -> std::vector<const model::Wire*>
{
    std::vector<const model::Wire*> wires;

    for (const auto& wire : graph.wires)
    {
        if (wire.toNode == preset.id && wire.toInput != model::kPresetAudioInput)
            wires.push_back(&wire);
    }

    std::ranges::sort(wires, [](const model::Wire* a, const model::Wire* b) {
        return std::tie(a->toInput, a->textureName) < std::tie(b->toInput, b->textureName);
    });
    return wires;
}

/// Finds presets from those on the viewport's path back to the last one feeding them, and what the
/// Feedback nodes on the way keep.
struct PresetSearch {
    const Graph& graph;
    const SwitcherSelection& selection;
    const Node* top{nullptr}; //!< The preset on the viewport, if one is.
    FoundPresets found{};
    std::map<std::string, ImageBranch> kept{}; //!< By Feedback node id (RenderProgram::kept).
    std::vector<const Node*> reached{};        //!< Still to visit.

    void Reach(const Walked& path)
    {
        if (path.preset != nullptr)
            reached.push_back(path.preset);

        reached.insert(reached.end(), path.imagePresets.begin(), path.imagePresets.end());
        ReachFeedbacks(path.steps);
    }

    void ReachFeedbacks(const std::vector<VideoStep>& steps)
    {
        for (const VideoStep& step : steps)
        {
            if (step.feedback)
                KeepInputOf(step.feedback->node);

            for (const ImageBranch& branch : ImageBranches(step))
                ReachFeedbacks(branch.steps);
        }
    }

    /// Compiles what Feedback node `feedback` keeps, unless it is already, and reaches the presets
    /// and the Feedbacks it reads.
    void KeepInputOf(const std::string& feedback)
    {
        const auto [entry, isNew] = kept.try_emplace(feedback, ImageBranch{.input = feedback});

        if (!isNew)
            return;

        auto path = WalkInto(feedback);

        if (!HasPicture(path))
            return;

        ImageBranch& branch = entry->second;
        FeedInput(branch, *path);
        Reach(*path);
        branch.steps = std::move(path->steps);
    }

    /// The path into Feedback node `feedback`. A switcher's preset is only drawn into it when it's
    /// the one on the viewport, which is loaded: as for an image input (Walk), others aren't.
    auto WalkInto(const std::string& feedback) const -> std::optional<Walked>
    {
        const Node* upstream = graph.Upstream(feedback, 0);
        auto path = Walk(graph, {upstream}, selection);
        const bool startsAtTop = path && path->preset != nullptr && path->preset == top;

        if (startsAtTop)
            return path;

        return Walk(graph, {.node = upstream, .imageInputs = 1}, selection);
    }

    /// Compiles what `wire` feeds `preset`, and reaches the presets it reads.
    void AddInput(FoundPreset& preset, const model::Wire& wire)
    {
        StepInput input{.layer = static_cast<model::PresetLayer>(wire.toInput),
                        .textureName = wire.textureName};
        auto path = Walk(graph, {graph.Find(wire.fromNode)}, selection);

        if (HasPicture(path))
        {
            FeedInput(input, *path);
            Reach(*path);
            input.video = std::move(path->steps);

            if (path->preset != nullptr)
                preset.from.push_back(path->preset->id);

            for (const Node* read : path->imagePresets)
                preset.from.push_back(read->id);
        }

        preset.step.inputs.push_back(std::move(input));
    }

    void Visit(const Node& node)
    {
        const auto [entry, isNew] = found.try_emplace(node.id);

        if (!isNew)
            return;

        FoundPreset& preset = entry->second;
        preset.step.presetNode = node.id;
        preset.step.presetPath = model::ParamsOf<model::MilkdropPresetParams>(node).path;

        if (const model::Wire* audio = graph.WireInto(node.id, model::kPresetAudioInput))
            preset.step.audio = audio->fromNode;

        for (const model::Wire* wire : PictureWires(graph, node))
            AddInput(preset, *wire);
    }

    void VisitReached()
    {
        while (!reached.empty())
        {
            const Node* node = reached.back();
            reached.pop_back();
            Visit(*node);
        }
    }
};

/// Each placed preset's index in RenderProgram::steps, by node id.
using PresetPlaces = std::map<std::string, int>;

void PlaceImageBranch(ImageBranch& branch, const PresetPlaces& places);

/// Points the pictures drawn on `steps`' way that presets feed at those presets' places.
void PlaceImageBranches(std::vector<VideoStep>& steps, const PresetPlaces& places)
{
    for (VideoStep& step : steps)
    {
        for (ImageBranch& branch : ImageBranches(step))
            PlaceImageBranch(branch, places);
    }
}

/// PlaceImageBranches for `branch` and those on its way. One whose preset has no place (it needs
/// the frame it would be drawn into) reads transparent black.
void PlaceImageBranch(ImageBranch& branch, const PresetPlaces& places)
{
    PlaceImageBranches(branch.steps, places);

    if (branch.feed != Feed::Step)
        return;

    const auto place = places.find(branch.preset);
    branch.feed = place != places.end() ? Feed::Step : Feed::Nothing;
    branch.step = place != places.end() ? place->second : -1;
}

/// The next preset to place: the first by id whose feeding presets all are, `top` only when no
/// other can be. Null: the rest are on a loop.
auto NextToPlace(FoundPresets& found, const PresetPlaces& places, const std::string& top)
    -> FoundPreset*
{
    const auto isPlaced = [&](const std::string& id) { return places.contains(id); };
    FoundPreset* next = nullptr;

    for (auto& [id, preset] : found)
    {
        const bool ready = !isPlaced(id) && std::ranges::all_of(preset.from, isPlaced);

        if (ready && id != top)
            return &preset;

        if (ready)
            next = &preset;
    }

    return next;
}

/// `program` refused: preset `id` is on a loop.
auto LoopProgram(const Graph& graph, const std::string& id) -> RenderProgram
{
    RenderProgram program;
    program.errors.push_back({id, model::Label(*graph.Find(id)) +
                                      ": its picture comes back into its own inputs, making "
                                      "a loop. Loops of presets can't be drawn yet."});
    return program;
}

/// Moves `found` into `program`'s steps, upstream first, up to `top` (all of them when it's empty).
/// Those left need `top`'s own frame, or are on a loop only image inputs read: those inputs read
/// transparent black. Any other loop refuses the program.
auto PlacePresets(RenderProgram& program,
                  const Graph& graph,
                  FoundPresets& found,
                  const std::string& top) -> PresetPlaces
{
    PresetPlaces places;

    while (places.size() < found.size() && !places.contains(top))
    {
        FoundPreset* next = NextToPlace(found, places, top);

        if (next == nullptr)
        {
            const auto looped = std::ranges::find_if(
                found, [&](const auto& entry) { return !places.contains(entry.first); });
            program = LoopProgram(graph, looped->first);
            return places;
        }

        for (StepInput& input : next->step.inputs)
        {
            PlaceImageBranches(input.video, places);
            input.step = input.feed == Feed::Step ? places.at(input.preset) : -1;
        }

        places[next->step.presetNode] = static_cast<int>(program.steps.size());
        program.steps.push_back(std::move(next->step));
    }

    return places;
}

/// Moves what the Feedback nodes keep to `program`, pointed at their presets' places.
void PlaceKeptBranches(RenderProgram& program,
                       std::map<std::string, ImageBranch>& kept,
                       const PresetPlaces& places)
{
    for (auto& [feedback, branch] : kept)
    {
        PlaceImageBranch(branch, places);
        program.kept.push_back(std::move(branch));
    }
}

/// CompileProgram for a graph with no groups.
auto CompileFlatProgram(const Graph& graph, const SwitcherSelection& selection) -> RenderProgram
{
    RenderProgram program;
    const Node* viewport = graph.Viewport();

    if (viewport == nullptr)
        return program;

    auto viewed = Walk(graph, {graph.Upstream(viewport->id, 0)}, selection);

    if (!viewed)
        return program;

    PresetSearch search{.graph = graph, .selection = selection, .top = viewed->preset};
    search.Reach(*viewed);
    search.VisitReached();

    const std::string top = viewed->preset != nullptr ? viewed->preset->id : "";
    const PresetPlaces places = PlacePresets(program, graph, search.found, top);

    if (!program.errors.empty())
        return program;

    PlaceImageBranches(viewed->steps, places);
    PlaceKeptBranches(program, search.kept, places);

    if (viewed->preset != nullptr)
    {
        program.after = std::move(viewed->steps);
        return program;
    }

    const std::string source = viewed->source != nullptr ? viewed->source->id : "";
    program.picture = VideoBranch{.steps = std::move(viewed->steps), .source = source};
    return program;
}

/// Adds Video node `node` to `program`'s videos, unless it's empty or there already. One that also
/// shows somewhere that isn't fading out doesn't go when the fade ends.
void AddVideo(RenderProgram& program, const Graph& graph, const std::string& node, bool fadesOut)
{
    if (node.empty())
        return;

    const auto shown = std::ranges::find(program.videos, node, &ShownVideo::node);

    if (shown != program.videos.end())
    {
        shown->fadesOut = shown->fadesOut && fadesOut;
        return;
    }

    const auto& params = model::ParamsOf<model::VideoSourceParams>(*graph.Find(node));
    program.videos.push_back({node, params.source, fadesOut});
}

/// Adds the videos the other picture inputs of `steps` read (ImageBranches). `fadesOut`: `steps`
/// are on the side a switcher fades from.
void AddVideosOfInputs(RenderProgram& program,
                       const Graph& graph,
                       std::span<const VideoStep> steps,
                       bool fadesOut = false)
{
    for (const VideoStep& step : steps)
    {
        const auto branches = ImageBranches(step);

        for (const ImageBranch& branch : branches)
        {
            const bool isFade = step.blend && step.blend->isFade;
            const bool isOutgoing = isFade && &branch == &branches.front();
            const bool branchFadesOut = fadesOut || isOutgoing;

            AddVideo(program, graph, branch.source, branchFadesOut);
            AddVideosOfInputs(program, graph, branch.steps, branchFadesOut);
        }
    }
}

/// Lists every video `program` reads, in the order of RenderProgram::videos.
void ListVideos(RenderProgram& program, const Graph& graph)
{
    if (program.picture)
        AddVideo(program, graph, program.picture->source, false);

    for (const PresetStep& preset : std::views::reverse(program.steps))
    {
        for (const StepInput& input : preset.inputs)
            AddVideo(program, graph, input.source, false);
    }

    if (program.picture)
        AddVideosOfInputs(program, graph, program.picture->steps);

    AddVideosOfInputs(program, graph, program.after);

    for (const PresetStep& preset : std::views::reverse(program.steps))
    {
        for (const StepInput& input : preset.inputs)
            AddVideosOfInputs(program, graph, input.video);
    }

    for (const ImageBranch& branch : program.kept)
    {
        AddVideo(program, graph, branch.source, false);
        AddVideosOfInputs(program, graph, branch.steps);
    }

    std::ranges::stable_partition(program.videos, std::logical_not{}, &ShownVideo::fadesOut);
}

} // namespace

auto CompileProgram(const Graph& graph, const SwitcherSelection& selection) -> RenderProgram
{
    if (model::HasGroups(graph))
        return CompileProgram(model::Flatten(graph), selection); // groups draw as their nodes

    RenderProgram program = CompileFlatProgram(graph, selection);
    ListVideos(program, graph);
    NumberMaterialPictures(program);
    return program;
}

auto AudioKey(const std::string& scene, const std::string& preset) -> std::string
{
    return scene + "/" + preset;
}

namespace {

/// What a lane renders for `step`: its inputs split into video branches and earlier presets' frames.
auto LaneStepOf(const PresetStep& step, const std::string& scene) -> LaneStep
{
    LaneStep lane{step.presetNode,
                  step.presetPath.string(),
                  {},
                  {},
                  AudioKey(scene, step.presetNode)};

    for (const StepInput& input : step.inputs)
    {
        if (input.feed == Feed::Video)
            lane.branches.push_back({input.video, input.layer, input.textureName, input.source});
        else if (input.feed == Feed::Step)
            lane.feeds.push_back({input.layer, input.textureName, input.step, input.video});
    }

    return lane;
}

} // namespace

auto LanePlanOf(const RenderProgram& program, const std::string& scene) -> LanePlan
{
    LanePlan plan;
    plan.picture = program.ShowsPicture();
    plan.scene = scene;
    plan.after = program.after;
    plan.kept = program.kept;

    for (const ShownVideo& video : program.videos)
        plan.videoNodes.push_back(video.node);

    for (const PresetStep& step : program.steps)
        plan.chain.push_back(LaneStepOf(step, scene));

    if (program.picture)
    {
        plan.branches.push_back(*program.picture);
        return plan;
    }

    if (plan.chain.empty())
        return plan;

    // The top preset is the plan's own; the chain is what's rendered before it.
    LaneStep top = std::move(plan.chain.back());
    plan.chain.pop_back();
    plan.branches = std::move(top.branches);
    plan.feeds = std::move(top.feeds);
    plan.audio = std::move(top.audio);
    plan.presetNode = std::move(top.presetNode);
    return plan;
}

auto ProgramPresets(const model::Scene& scene, int item) -> std::vector<std::filesystem::path>
{
    std::vector<std::filesystem::path> paths;
    for (const PresetStep& step : CompileProgram(scene.graph, SelectionForItem(scene.graph, item)).steps)
        paths.push_back(step.presetPath);
    return paths;
}

namespace {

/// The passes of `step`'s modulated effects, its ISF shader's values, or its Blend's, Text's or
/// Place picture's settings, redone from `signals`.
void ModulatePasses(VideoStep& step,
                    const model::SignalValues& signals,
                    const model::SignalValues* previous)
{
    // One path for every modulated node: a modulated copy, rendered as the node itself would be.
    // An effect compiles it to its pass; an ISF shader's uniforms take its values. A preset's
    // variables can come from the same copy once they're params.
    for (const auto& modulation : step.modulations)
    {
        const Node node =
            model::ModulatedNode(modulation.node, modulation.signals, signals, previous);

        if (step.isf)
            step.isf->values = model::ParamsOf<model::IsfShaderParams>(node).values;
        else if (step.blend)
            step.blend->settings = model::ParamsOf<model::BlendParams>(node);
        else if (step.text)
            step.text->look = model::ParamsOf<model::TextParams>(node);
        else if (step.place)
            step.place->settings = model::ParamsOf<model::PlacePictureParams>(node);
        else
            step.effects.at(modulation.effect) = model::Def(node.type).pass(node);
    }
}

/// What a modulated Camera sees, moved by this frame's `signals`.
void ModulateCamera(CameraStep& camera,
                    const model::SignalValues& signals,
                    const scene3d::EarlierSignals& earlier)
{
    const Node* node = camera.graph.Find(camera.node);

    if (node == nullptr)
        return;

    camera.scene = scene3d::SceneOf(camera.graph, *node, signals, &camera.scene, earlier);
}

/// `step` redone from this frame's `signals`, with the paths into its other picture inputs.
void ModulateStep(VideoStep& step,
                  const model::SignalValues& signals,
                  const scene3d::EarlierSignals& earlier)
{
    if (step.camera && step.camera->modulated)
        ModulateCamera(*step.camera, signals, earlier);

    if (step.field && step.field->modulated)
        ModulateField(*step.field, signals);

    if (step.push && step.push->modulated)
        ModulatePush(*step.push, signals);

    ModulatePasses(step, signals, earlier.drawn);

    if (step.blend && step.blend->isFade)
    {
        const auto amount = signals.find(step.blend->node);
        const bool known = amount != signals.end();
        step.blend->settings.amount = known ? amount->second : step.blend->settings.amount;
    }

    for (ImageBranch& branch : ImageBranches(step))
    {
        for (VideoStep& inner : branch.steps)
            ModulateStep(inner, signals, earlier);
    }
}

} // namespace

auto Modulated(const std::vector<VideoStep>& steps,
               const model::SignalValues& signals,
               const model::SignalValues* previous,
               std::span<const model::SignalValues> missed) -> std::vector<VideoStep>
{
    std::vector<VideoStep> modulated = steps;

    for (auto& step : modulated)
        ModulateStep(step, signals, {previous, missed});

    return modulated;
}

auto StartsPicture(const std::vector<VideoStep>& steps) -> bool
{
    if (steps.empty())
        return false;

    const VideoStep& first = steps.front();
    const bool generator =
        first.isf && first.isf->images.size() == model::IsfImageInputs(*first.isf->shader).size();
    const bool blendsFromNothing = first.blend && first.blend->images.size() == 2;
    const bool drawsFromNothing =
        first.camera || first.field || first.image || first.text || first.feedback || generator;

    return drawsFromNothing || blendsFromNothing;
}

auto HasModulations(const std::vector<VideoStep>& steps) -> bool
{
    const auto branchMoves = [](const ImageBranch& branch) { return HasModulations(branch.steps); };

    return std::ranges::any_of(steps, [&](const VideoStep& step) {
        const bool cameraMoves = step.camera && step.camera->modulated;
        const bool fieldMoves = step.field && step.field->modulated;
        const bool pushMoves = step.push && step.push->modulated;
        const bool isFade = step.blend && step.blend->isFade;
        const bool imageInputMoves = std::ranges::any_of(ImageBranches(step), branchMoves);

        return !step.modulations.empty() || cameraMoves || fieldMoves || pushMoves || isFade ||
               imageInputMoves;
    });
}

namespace {

/// The preset `scene` starts on; empty without one.
auto StartPreset(const model::Scene& scene) -> const std::filesystem::path&
{
    return scene.entries[static_cast<size_t>(scene.StartEntry())].path;
}

/// True when the entry `scene` starts on shows a picture with no preset on the viewport.
auto StartsOnPicture(const model::Scene& scene) -> bool
{
    const SwitcherSelection start = SelectionForItem(scene.graph, scene.StartEntry());

    return CompileProgram(scene.graph, start).ShowsPicture();
}

} // namespace

auto Playable(const model::Scene& scene) -> bool
{
    return !StartPreset(scene).empty() || StartsOnPicture(scene);
}

auto NeedsNewInstances(const model::Scene& before, const model::Scene& after) -> bool
{
    if (StartPreset(before) != StartPreset(after))
        return true;

    const bool chainChanged =
        ProgramPresets(before, before.StartEntry()) != ProgramPresets(after, after.StartEntry());

    if (chainChanged)
        return true;

    // Same (or no) preset: a picture appearing or going away changes what kind of instance shows it.
    return StartsOnPicture(before) != StartsOnPicture(after);
}

auto SelectionForItem(const Graph& graph, int item) -> SwitcherSelection
{
    if (model::HasGroups(graph))
        return SelectionForItem(model::Flatten(graph), item); // a switcher may be inside a group

    const Node* top = model::ViewportStart(graph); // through the effects on its way to the viewport

    if (top == nullptr || top->type != NodeType::Switcher)
        return {};

    // It has no entries: it starts on its first input that has its files (PassingInput).
    if (item == 0 && model::SwitchesVideos(graph, *top))
        return {};

    const int count = model::ParamsOf<model::SwitcherParams>(*top).inputCount;
    int wired = 0;

    for (int input = 0; input < count; ++input)
    {
        if (graph.WireInto(top->id, input) == nullptr)
            continue;

        if (wired++ == item)
            return {{top->id, input}};
    }

    return {};
}

} // namespace gv::engine
