#pragma once

#include "model/Colour.hpp"
#include "model/Graph.hpp"
#include "model/nodes/NodeHelp.hpp"

#include <nlohmann/json_fwd.hpp>

#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gv::model {

struct Issue;
struct NodeColour;
struct Performance;
enum class DragPart;
struct PictureDrag;
struct PicturePlacement;
struct SnapLines;
struct SnappedTo;

/// Something a show file's node is missing (NodeDef::checkInShow). An error stops the show from saving and
/// opening; a warning loads anyway and is listed in the issues.
struct ShowProblem
{
    bool error{false};
    std::string message; //!< Short, put after the node's id: "no video chosen".

    bool operator==(const ShowProblem&) const = default;
};

/// One shader pass of a video branch: what an effect node compiles to (engine/RenderPlan), and what the video
/// chain's shader runs (engine/VideoChain). Most effects need two numbers; one with more settings
/// (Colour key) carries the rest in `more`.
struct EffectPass
{
    NodeType type{NodeType::Contrast}; //!< An effect node type.
    float a{0.0f};                     //!< The shader's param.x.
    float b{0.0f};                     //!< The shader's param.y.
    bool flag{false};                  //!< The shader's flag.
    std::array<float, 6> more{};       //!< The shader's param.z and param.w, then its more (vec4).

    auto operator==(const EffectPass&) const -> bool = default;
};

/// Where a Smooth node's glide had got to (model/nodes/SmoothNode.hpp).
struct Glide {
    double value{0.0};
    double speed{0.0};   //!< Per second.
    double seconds{0.0}; //!< The engine clock's time when it was there.
};

/// Where a Speed node had got to (model/nodes/SpeedNode.hpp).
struct Travel {
    double place{0.0};      //!< 0..1: its output.
    bool turnedBack{false}; //!< There and back: a speed above 0 is now taking it down.
    double seconds{0.0};    //!< The engine clock's time when it was there.
};

/// What Number outputs are computed from each frame (EvaluateSignals).
struct SignalInputs
{
    std::optional<double> beats; //!< The MIDI clock's song position in beats, while it's running.
    double seconds{0.0};         //!< The engine clock's time (engine/EngineClock.hpp): live or stepped.
    /// What the engine's audio analysers measured this tick (0..1), by node id: each Envelope's level, and the level of each Audio In and Band (for the canvas's meters).
    std::map<std::string, float> levels{};
    /// Every Number output's value last frame, by SignalKey: what a math node holds while its answer isn't a
    /// number (dividing by zero, say). Empty: none yet.
    std::map<std::string, float> previous{};
    /// Where each Smooth node's glide was on the last frame, by node id (engine/SmoothGlides).
    /// None: it starts on its input, at rest.
    std::map<std::string, Glide> glides{};
    /// Where each Speed node was on the last frame, by node id (engine/SpeedPlaces).
    /// None: it's at its start.
    std::map<std::string, Travel> travels{};
};

/// Every Number output's value this frame, by SignalKey (the node id for a first output): 0..1 by
/// convention, though a math node's can be anything finite (a Sum of two LFOs reaches 2). Modulate
/// clamps where it moves a setting.
using SignalValues = std::map<std::string, float>;

/// How a param's row shows its value.
enum class ParamKind
{
    Slider,
    Checkbox, //!< Off below the middle of low..high, on from it (an ISF bool). Wired: on from 0.5, with no depth.
    /// One of `options`, by index low..high; a value in between picks the nearest (an ISF long). Wired: the
    /// signal spread evenly over the options (0 the first, 1 the last), with no depth.
    Choice,
    /// No setting of its own: 1 for the one frame its wire rises from below the middle (0.5) to it or above,
    /// else 0 (an ISF event). Only a wire moves it (ModulatedNode with last frame's signals).
    Event,
};

/// A slider of a node (ParamsFor), declared once: the canvas draws its row from this (the slider, its
/// modulation pin and, while wired, the modulated value and the depth), it gets its own modulation input after
/// the node's others, its depth and the wire into it are saved under `name`, and the engine applies the
/// modulated value (ModulatedNode).
struct ParamDef
{
    /// "opacity": unique in the node. Its depth's key in Node::depths, the name its wire is saved and kept
    /// by (Wire::param), and slider drags of it coalesce.
    const char* name{""};
    const char* label{""}; //!< "Opacity": its modulation pin's name.
    float low{0.0f};
    float high{1.0f};
    /// The value, given this ParamDef: a node type with params of its own (an ISF shader's) finds it by name.
    float (*get)(const Node&, const ParamDef&){nullptr};
    void (*set)(Node&, const ParamDef&, float){nullptr};

    // The slider.
    const char* format{"%.2f"};                //!< "opacity %.2f"; formatFor overrides it.
    const char* (*formatFor)(double){nullptr}; //!< The format for a value (contrast: decimals below 10).
    bool logarithmic{false};
    bool integer{false};
    const char* tooltip{nullptr};
    const char* undo{""}; //!< "Change Opacity"
    bool (*visible)(const Node&){nullptr}; //!< Null: always shown. Hidden, it keeps its pin's wire.
    /// Shown only while a wire goes into this input of its node (a Camera's Look at), where the
    /// setting does nothing without one. A wired setting shows either way.
    std::optional<int> shownWithInput{};

    ParamKind kind{ParamKind::Slider};
    std::span<const char* const> options{}; //!< Choice labels, by index.
    const char* undoOff{nullptr};           //!< Checkboxes: the undo label when turned off; null: `undo`.
    const void* data{nullptr};              //!< For get and set: what the node type keeps per param (an ISF input).
    /// Kept only so a wire into a setting the node no longer has stays (NodeDef::keepsLostParams): it moves
    /// nothing, and the canvas shows `tooltip` as a note on its row in place of a slider.
    bool lost{false};
    /// A wire's value replaces the setting as it is, not moved around the slider, scaled or clamped, and
    /// with no depth: a math node's inputs. The slider is the number used while unwired.
    bool passThrough{false};
};

/// A param's value (a float) for a setting kept as a double: rounded to 6 decimals, so the slider's end
/// (0.01f is a little under 0.01) is the setting's end too.
inline auto ParamToDouble(float value) -> double
{
    return std::round(static_cast<double>(value) * 1e6) / 1e6;
}

/// Settings of a node that fold under one heading, closed until it's clicked, so a new node shows
/// only its main ones. A setting under no heading always shows, and so does a wired one
/// (NodeDef::folds).
struct SettingFold {
    const char* heading{""};
    /// Under it, in order: ParamDef::name, or Control::setting of one its NodeUi makes by hand.
    std::span<const char* const> settings{};
};

/// Settings of a node that together are one colour: the editor shows them as one, with one picker
/// (NodeDef::colours). Each stays a setting of its own, saved and wired by itself. All are 0 to 1.
struct ColourDef {
    const char* name{"colour"};  //!< Unique in the node: "sky".
    const char* label{"Colour"}; //!< "Sky"
    const char* tooltip{""};     //!< What has this colour.

    // ParamDef::name of each.
    const char* red{"red"};
    const char* green{"green"};
    const char* blue{"blue"};
    const char* hue{nullptr}; //!< In place of red, green and blue, for one that's only a hue.
    /// What takes the colour past white, or null. It stays a slider of its own too: a beat often
    /// moves it, and several colours can share it.
    const char* brightness{nullptr};
    const char* opacity{nullptr}; //!< How little shows through it. Null: it's never see-through.
};

/// Colours a node keeps in a list and not in settings (Draw field's ramp), so no wire moves them.
struct ColourListDef {
    const char* name{""};    //!< "ramp": its colours are "ramp 1", "ramp 2"...
    const char* label{""};   //!< "Colour": "Colour 1"...
    const char* tooltip{""}; //!< What has these colours.
    const char* undo{""};
    int (*count)(const Node&){nullptr};
    Rgb (*get)(const Node&, int index){nullptr};
    void (*set)(Node&, int index, const Rgb&){nullptr};
};

/// How the editor view drags a node's picture about on the frame. It only changes the node's settings, so
/// there's nothing a drag can do that a slider can't.
struct OnFrameDef {
    /// Where the node's settings put its picture (model/PicturePlacement.hpp).
    auto (*place)(const Node&, float frameHeight) -> PicturePlacement;
    /// Changes the node, as it was when the drag started, to what the drag makes of it
    /// (model/PictureDrag.hpp).
    auto (*drag)(Node&, const PictureDrag&, const SnapLines&, float frameHeight) -> SnappedTo;
    /// What can be dragged: its handles.
    std::span<const DragPart> parts;
    /// The name of the param a part mostly changes, whose undo name the drag gets.
    auto (*param)(DragPart) -> const char*;
};

/// Everything the model knows about one node type, in one place: model/nodes/<Type>Node.cpp. The graph
/// (ports, validation, edits), saving and loading, and the render plan all read it from here, so a new node
/// type is one file here (plus its canvas UI in app/nodes/ and its tests in tests/nodes/).
///
/// Function members may be null where noted; the free functions below give their defaults.
struct NodeDef
{
    NodeType type{NodeType::Viewport};
    const char* jsonName{""};    //!< "lumaGate": the node's "type" in show files.
    /// Earlier jsonNames, still read so older show files open ("mix" for Opacity). Renaming a type moves
    /// its old jsonName here; the next save writes the new one.
    std::span<const char* const> formerJsonNames{};
    const char* idPrefix{""};    //!< "gate": new nodes are "gate-1", "gate-2"...
    const char* displayName{""}; //!< "Luma gate"
    NodeParams defaults;         //!< A new node's settings (and the variant alternative it must hold).
    bool effect{false};          //!< One video input, one video output; compiles to an EffectPass.

    NodeHelp help{}; //!< What it's for, in plain words. Read it with HelpFor(node).
    /// The help for what the node is set to do (Add or Multiply), in place of `help`. Null: `help`.
    NodeHelp (*helpFor)(const Node&){nullptr};

    // Ports.
    std::optional<PortKind> (*output)(const Node&){nullptr}; //!< Null: no output.
    /// A node with several outputs: all of them, in pin order, in place of `output`. The span is the type's
    /// to keep alive. Null: the one output `output` gives, named after its kind.
    std::span<const OutputDef> (*outputsFor)(const Node&){nullptr};
    int (*inputCount)(const Node&){nullptr};                  //!< Null: no inputs.
    PortKind (*inputKind)(const Node&, int input){nullptr};   //!< For 0 <= input < inputCount.
    /// 3D objects the node only follows, never draws: inputs kFirstTargetInput on, this many.
    int targetInputs{0};
    /// A 3D object that gives off light (a Light): a Camera lights its other objects with it, and doesn't draw
    /// it. A node that works on an object's surface checks this to refuse one in its checkInGraph.
    bool glows{false};
    /// A 3D object drawn as triangles (scene3d::MeshOf), so particles can start all over it.
    bool hasSurface{false};
    int textureInput{-1}; //!< The input whose wires are keyed by texture name (Wire::textureName); -1: none.
    std::span<const char* const> inputNames; //!< Names for inputs in show files, by index; empty: numbers.
    /// Settings that follow the node's wires (a switcher's input count). FollowWires runs it after
    /// every wire change and on load, so the node's settings and its wires never disagree.
    void (*followWires)(const Graph&, Node&){nullptr};
    /// The settings Number wires can move, each with a modulation input after the inputs above.
    std::span<const ParamDef> params{};
    std::span<const SettingFold> folds{}; //!< Headings below the other settings; empty: none fold.
    /// This node's params, in place of `params`, for a type whose params depend on the node (an ISF shader's
    /// come from its file). The span is the type's to keep alive. Null: `params`.
    std::span<const ParamDef> (*paramsFor)(const Node&){nullptr};
    /// Which of the settings make up colours. Read them with ColoursOf (NodeColours.hpp). A node
    /// type with red, green and blue settings has to say so here: test_node_colours.cpp.
    std::span<const ColourDef> colours{};
    const ColourListDef* colourList{nullptr}; //!< Colours that aren't settings. Null: none.
    /// This node's colours, in place of the two above, for a type whose settings depend on the
    /// node (a group's: those inside it that it shows whole).
    std::vector<NodeColour> (*coloursFor)(const Node&){nullptr};
    /// A wire into a param the node doesn't have is kept, not dropped (an ISF input its file lost): its
    /// paramsFor gives the wire a `lost` param of its own, so it works again when the param comes back.
    bool keepsLostParams{false};
    /// Number outputs: the value this frame, 0..1.
    float (*signal)(const Node&, const SignalInputs&){nullptr};
    /// A node with several Number outputs: output `output`'s value this frame, in place of `signal`.
    float (*outputSignal)(const Node&, const SignalInputs&, int output){nullptr};

    /// "Video file": how errors and the canvas name this node. Null: displayName.
    std::string (*label)(const Node&){nullptr};

    // Validation (ValidateGraph). Messages are written for the artist and start with the node's Label().
    void (*checkParams)(const Node&, std::vector<GraphError>&){nullptr}; //!< The node's own settings.
    /// Rules about the node's place in the graph. Run only on graphs with no loops and only on wires whose
    /// ends exist.
    void (*checkInGraph)(const Graph&, const Node&, std::vector<GraphError>&){nullptr};

    /// Rules for a show file (Validate): what the node needs from the rest of the performance. Something
    /// not chosen yet is a warning, so a half-built scene still saves and comes back from crash recovery.
    void (*checkInShow)(const Performance&, const Node&, std::vector<ShowProblem>& problems){nullptr};

    // Show files: the node's settings, next to its id, type, position and expanded flag.
    void (*write)(const Node&, nlohmann::json& object){nullptr};
    void (*read)(const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues){nullptr};

    /// How to drag it in the editor view. Null: it can't be.
    const OnFrameDef* onFrame{nullptr};

    // Rendering (effects only).
    EffectPass (*pass)(const Node&){nullptr};
    /// GLSL run for each pass of this type, inside the video chain shader's loop. It may change `color`
    /// (vec3, not clamped between passes) and `alpha` (float), and reads `param` (vec4: a, b,
    /// more[0], more[1]), `more` (vec4: more[2..5]), `flag` (bool) and the constant `lumaWeights`.
    const char* shader{nullptr};
};

/// The definition of `type`.
auto Def(NodeType type) -> const NodeDef&;
/// Every node type's definition, in NodeType order.
auto NodeDefs() -> std::span<const NodeDef>;
/// Tests only: puts `def` in place of its type's definition, and returns the one it replaced (to swap back).
/// Lets a test try a kind of node no real type is yet, like one with two Number outputs. Not thread-safe.
auto SwapDefForTests(NodeDef def) -> NodeDef;
/// The type whose jsonName, or one of its formerJsonNames, is `name`.
auto NodeTypeFromJson(std::string_view name) -> std::optional<NodeType>;

/// How errors and the canvas name `node` ("Video file").
auto Label(const Node& node) -> std::string;

/// Records "<Label>: <what> must be between <range>." unless low <= value <= high.
void CheckRange(std::vector<GraphError>& errors, const Node& node, const char* what, double value, double low, double high,
                const char* range);

/// CheckRange for each of `params` (a node type whose settings are all params): "<Label>: <label> must be
/// between <low> and <high>." with the label in lower case.
void CheckParamRanges(std::span<const ParamDef> params, const Node& node, std::vector<GraphError>& errors);

/// True if `node` makes a picture of its own with no video: a generator (IsGenerator), a Camera, a Draw field,
/// a Raymarch, an Image or a Text.
auto MakesOwnPicture(const Node& node) -> bool;

/// Walks upstream from `node` through effect nodes (and ISF shaders' and Blends' first input) to the node the chain starts from (a video source,
/// a Video switcher or a generator: IsGenerator). Null if the chain has no start yet or loops.
auto ChainStart(const Graph& graph, const Node* node) -> const Node*;
/// The node the viewport's picture starts from, before the effects on its way there (ChainStart of what's wired
/// into the viewport): a preset, a switcher, a video source or a generator. Null if nothing is.
auto ViewportStart(const Graph& graph) -> const Node*;

/// `node`'s params: its type's paramsFor, else its params.
auto ParamsFor(const Node& node) -> std::span<const ParamDef>;
/// The index in ParamsFor(node) of the param called `name`, or -1.
auto ParamIndex(const Node& node, std::string_view name) -> int;
/// `node`'s params that have a wire in: param index -> the SignalKey of the output it comes from.
auto WiredParams(const Graph& graph, const Node& node) -> std::vector<std::pair<int, std::string>>;

/// The value of every Number output in `graph` this frame. Number nodes run in wire order, so one whose
/// settings another moves sees that one's value of this frame.
auto EvaluateSignals(const Graph& graph, const SignalInputs& inputs) -> SignalValues;
/// `node`'s param `param` moved by `signal` around its own value, with the depth from Node::depths: along its
/// slider's track by (signal - 0.5) * depth of the track, clamped to the ends. A linear slider's value moves by
/// that much of high - low; a logarithmic one's moves evenly by ratio, as the slider spaces it (SliderPosition). A passThrough param's is `signal`
/// itself. A checkbox and a choice follow the signal outright, whatever their set value and depth: a checkbox
/// is on (high) from 0.5, a choice picks option round(signal * (high - low)) from low, the signal clamped to 0..1.
auto Modulate(const Node& node, int param, float signal) -> float;
/// Where `value` sits along `def`'s slider, 0..1, as ImGui draws the grab while the slider holds `shown`
/// (whose format sets the bottom of a logarithmic track: SliderFloor).
auto SliderPosition(const ParamDef& def, float value, float shown) -> float;
/// The value at `position` (0..1) along `def`'s slider while it holds `shown`: SliderPosition backwards. The
/// ends are low and high exactly.
auto ValueAtPosition(const ParamDef& def, float position, float shown) -> float;
/// Where a logarithmic slider's ratio spacing starts, as ImGui spaces it (from here up to high): low, or for a
/// low under the format's smallest step (Contrast's 0), that step: 0.01 for "%.2f", 1 for "%.0f", 0.001 with
/// no decimals given. The format is the one for `shown` (formatFor). Values at or below it sit at the bottom.
auto SliderFloor(const ParamDef& def, float shown) -> double;
/// The depth of `node`'s param `param` (Node::depths; 1 if not set).
auto DepthOf(const Node& node, int param) -> float;
/// What the engine renders for `node` this frame: a copy with each param in `wired` (param index -> the node
/// its modulation input is wired from) at its modulated value (Modulate). A param whose signal has no value
/// keeps the slider's. An effect then compiles the copy to its pass as usual (NodeDef::pass). An Event param is
/// 1 if its signal rose to 0.5 or above since `previous` (last frame's signals; one missing there was 0), else
/// 0; with no `previous`, it stays 0.
auto ModulatedNode(const Node& node, std::span<const std::pair<int, std::string>> wired, const SignalValues& signals,
                   const SignalValues* previous = nullptr) -> Node;
/// Whether a signal that was `before` last frame and is `now` this frame rose: from below 0.5 to 0.5 or above.
auto Rose(float before, float now) -> bool;
/// ModulatedNode with the wires of `graph`.
auto ModulatedNode(const Graph& graph, const Node& node, const SignalValues& signals) -> Node;

namespace nodes {

// One per node type, in model/nodes/. NodeDefs() collects them.
auto VideoSourceDef() -> NodeDef;
auto ContrastDef() -> NodeDef;
auto SaturationDef() -> NodeDef;
auto LumaGateDef() -> NodeDef;
auto OpacityDef() -> NodeDef;
auto MilkdropPresetDef() -> NodeDef;
auto SwitcherDef() -> NodeDef;
auto ViewportDef() -> NodeDef;
auto IsfShaderDef() -> NodeDef;
auto LfoDef() -> NodeDef;
auto AudioInDef() -> NodeDef;
auto EnvelopeDef() -> NodeDef;
auto BandDef() -> NodeDef;
auto MathDef() -> NodeDef;
auto ThresholdDef() -> NodeDef;
auto LogicDef() -> NodeDef;
auto BoxDef() -> NodeDef;
auto SphereDef() -> NodeDef;
auto PlaneDef() -> NodeDef;
auto TorusDef() -> NodeDef;
auto TransformDef() -> NodeDef;
auto JoinObjectsDef() -> NodeDef;
auto MaterialDef() -> NodeDef;
auto LightDef() -> NodeDef;
auto CameraDef() -> NodeDef;
auto PositionDef() -> NodeDef;
auto ConstantDef() -> NodeDef;
auto FieldMathDef() -> NodeDef;
auto NoiseDef() -> NodeDef;
auto DrawFieldDef() -> NodeDef;
auto OctavesDef() -> NodeDef;
auto RaymarchDef() -> NodeDef;
auto FieldShapeDef() -> NodeDef;
auto FieldGroundDef() -> NodeDef;
auto FieldSpaceDef() -> NodeDef;
auto FieldDistanceDef() -> NodeDef;
auto CellsDef() -> NodeDef;
auto FeedbackDef() -> NodeDef;
auto ExpressionDef() -> NodeDef;
auto GroupDef() -> NodeDef;
auto ImageDef() -> NodeDef;
auto BeatDef() -> NodeDef;
auto InvertDef() -> NodeDef;
auto ColourKeyDef() -> NodeDef;
auto BlendDef() -> NodeDef;
auto ParticlesDef() -> NodeDef;
auto TextDef() -> NodeDef;
auto PlacePictureDef() -> NodeDef;
auto PushPictureDef() -> NodeDef;
auto SmoothDef() -> NodeDef;
auto SpeedDef() -> NodeDef;

/// The parts every effect shares: one video input, one video output.
auto EffectBase(NodeType type, const char* jsonName, const char* idPrefix, const char* displayName, NodeParams defaults) -> NodeDef;

} // namespace nodes

} // namespace gv::model
