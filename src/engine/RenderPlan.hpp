// Compiles a scene's graph into what a lane draws: CompileProgram walks back from the viewport
// into a RenderProgram, LanePlanOf flattens that into a LanePlan (see docs/code-map.md, "From show
// file to screen"). Pure: no GL.
#pragma once

#include "field/FieldCompiler.hpp"
#include "model/Graph.hpp"
#include "model/Performance.hpp"
#include "model/nodes/NodeDef.hpp"
#include "isf/IsfHeader.hpp"
#include "scene3d/Scene3d.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace gv::engine {

/// One effect of a video branch, in the order the video passes through it.
using model::EffectPass;

struct VideoStep;
enum class Feed;

/// The path into an image input of an ISF shader, a picture input of a Blend, or a Material a
/// Camera sees: a picture of its own, drawn into a texture of its own before the step it feeds
/// (VideoChain). Also what a Feedback keeps for the next frame (RenderProgram::kept).
struct ImageBranch {
    /// The image input's name in the shader; a Blend's "A" or "B"; a Material's: the node its
    /// picture comes from (scene3d::Material::picture). The Feedback node that keeps it.
    std::string input;
    Feed feed{};                    //!< Nothing: it reads transparent black.
    std::vector<VideoStep> steps{}; //!< As StepInput::video.
    std::string source{};           //!< The video source node it starts at; empty: none.
    std::string preset{};           //!< Feed::Step: the preset node whose frame it starts from.
    int step{-1};                   //!< Feed::Step: as StepInput::step.
    /// A Material's: which of the program's it is (NumberMaterialPictures). Each is drawn once a
    /// frame. -1: not a Material's.
    int materialPicture{-1};

    auto operator==(const ImageBranch&) const -> bool = default;
};

/// An ISF shader node of a video branch, drawn as a pass of its own.
struct IsfStep
{
    std::string node;                             //!< The node's id.
    std::filesystem::path path;                   //!< Its file: compile errors are reported by path.
    std::shared_ptr<const isf::IsfShader> shader; //!< The parsed file (model::IsfFileAt): a new one when it changes.
    std::map<std::string, std::vector<float>> values;
    int divisor{1}; //!< The node's Resolution: it renders at the canvas size divided by this (1, 2 or 4).
    /// Its image inputs after the first, in order: the first is what the step before it drew. All of
    /// them when nothing feeds the first: the shader then starts the picture.
    std::vector<ImageBranch> images{};

    auto operator==(const IsfStep&) const -> bool = default;
};

/// A Blend node: its two pictures made into one, in a pass of its own (engine/PictureBlender).
struct BlendStep {
    std::string node;            //!< The node's id.
    model::BlendParams settings; //!< Its mode and amount.
    /// As IsfStep::images: B alone when A is what the step before it drew; A and B when nothing
    /// feeds A, and the Blend starts the picture.
    std::vector<ImageBranch> images{};
    /// A switcher fading from A to B, not a Blend node: `node` is the switcher's id, and the amount
    /// is the signal of that name, each frame.
    bool isFade{false};

    auto operator==(const BlendStep&) const -> bool = default;
};

/// A Camera node starting a picture: it draws the 3D objects wired into it (scene3d::CameraRenderer).
struct CameraStep
{
    std::string node;     //!< The Camera's id.
    model::Graph graph;   //!< What it sees, and the Number wires moving it (scene3d::CameraGraph).
    scene3d::Scene scene; //!< What it sees with its sliders as set: redone each frame from `graph` when `modulated`.
    int divisor{2};       //!< Its Resolution: it renders at the canvas size divided by this.
    bool modulated{false}; //!< A Number wire moves the Camera or one of its objects.
    /// The pictures on its objects (scene3d::PicturesOn), once each however many Materials show
    /// them.
    std::vector<ImageBranch> images{};

    auto operator==(const CameraStep&) const -> bool = default;
};

/// A Draw field or Raymarch node starting a picture: its field compiled to one shader function, drawn through a
/// window and colour ramp (engine/FieldPicture), or as a landscape (engine/FieldTerrain). Lanes compile each
/// shader once, so moving a slider never recompiles.
struct FieldStep
{
    std::string node;              //!< The node's id.
    field::FieldProgram program;   //!< Its field: what `uniforms` are the numbers of.
    std::string
        function; //!< What `program` compiles to (field::FunctionGlsl, or a Raymarch's TerrainGlsl): the same patch always gives the same text.
    model::Graph graph;            //!< The node, the nodes with its field's settings, and what's wired into them.
    model::DrawFieldParams look;   //!< A Draw field's window, range and ramp (its stops in order), redone each frame when `modulated`.
    std::optional<model::RaymarchParams> terrain; //!< A Raymarch's camera, light and colours, redone likewise; set only for one.
    std::vector<float> uniforms;   //!< The field's settings' numbers (field::UniformValues).
    int divisor{1};                //!< Its Resolution: it renders at the canvas size divided by this.
    bool modulated{false};         //!< A Number wire moves the node or one of its field's settings.

    auto operator==(const FieldStep&) const -> bool = default;
};

/// An Image node starting a picture: its file's texture (engine/ImageTextures), fitted to the canvas.
struct ImageStep {
    std::string node;           //!< The Image's id.
    std::filesystem::path path; //!< Its file; empty: it draws transparent black.
    model::VideoFit fit{model::VideoFit::Fill};

    auto operator==(const ImageStep&) const -> bool = default;
};

/// A Text node starting a picture: its letters (engine/TextPicture), placed on the canvas.
struct TextStep {
    std::string node;       //!< The Text's id.
    model::TextParams look; //!< Redone each frame while Number wires move it.

    auto operator==(const TextStep&) const -> bool = default;
};

/// A Feedback node starting a picture: what it kept on the last frame (engine/KeptPicture).
struct FeedbackStep {
    std::string node; //!< The node's id.

    auto operator==(const FeedbackStep&) const -> bool = default;
};

/// A Place picture node: the picture so far, moved, scaled, turned and cropped
/// (engine/PicturePlacer).
struct PlaceStep {
    std::string node;                   //!< The node's id.
    model::PlacePictureParams settings; //!< Redone each frame while Number wires move it.

    auto operator==(const PlaceStep&) const -> bool = default;
};

/// The field that pushes a Push picture one way.
struct PushField {
    field::FieldProgram program;
    std::vector<float> numbers; //!< Its settings' (field::UniformValues).

    auto operator==(const PushField&) const -> bool = default;
};

/// A Push picture node: the picture so far with its pixels moved about (engine/PicturePusher). As
/// for a FieldStep, lanes compile each shader once, so moving a slider never recompiles.
struct PushStep {
    std::string node;                  //!< The node's id.
    model::PushPictureParams settings; //!< Redone each frame when `modulated`, as the fields are.
    std::optional<PushField> sideways; //!< Nothing wired in, or a broken field: its slider pushes.
    std::optional<PushField> up;
    std::string function;  //!< What the fields compile to (PushGlsl).
    model::Graph graph;    //!< As FieldStep::graph.
    bool modulated{false}; //!< A Number wire moves the node or one of its fields' settings.

    auto operator==(const PushStep&) const -> bool = default;
};

/// An effect, ISF shader, Blend, Text or Place picture whose settings Number wires move: what the
/// lane needs to redo its pass (or the shader's values, or the others' settings) each frame
/// (Modulated).
struct PassModulation
{
    size_t effect{0}; //!< Its index in VideoStep::effects (0 for the other kinds of step).
    model::Node node; //!< The node's id, type, settings and depths (not its place on the canvas).
    std::vector<std::pair<int, std::string>> signals; //!< Param index (NodeDef::params) -> the node it's wired from.

    auto operator==(const PassModulation&) const -> bool = default;
};

/// One pass of a video branch: neighbouring built-in effects run together, one ISF shader, a Blend,
/// a Camera, a field, an Image, a Text, a Feedback, a Place picture or a Push picture.
struct VideoStep
{
    /// In order, in one draw (VideoChain::Run). Empty in the other kinds of step.
    std::vector<EffectPass> effects{};
    std::optional<IsfStep> isf{};
    std::optional<BlendStep> blend{};
    /// The effects (or ISF shader, Blend, Text or Place picture) Number wires move, redone each
    /// frame.
    std::vector<PassModulation> modulations{};
    std::optional<CameraStep> camera{}; //!< Always first: it starts the picture, as a generator does.
    std::optional<FieldStep> field{};   //!< Always first, as a Camera is.
    std::optional<ImageStep> image{};   //!< Always first, as a Camera is.
    std::optional<TextStep> text{};     //!< Always first, as a Camera is.
    std::optional<FeedbackStep> feedback{}; //!< Always first, as a Camera is.
    std::optional<PlaceStep> place{};
    std::optional<PushStep> push{};
    /// Its effects keep the picture's own transparency (a Text's, or what's round a placed
    /// picture), not only what they cut.
    bool keepsAlpha{false};
    std::vector<std::string> effectNodes{}; //!< The node id of each of `effects`, in order.

    auto operator==(const VideoStep&) const -> bool = default;
};

/// The paths into `step`'s other picture inputs, those the steps before it don't feed: an ISF
/// shader's, a Blend's or a Camera's `images`. None for other steps.
auto ImageBranches(const VideoStep& step) -> std::span<const ImageBranch>;
auto ImageBranches(VideoStep& step) -> std::span<ImageBranch>;

/// The picture's path from the active source or a generator into one preset input, or straight onto the viewport.
struct VideoBranch
{
    std::vector<VideoStep> steps; //!< In the order the video passes through them; none draws the video as it is.
                                  //!< The first may start the picture (StartsPicture).
    model::PresetLayer layer{model::PresetLayer::Feedback};
    std::string textureName; //!< Texture layer only.
    std::string source{};    //!< As ImageBranch::source.

    auto operator==(const VideoBranch&) const -> bool = default;
};

/// What feeds one wired picture input of a preset step.
enum class Feed
{
    Nothing, //!< An unfinished chain: no picture.
    Video,   //!< A video branch, or one a generator starts (StepInput::video).
    Step,    //!< Another preset's finished frame (StepInput::step).
};

/// One wired picture input of a preset step and what feeds it.
struct StepInput
{
    model::PresetLayer layer{model::PresetLayer::Feedback};
    std::string textureName; //!< Texture layer only.
    Feed feed{Feed::Nothing};
    std::vector<VideoStep> video{}; //!< Feed::Video: the video's path into it, with its modulations (VideoBranch::steps).
                                    //!< Feed::Step: the effects on the preset's frame on its way here.
    int step{-1};                   //!< Feed::Step: the index in RenderProgram::steps of the preset feeding it, always earlier.
    std::string source{};           //!< As ImageBranch::source.
    std::string preset{};           //!< As ImageBranch::preset.

    auto operator==(const StepInput&) const -> bool = default;
};

/// One preset of a render program, and what feeds each of its inputs.
struct PresetStep
{
    std::string presetNode;
    std::filesystem::path presetPath;
    std::vector<StepInput> inputs; //!< Every wired picture input, in input order (texture inputs by name).
    std::string audio;             //!< The node wired into its Audio input; empty: it hears nothing.

    auto operator==(const PresetStep&) const -> bool = default;
};

/// A video a scene shows.
struct ShownVideo {
    std::string node; //!< Its Video node.
    model::VideoSource source;
    /// Only the side a switcher fades from shows it: it goes when the fade ends. False for one a
    /// preset on that side shows.
    bool fadesOut{false};

    auto operator==(const ShownVideo&) const -> bool = default;
};

/// What a scene draws for one switcher selection: its presets as ordered steps, each one's inputs naming what
/// feeds them.
struct RenderProgram
{
    std::vector<PresetStep> steps; //!< Upstream first, ties by node id; the last is the preset on the viewport.
    /// The picture on the viewport when it doesn't start at a preset, if any (its layer unused):
    /// `steps` are then only the presets its ISF shaders' image inputs read.
    std::optional<VideoBranch> picture;
    std::vector<VideoStep> after;       //!< The effects on the top preset's frame on its way to the viewport.
    /// What each Feedback node it draws keeps for the next frame, by node id: the path into it.
    /// Drawn once the presets are (VideoChain::KeepPicture).
    std::vector<ImageBranch> kept;
    /// Every video that reaches the viewport, each node once: those the presets or the picture
    /// start from first (the top preset's before those feeding it), then those other picture
    /// inputs read. Those fading out come last.
    std::vector<ShownVideo> videos;
    std::vector<model::GraphError> errors; //!< Not empty: the program was refused (a loop) and has no steps.

    /// The preset on the viewport, or null.
    auto Top() const -> const PresetStep*
    {
        return steps.empty() || picture ? nullptr : &steps.back();
    }

    /// The node id of the preset on the viewport; empty without one.
    auto TopPresetNode() const -> std::string
    {
        const PresetStep* top = Top();
        return top != nullptr ? top->presetNode : std::string();
    }

    /// The node id of the first of `videos`; empty without one.
    auto MainVideoNode() const -> std::string
    {
        return videos.empty() ? std::string() : videos.front().node;
    }

    /// True when the viewport's picture doesn't start at a preset: a video, its effects, a
    /// generator.
    auto ShowsPicture() const -> bool
    {
        return picture.has_value();
    }

    /// True when nothing is left to draw: what's wired to the viewport can't show anything, as
    /// when its files are missing. The scene is black.
    auto DrawsNothing() const -> bool
    {
        return steps.empty() && picture && picture->source.empty() && picture->steps.empty();
    }

    auto operator==(const RenderProgram&) const -> bool = default;
};

/// A preset input fed by an earlier preset's finished frame (StepInput with Feed::Step).
struct StepFeed
{
    model::PresetLayer layer{model::PresetLayer::Feedback};
    std::string textureName; //!< Texture layer only.
    int step{0};             //!< The index in LanePlan::chain of the preset feeding it.
    std::vector<VideoStep> steps{}; //!< The effects its frame passes through first (StepInput::video).

    auto operator==(const StepFeed&) const -> bool = default;
};

/// A preset the lane renders before the one on the viewport: its frame feeds later presets.
struct LaneStep
{
    std::string presetNode;
    std::string presetPath;
    std::vector<VideoBranch> branches; //!< Its video inputs.
    std::vector<StepFeed> feeds;       //!< Its inputs fed by earlier presets of the chain.
    std::string audio;                 //!< As LanePlan::audio.

    auto operator==(const LaneStep&) const -> bool = default;
};

/// What a lane draws for a scene: the presets before the top one (each its own projectM instance), then the
/// top preset with its video branches. The top preset's file and the source are chosen elsewhere.
struct LanePlan
{
    std::string presetNode;            //!< The top preset's node; empty without one.
    std::vector<VideoBranch> branches; //!< The top preset's video inputs.
    /// No preset: branches[0] is drawn straight into the frame (RenderProgram::ShowsPicture).
    bool picture{false};
    std::string scene;     //!< The scene's id.
    std::vector<std::string> videoNodes; //!< The Video nodes it draws (RenderProgram::videos).
    std::string audio;   //!< The key of the tick's audio its preset hears (Lane::HeardAudio); not there: nothing.
    std::vector<LaneStep> chain; //!< RenderProgram::steps before the top one, in order: rendered first, each tick.
    std::vector<StepFeed> feeds; //!< The top preset's inputs fed by presets of the chain.
    std::vector<VideoStep> after; //!< The effects on the top preset's frame, drawn over black into the published frame.
    std::vector<ImageBranch> kept; //!< RenderProgram::kept.
    /// Texts behind other inputs of the scene's Switchers (WaitingTexts). They aren't drawn, but
    /// their letters are kept ready for a cut to them.
    std::vector<TextStep> waitingTexts;

    auto operator==(const LanePlan&) const -> bool = default;
};

/// The key of what preset node `preset` of scene `scene` hears (LanePlan::audio): by id, since scene indices
/// change with edits.
auto AudioKey(const std::string& scene, const std::string& preset) -> std::string;

/// The input a switcher passes, and the one it's still fading from, if any (-1).
struct SelectedInput {
    SelectedInput(int passing = 0, int from = -1)
        : input(passing)
        , fadingOut(from)
    {
    }

    int input;
    int fadingOut;

    auto operator==(const SelectedInput&) const -> bool = default;
};

/// Switcher node id -> the input that passes. A switcher missing here passes its first
/// wired input that has all its files.
using SwitcherSelection = std::map<std::string, SelectedInput>;

/// Follows switchers from `node` to the node that feeds them now; null when none does.
auto ThroughSwitchers(const model::Graph& graph,
                      const model::Node* node,
                      const SwitcherSelection& selection) -> const model::Node*;

/// What a scene draws for one switcher selection: walks back from the viewport, following only
/// each switcher's selected input, also through presets wired into other presets' inputs, and
/// orders the presets upstream first. A loop of presets is refused (RenderProgram::errors),
/// unless it goes through a Feedback.
/// `graph` must be valid (model::ValidateGraph); unfinished parts compile to nothing. Pure: no GL.
/// The only way a scene's graph is compiled: LanePlanOf turns the result into what a lane draws.
auto CompileProgram(const model::Graph& graph, const SwitcherSelection& selection = {})
    -> RenderProgram;

/// What the lane draws for `program`: its presets in order, each with its video branches and the earlier
/// presets feeding it, or its picture with no preset. Each preset hears AudioKey(`scene`, its node).
auto LanePlanOf(const RenderProgram& program, const std::string& scene) -> LanePlan;

/// The preset files the program of entry `item` of `scene` renders, in order: the one on the viewport last.
/// Preparing that entry loads them all.
auto ProgramPresets(const model::Scene& scene, int item) -> std::vector<std::filesystem::path>;

/// `steps` with every modulated effect's pass, a modulated Camera's scene and a modulated Draw field's or Raymarch's look, redone from this frame's `signals`,
/// also a Blend's settings and the paths into other picture inputs (ImageBranches). A signal missing from
/// `signals` leaves its setting as it is. An ISF shader's events fire on a rise since `previous`, last frame's
/// signals (model::ModulatedNode). A Particles node's burst also counts the rises in `missed`: the
/// signals of the ticks between the two that were never drawn, oldest first.
auto Modulated(const std::vector<VideoStep>& steps,
               const model::SignalValues& signals,
               const model::SignalValues* previous = nullptr,
               std::span<const model::SignalValues> missed = {}) -> std::vector<VideoStep>;
/// True if the first of `steps` is a generator, a Camera, a Draw field, a Raymarch, an Image, a
/// Text, a Feedback, or a Blend with nothing feeding its A: the branch makes its own picture and
/// needs no video.
auto StartsPicture(const std::vector<VideoStep>& steps) -> bool;
/// True if any of `steps`, or of the paths into their other picture inputs, has a modulated effect, or is a
/// Camera, Draw field, Raymarch or Push picture that Number wires move.
auto HasModulations(const std::vector<VideoStep>& steps) -> bool;

/// True if `scene` can be played: something that makes a picture is wired to the viewport, even if
/// its file is missing (RenderProgram::DrawsNothing).
auto Playable(const model::Scene& scene) -> bool;

/// True when the instances prepared for `before` (at the entry it starts on) can't show `after` and
/// must be prepared again (ScenePool::Remap's presetChanged): the first preset or the presets chained
/// into it changed, or it went between a preset and a picture with no preset, either way, including
/// through a step with nothing wired.
auto NeedsNewInstances(const model::Scene& before, const model::Scene& after) -> bool;

/// The selection that passes the `item`-th wired input of the switcher feeding the viewport
/// (Scene::entries entry `item`). Empty when there's no such switcher, and for the start of one
/// that switches videos: CompileProgram then passes its first input that has its files.
auto SelectionForItem(const model::Graph& graph, int item) -> SwitcherSelection;

} // namespace gv::engine
