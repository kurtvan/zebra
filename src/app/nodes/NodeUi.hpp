#pragma once

// How each node type looks and behaves on the canvas: one file per type in app/nodes/, gathered by NodeUis().
// The node's model side (ports, rules, saving, rendering) is its NodeDef in model/nodes/.
//
// Nodes draw through NodeContext, an interface: GraphEditor implements it for the canvas, and the tests in
// tests/nodes/ implement it with a fake to check each node's title, state, inputs and controls.

#include "app/Help.hpp"
#include "app/Theme.hpp"
#include "app/nodes/ValueSlider.hpp"
#include "engine/SwitcherClock.hpp"
#include "model/Graph.hpp"
#include "model/Performance.hpp"
#include "model/nodes/NodeColours.hpp"
#include "model/nodes/NodeDef.hpp"

#include <imgui.h>

#include <filesystem>
#include <functional>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace gv::library {
class Library;
}

namespace gv::app {

struct ColourPickerState;

/// One input pin of a node: which input, what it takes, and its row label. Modulation inputs aren't rows:
/// their pins sit on their slider's row (Control::param).
struct InputSpec
{
    int input{0};
    std::string texture; //!< Preset texture inputs only.
    model::PortKind kind{model::PortKind::Picture};
    std::string label;
    bool choice{false};    //!< Its node chooses one of its inputs (a switcher): DrawChoiceRow.
    std::string
        clickNow{}; //!< What a click on the row does now, or why it does nothing; empty: not said.

    // A choice's.
    bool clickable{false}; //!< Its row is a button: NodeUi::inputClicked.
    double share{0.0};     //!< How much of the picture it is, 0 to 1.
    bool held{false};      //!< A click holds it.

    auto operator==(const InputSpec&) const -> bool = default;
};

/// A click on an input's row this frame.
enum class RowClick
{
    None,
    Single, //!< A click, or the first of a double-click.
    Double, //!< The second one.
};

/// The dot in a node's title bar.
enum class NodeState
{
    Idle,    //!< Grey: nothing to say.
    Empty,   //!< Dim: nothing chosen yet.
    Missing, //!< Red: its file isn't there.
    Ready,   //!< White: loaded and waiting to go live.
    Waiting, //!< Amber: live, but its video isn't playing yet.
    Live,    //!< Green: on screen.
};

struct NodeStatus
{
    NodeState state{NodeState::Idle};
    std::string tooltip;

    auto operator==(const NodeStatus&) const -> bool = default;
};

/// The dot's colour.
auto StateColor(NodeState state) -> ImVec4;

struct SyphonServer
{
    std::string appName;
    std::string serverName;
};

/// A preset node's browser (A6), as the canvas left it: not saved in the show, and not undone.
struct PresetBrowserState
{
    bool open{false};          //!< The node shows the browser.
    bool list{false};          //!< Names in a list, not a grid of pictures.
    bool wholeLibrary{false};  //!< The search looks through the whole library, not just the folder.
    std::string search;
    float folderScroll{0.f};   //!< The first folder row shown (fractions while scrolling).
    float presetScroll{0.f};   //!< The first row of presets shown.
};

/// What a picture node's preview shows: the node's own output, small.
struct NodePictureView {
    unsigned int texture{0}; //!< 0: it has none yet.
    float aspect{16.f / 9.f};
    bool seeThrough{false}; //!< Some of it may be transparent.
    std::string file;     //!< A preset's: the file it was drawn with.
    bool drawnNow{false}; //!< The live scene draws the node; else the picture is from when it did.
    /// During a fade: what the node makes of the preset going out, 0 if nothing. `mix` of `texture`
    /// goes over it.
    unsigned int fadingFrom{0};
    float mix{1.f};
};

/// What stands in a picture node's preview, in either graph.
struct NodePictureChoice {
    NodePictureView own;
    bool hasOwn{false};     //!< `own` is worth showing. If not, a preset shows the Library's.
    std::string presetFile; //!< A preset node's.
    const char* words{""};  //!< Why there's no picture, if the Library has none either.
};

/// What a node draws with and what it may do. Everything about the app around the canvas (the engine,
/// library, file dialogs, Syphon) comes through here, so a node can be tested without it.
class NodeContext
{
public:
    virtual ~NodeContext() = default;

    float width{0.f}; //!< Content width of the node being drawn.
    int control{-1};  //!< The index of the control being drawn (a Custom control opens its list with it).

    // The scene.
    virtual auto Performance() const -> const model::Performance& = 0;
    virtual auto SceneGraph() const -> const model::Graph& = 0;
    /// The whole scene, also for a node in a group, whose SceneGraph is what's in the group.
    virtual auto WholeScene() const -> const model::Graph&
    {
        return SceneGraph();
    }
    virtual auto Live() const -> bool = 0;                                //!< The scene is live.
    virtual auto IsLivePreset(const model::Node& node) const -> bool = 0; //!< This preset node is on screen.
    virtual auto IsLiveVideo(const model::Node& node) const -> bool = 0;  //!< This video source node is on screen.
    virtual auto SceneReady() const -> bool = 0;                          //!< Loaded, ready to go live.
    /// What Video node `node` plays, as "Video: <state>" text, and whether it's playing. Nullopt:
    /// nothing.
    virtual auto VideoState(const model::Node& node) const
        -> std::optional<std::pair<bool, std::string>> = 0;
    /// Switcher `node`, while its scene is live. Nullopt: not live (or not running).
    virtual auto Switcher(const model::Node& node) const -> std::optional<engine::SwitcherState> = 0;
    /// How many particles of Particles node `node` are alive, or scene3d::kNoParticleCanStart.
    /// Nullopt: it isn't playing.
    virtual auto ParticlesAlive(const model::Node& node) const -> std::optional<int> = 0;
    virtual auto FileExists(const std::filesystem::path& path) const -> bool = 0;
    /// Why `node` doesn't draw on its scene's last try: a preset that didn't load, a shader that didn't compile (the
    /// loader's or compiler's message), or "".
    virtual auto NodeError(const model::Node& node) const -> std::string = 0;
    /// This frame's value of every Number output in the scene (model::EvaluateSignals).
    virtual auto Signals() const -> model::SignalValues = 0;
    /// What the scene's Number outputs follow now: the running clock's position and the time.
    virtual auto SignalInputs() const -> model::SignalInputs = 0;
    /// The texture names `preset` samples.
    virtual auto TexturesOf(const std::filesystem::path& preset) -> const std::vector<std::string>& = 0;

    // Pictures (GL textures; 0 for none).
    /// What `node`'s preview shows. Nullopt: it shows none (previews are off, or it has no picture).
    virtual auto NodePicture(const model::Node& node) const -> std::optional<NodePictureView> = 0;
    /// The library's picture of `preset`, drawn from `min` to `max` (ImGui coordinates). While that's too small
    /// to see or off the canvas, the last picture stays but no new frames are rendered for it.
    virtual auto Thumbnail(const std::filesystem::path& preset, ImVec2 min, ImVec2 max) -> unsigned int = 0;

    // The library. Nullopt: the preset isn't in it.
    virtual auto IsFavourite(const std::filesystem::path& preset) const -> std::optional<bool> = 0;
    virtual void ToggleFavourite(const std::filesystem::path& preset) = 0;
    /// The library ids of this Mac's favourites.
    virtual auto FavouriteIds() const -> const std::set<std::string>& = 0;
    /// The indexed library, to step through it. Null: not indexed yet.
    virtual auto PresetLibrary() const -> const library::Library* = 0;
    /// Random numbers (the Random preset button).
    virtual auto Random() -> std::mt19937& = 0;

    // Edits.
    /// Edits `node` as one undo step; consecutive edits of the same field coalesce (a slider drag). Shows the
    /// errors if the edit is refused.
    virtual void Edit(const model::Node& node, const char* label, const char* field, const std::function<void(model::Node&)>& change) = 0;
    /// Edits `node` as one undo step of its own (a checkbox, a choice from a list).
    virtual void EditOnce(const model::Node& node, const char* label, const std::function<void(model::Node&)>& change) = 0;
    /// Ends a coalesced edit when the last item (a slider) is released.
    virtual void EndEditIfReleased() = 0;
    /// Ends a coalesced edit now, for what isn't one of Dear ImGui's items (the 3D graph).
    virtual void EndEdit() = 0;
    /// Edits the scene's graph as one undo step of its own. Shows the errors if it's refused.
    virtual void EditGraph(const std::function<void(model::Graph&)>& change, const char* label) = 0;
    /// Shows why something can't be done, near the pointer.
    virtual void ShowErrors(std::vector<model::GraphError> errors) = 0;
    /// Changes more than the graph (other scenes, say) as one undo step.
    virtual void EditPerformance(const std::function<void(model::Performance& performance, model::Graph& graph)>& change, const char* label) = 0;

    // The Mac.
    virtual auto ChooseFile(const char* title, const std::vector<std::string>& extensions) -> std::optional<std::filesystem::path> = 0;
    virtual void Reveal(const std::filesystem::path& path) = 0;
    virtual auto SyphonServers() -> std::vector<SyphonServer> = 0;

    // Playing.
    /// Shows `input` of switcher `node` and holds it there, or lets it carry on if that's the one held
    /// (SwitcherClock::ToggleHold). Not saved and not undone. Nothing happens unless the scene is live.
    virtual void ToggleSwitcherHold(const model::Node& node, int input) = 0;
    /// Lets the held switcher `node` carry on.
    virtual void ResumeSwitcher(const model::Node& node) = 0;
    /// Takes `node`'s scene live on the preset on `input` of its preset switcher, which carries on from there.
    virtual void GoLiveOnInput(const model::Node& node, int input) = 0;
    /// Clears ISF shader `node`'s buffers wherever its scene is loaded, so the shader starts fresh.
    virtual void ResetShader(const model::Node& node) = 0;

    // The canvas.
    /// A row with input pin `spec` of `node` at the left and its label. Says how it was clicked, if it's
    /// InputSpec::clickable.
    virtual auto InputRow(const model::Node& node, const InputSpec& spec) -> RowClick = 0;
    /// A modulation input's pin `spec`, alone at the start of its setting's row (a slider with Control::param).
    virtual void ParamPin(const model::Node& node, const InputSpec& spec) = 0;
    /// Opens the list of control `kind` (its index) of `node`, or the picker (kColourPopup):
    /// DrawNodePopup draws it, outside the zoomed canvas.
    virtual void OpenPopup(const model::Node& node, int kind) = 0;
    /// Explains the last item in plain words: a tooltip on a plain hover, the help box with Option held.
    virtual void Explain(const HelpText& help) = 0;
    /// Explains the last item with just `text`.
    void Tooltip(const char* text)
    {
        Explain({.what = text});
    }
    /// The scroll (wheel steps, up positive) over the area from `min` to `max` this frame. While the pointer is
    /// over that area, scrolling scrolls it instead of panning the canvas.
    virtual auto Wheel(ImVec2 min, ImVec2 max) -> float = 0;
    /// `node`'s preset browser, kept by the canvas from frame to frame.
    virtual auto PresetBrowser(const model::Node& node) -> PresetBrowserState& = 0;

    // Folded settings (NodeDef::folds). Which headings are open is kept by the canvas: not saved in
    // the show and not undone.
    virtual auto IsFoldOpen(const model::Node& node, const std::string& heading) const -> bool = 0;
    virtual void ToggleFold(const model::Node& node, const std::string& heading) = 0;
    /// Whether headings can be closed here. The Node settings pane shows every one open.
    virtual auto FoldsCanClose() const -> bool
    {
        return true;
    }
    /// The last item is the row of `node`'s closed heading: a wire let go on it opens it.
    virtual void NoteClosedFoldRow(const model::Node& node, const std::string& heading) = 0;

    // Colours. Which are opened up is kept as headings are, by NodeColour::label.
    /// Whether a colour is one row here (nodes/ColourRow.hpp). If not, it's its sliders: the 3D
    /// graph has no such row yet.
    virtual auto ShowsColourRows() const -> bool = 0;
    /// The app's one colour picker (nodes/ColourPicker.hpp).
    virtual auto ColourPicker() -> ColourPickerState& = 0;
};

/// One control in a node's body. Most are declared (a checkbox, a choice) and drawn by DrawNodeBody; `Custom`
/// ones draw themselves. A node's sliders are its params (model::ParamDef): `Params` puts their rows here.
struct Control
{
    enum class Kind
    {
        Inputs, //!< The node's input rows.
        /// A slider row per model::ParamsFor entry (or just `param`'s), each with its pin
        /// (ParamSlider).
        Params,
        Slider,   //!< A number: get/set, min..max. Hand-written only where it can't be a param yet.
        Checkbox, //!< On or off: get/set as 0 or 1.
        /// One of `options`: get/set the index. Radio buttons, or a button that opens a list.
        Choice,
        Text,   //!< A dim line: `text`.
        Custom, //!< `draw` draws it (and `popup` its list, if it opens one).
        Fold,   //!< A heading over folded settings, `label`: NodeControls adds it (NodeDef::folds).
        Colour, //!< A name and a swatch, `colour`: NodeControls adds it (NodeDef::colours).
    };
    Kind kind{Kind::Custom};
    const char* id{"##control"}; //!< The ImGui id, unique in the node.

    std::function<double(const model::Node&)> get{};   //!< Per-node controls (NodeUi::controlsFor) may capture.
    std::function<void(model::Node&, double)> set{};
    double min{0.0};
    double max{1.0};
    double (*maxFor)(const model::Node&){nullptr}; //!< A slider's max for this node; overrides max.
    bool integer{false}; //!< Whole numbers only. Its format still takes a double: "%.0f".
    bool logarithmic{false};
    const char* format{"%.2f"};                 //!< Slider format; formatFor overrides it.
    /// Sliders made by ParamSlider: the model::ParamsFor entry it edits. Its modulation pin starts the row and,
    /// while wired, the row also shows the modulated value (a marker on the slider) and the depth. -1: none.
    /// A `Params` control: the one param whose row goes here, so other controls can sit between; -1: all.
    int param{-1};
    /// The setting it edits, where that isn't a param: what NodeDef::folds calls it.
    const char* setting{nullptr};
    int changed{0};   //!< Fold: how many of its settings aren't at their defaults.
    bool open{false}; //!< Fold: all its settings show. Colour: so do the sliders it's made of.
    /// Colour: the one it shows. A slider under one: the colour it's part of.
    std::optional<model::NodeColour> colour{};
    const char* (*formatFor)(double){nullptr};  //!< The format for a value (contrast: decimals below 10).

    std::span<const char* const> options{}; //!< Choice labels, by index.
    bool radio{false};                    //!< Choice as radio buttons; else a button with a list.

    const char* label{nullptr};    //!< Checkbox label; Slider/Choice: text before it on the row ("Every").
    const char* undo{""};          //!< Undo label ("Change Contrast"); checkboxes: when turned on.
    const char* undoOff{nullptr};  //!< Checkboxes: the undo label when turned off; null: `undo`.
    const char* field{nullptr};    //!< Sliders: edits of this field coalesce while dragging.
    const char* tooltip{nullptr};
    bool sameLine{false};          //!< On the previous control's row.
    float width{0.f};              //!< 0: the rest of the row.

    bool (*visible)(const model::Node&){nullptr}; //!< Null: always shown.
    std::string (*text)(const model::Node&, NodeContext&){nullptr}; //!< Text controls; empty: not shown.
    bool warning{false};                                              //!< Text controls: red, not dim.

    void (*draw)(const model::Node&, NodeContext&){nullptr};  //!< Custom controls.
    void (*popup)(const model::Node&, NodeContext&){nullptr}; //!< Custom controls' list (OpenPopup with their index).
};

/// A folder (submenu) of the canvas's right-click "Add" menu. A node type names its folder (NodeUi::folder);
/// AddMenuFolders() is their order in the menu.
enum class AddFolder
{
    Unfiled, //!< Not filed yet: shown under "Other", and test_add_menu.cpp fails until it's given a folder.
    Video,
    Shaders, //!< "Presets & shaders".
    Scene3D, //!< "3D".
    Fields,
    FieldShapes, //!< "Shapes", inside Fields.
    Effects,
    Audio,
    Signals,
    Math,
    Routing,
};

/// An entry of the canvas's right-click "Add" menu.
struct AddItem
{
    const char* label{""};
    void (*configure)(model::Node&){nullptr}; //!< Applied after the defaults; null: none.
    bool (*available)(const model::Graph&){nullptr}; //!< Null: always offered.
};

/// Everything the canvas knows about one node type.
struct NodeUi
{
    model::NodeType type{model::NodeType::Viewport};
    float width{180.f};                        //!< Canvas width.
    ImVec4 Theme::* header{&Theme::nodeTitle}; //!< Title bar colour: which of the theme's.
    AddFolder folder{AddFolder::Unfiled};      //!< The Add menu folder its items are in.

    /// The title bar's text. Null: model::Label(node).
    std::string (*title)(const model::Node&, NodeContext&){nullptr};
    /// The title bar's dot. Null: Live while the scene is live, else Idle.
    NodeStatus (*status)(const model::Node&, NodeContext&){nullptr};
    /// The input rows, in order. Null: one row per input, labelled `inputLabel`.
    std::vector<InputSpec> (*inputs)(const model::Node&, NodeContext&){nullptr};
    const char* inputLabel{"Input"};
    /// A clickable input's row was clicked. Null: nothing happens.
    void (*inputClicked)(const model::Node&, int input, RowClick, NodeContext&){nullptr};

    /// The preset file whose Library picture the preview shows until the node has one of its own.
    /// Null: the type has none.
    std::filesystem::path (*libraryPicture)(const model::Node&){nullptr};

    std::vector<Control> controls; //!< The body below the title bar, top to bottom.
    /// The body for this node, in place of `controls` (an ISF shader's come from its file). Null: `controls`.
    std::vector<Control> (*controlsFor)(const model::Node&, NodeContext&){nullptr};
    std::vector<AddItem> addItems; //!< Empty: not in the Add menu.
};

/// The canvas's definition of `type`.
auto Ui(model::NodeType type) -> const NodeUi&;
/// Every node type's, in NodeType order.
auto NodeUis() -> std::span<const NodeUi>;

// Through the type's definition.
auto NodeTitle(const model::Node& node, NodeContext& context) -> std::string;
auto NodeStatusOf(const model::Node& node, NodeContext& context) -> NodeStatus;
auto NodeInputs(const model::Node& node, NodeContext& context) -> std::vector<InputSpec>;
/// An output's name as the canvas shows it: "phase" is "Phase".
auto OutputLabel(std::string_view name) -> std::string;
/// "on" or "off", or the option's name: what `value` means to a checkbox or a choice.
auto NameOfValue(const Control& control, float value) -> const char*;
/// A `Params` control for just param `param`'s row, so other controls can sit between a node's params.
inline auto ParamRow(int param) -> Control
{
    Control control;
    control.kind = Control::Kind::Params;
    control.param = param;
    return control;
}
/// A line under a Number node's sliders: the number it gives now, "now 0.25".
auto NumberNowControl(const char* tooltip) -> Control;
/// A heading over a node's sliders from the param called `firstParam` on.
struct SliderHeading {
    std::string_view firstParam;
    const char* id; //!< Control::id.
    std::string (*text)(const model::Node&, NodeContext&);
};
/// Appends a row for each param of `type`, in order, with `headings` between them.
void AddSlidersUnderHeadings(std::vector<Control>& controls,
                             model::NodeType type,
                             std::span<const SliderHeading> headings);
/// The slider for `node`'s param `param` (NodeDef::params), all from its ParamDef: what a `Params` control
/// draws, one per param.
auto ParamSlider(const model::Node& node, int param) -> Control;
/// `node`'s slider `control` as it's drawn: its range, how it runs and what it shows.
auto SliderSpecOf(const model::Node& node, const Control& control) -> ValueSliderSpec;
/// The slider for how far a wire moves a setting.
auto AmountSliderSpec() -> ValueSliderSpec;
/// Sets `node`'s slider `control`, or how far its wire moves it, as dragging that does: one undo
/// step until the edit is ended.
void SetSlider(const model::Node& node, const Control& control, double value, NodeContext& context);
void SetAmount(const model::Node& node, const Control& control, float amount, NodeContext& context);
/// The controls the node shows now: its type's controlsFor, else its controls. A `Params` control
/// becomes its sliders, those of a colour become one row, and folded settings go under their
/// headings.
auto NodeControls(const model::Node& node, NodeContext& context) -> std::vector<Control>;
/// What `node`'s preview shows. Nullopt: it shows none (NodeContext::NodePicture).
auto ChooseNodePicture(const model::Node& node, const NodeContext& context)
    -> std::optional<NodePictureChoice>;
/// The node's own picture under its title bar, if its preview shows one (NodePicture.cpp).
void DrawNodePicture(const model::Node& node, NodeContext& context);
/// The node's controls (and input rows), below its title bar.
void DrawNodeBody(const model::Node& node, NodeContext& context);
/// Only `controls[index]`, of NodeControls, as wide as `context` says: the 3D graph has a row for
/// each.
void DrawNodeControl(const model::Node& node,
                     const std::vector<Control>& controls,
                     int index,
                     NodeContext& context);
/// The list control `kind` opened (Choice or Custom).
void DrawNodePopup(const model::Node& node, int kind, NodeContext& context);

namespace nodes {

auto VideoSourceUi() -> NodeUi;
auto ContrastUi() -> NodeUi;
auto SaturationUi() -> NodeUi;
auto LumaGateUi() -> NodeUi;
auto OpacityUi() -> NodeUi;
auto MilkdropPresetUi() -> NodeUi;
auto SwitcherUi() -> NodeUi;
/// How much of the picture comes through `wire`, 0 to 1: more than 0 only for a wire into an input its live
/// switcher shows.
auto ShareThroughWire(const model::Wire& wire, const NodeContext& context) -> double;
auto ViewportUi() -> NodeUi;
auto IsfShaderUi() -> NodeUi;
auto LfoUi() -> NodeUi;
auto AudioInUi() -> NodeUi;
auto EnvelopeUi() -> NodeUi;
auto BandUi() -> NodeUi;
auto MathUi() -> NodeUi;
auto ThresholdUi() -> NodeUi;
/// Whether a node with an on/off output is on now: a lit dot and "on = 1", or a dim one and "off = 0".
void DrawOnOff(const model::Node& node, NodeContext& context);
auto LogicUi() -> NodeUi;
/// The 3D nodes' title bars: purple, like their wires.
inline constexpr ImVec4 Theme::* kHeader3D = &Theme::nodeTitle3D;
auto BoxUi() -> NodeUi;
auto SphereUi() -> NodeUi;
auto PlaneUi() -> NodeUi;
auto TorusUi() -> NodeUi;
auto TransformUi() -> NodeUi;
auto JoinObjectsUi() -> NodeUi;
auto MaterialUi() -> NodeUi;
auto LightUi() -> NodeUi;
auto CameraUi() -> NodeUi;
/// The field nodes' title bars: teal, like their wires.
inline constexpr ImVec4 Theme::* kHeaderField = &Theme::nodeTitleField;
auto PositionUi() -> NodeUi;
auto ConstantUi() -> NodeUi;
auto FieldMathUi() -> NodeUi;
auto NoiseUi() -> NodeUi;
auto DrawFieldUi() -> NodeUi;
auto OctavesUi() -> NodeUi;
auto FieldSpaceUi() -> NodeUi;
auto FieldDistanceUi() -> NodeUi;
auto CellsUi() -> NodeUi;
auto ExpressionUi() -> NodeUi;
auto ImageUi() -> NodeUi;
auto BeatUi() -> NodeUi;
auto InvertUi() -> NodeUi;
auto ColourKeyUi() -> NodeUi;
auto BlendUi() -> NodeUi;
auto ParticlesUi() -> NodeUi;
auto TextUi() -> NodeUi;
auto PlacePictureUi() -> NodeUi;
auto SmoothUi() -> NodeUi;
auto SpeedUi() -> NodeUi;
/// The Beat node's tempo as its readout shows it: "138 BPM", or "— BPM" before any is known.
struct BeatTempoReadout {
    std::string text;
    bool locked{false}; //!< Off: drawn dimmed, the tempo held since the beat was lost.
};
/// The readout for the Beat node `node`, from the engine's numbers (SignalInputs::levels).
auto ReadBeatTempo(const model::SignalValues& levels, const std::string& node) -> BeatTempoReadout;
auto RaymarchUi() -> NodeUi;
auto FieldShapeUi() -> NodeUi;
auto FieldGroundUi() -> NodeUi;
auto GroupUi() -> NodeUi;

/// Control get/set for one field of `Params` (a pointer to member): a number, or a bool as 0 or 1.
template <class Params, auto Member>
auto ParamGet(const model::Node& node) -> double
{
    return static_cast<double>(model::ParamsOf<Params>(node).*Member);
}
template <class Params, auto Member>
void ParamSet(model::Node& node, double value)
{
    auto& field = model::ParamsOf<Params>(node).*Member;
    field = static_cast<std::remove_reference_t<decltype(field)>>(value);
}

} // namespace nodes

} // namespace gv::app
