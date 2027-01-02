#include "app/nodes/NodeUi.hpp"
#include "app/Help.hpp"
#include "app/nodes/ColourPicker.hpp"
#include "app/nodes/ColourRow.hpp"
#include "app/nodes/SettingFolds.hpp"
#include "app/nodes/SliderText.hpp"
#include "app/nodes/ValueSlider.hpp"

#include "app/Widgets.hpp"
#include "app/WireLook.hpp"
#include "model/nodes/NodeDef.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <span>

namespace gv::app {

using model::NodeType;

namespace {

auto BuildUis() -> std::array<NodeUi, model::kNodeTypeCount>
{
    std::array<NodeUi, model::kNodeTypeCount> uis = {
        nodes::VideoSourceUi(), nodes::ContrastUi(),    nodes::SaturationUi(),
        nodes::LumaGateUi(),    nodes::OpacityUi(),     nodes::MilkdropPresetUi(),
        nodes::SwitcherUi(),    nodes::ViewportUi(),    nodes::IsfShaderUi(),
        nodes::LfoUi(),         nodes::AudioInUi(),     nodes::EnvelopeUi(),
        nodes::BandUi(),        nodes::MathUi(),        nodes::ThresholdUi(),
        nodes::LogicUi(),       nodes::BoxUi(),         nodes::LightUi(),
        nodes::CameraUi(),      nodes::PositionUi(),    nodes::ConstantUi(),
        nodes::FieldMathUi(),   nodes::NoiseUi(),       nodes::DrawFieldUi(),
        nodes::OctavesUi(),     nodes::RaymarchUi(),    nodes::FieldSpaceUi(),
        nodes::ExpressionUi(),  nodes::GroupUi(),       nodes::ImageUi(),
        nodes::BeatUi(),        nodes::InvertUi(),      nodes::ColourKeyUi(),
        nodes::BlendUi(),       nodes::SphereUi(),      nodes::PlaneUi(),
        nodes::TorusUi(),       nodes::TransformUi(),   nodes::JoinObjectsUi(),
        nodes::ParticlesUi(),   nodes::TextUi(),        nodes::MaterialUi(),
        nodes::FieldShapeUi(),  nodes::FieldGroundUi(), nodes::PlacePictureUi(),
        nodes::SmoothUi(),      nodes::SpeedUi(),       nodes::FieldDistanceUi(),
        nodes::CellsUi(),       nodes::FeedbackUi(),    nodes::PushPictureUi(),
    };
    // Ui() indexes by type, so each definition must sit at its own type's index.
    for (int i = 0; i < model::kNodeTypeCount; ++i)
    {
        if (static_cast<int>(uis[static_cast<size_t>(i)].type) != i)
            std::abort();
    }
    return uis;
}

auto Uis() -> const std::array<NodeUi, model::kNodeTypeCount>&
{
    static const auto uis = BuildUis();
    return uis;
}

auto Visible(const Control& control, const model::Node& node) -> bool
{
    return control.visible == nullptr || control.visible(node);
}

/// The width left for `controls[index]` on its row: the node's width less what's already on the row and the
/// fixed-width controls after it on the same row. Hidden ones don't count, nor end the row.
auto RemainingWidth(std::span<const Control> controls,
                    size_t index,
                    const model::Node& node,
                    float rowStart,
                    float nodeWidth) -> float
{
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    float after = 0.f;

    for (size_t next = index + 1; next < controls.size(); ++next)
    {
        if (!Visible(controls[next], node))
            continue;

        if (!controls[next].sameLine)
            break;

        after += controls[next].width + spacing;
    }

    return std::max(rowStart + nodeWidth - ImGui::GetCursorScreenPos().x - after, 20.f);
}

/// Explains the last item as `control`, by its setting's name if it has one.
void ExplainControl(const model::Node& node, const Control& control, NodeContext& context)
{
    if (control.tooltip == nullptr)
        return;

    const char* name = control.label != nullptr ? control.label : "";
    if (control.param >= 0)
        name = model::ParamsFor(node)[static_cast<size_t>(control.param)].label;

    context.Explain({.name = name, .what = control.tooltip});
}

/// The value the wire gives the setting this frame. Nullopt: the wire carries nothing.
auto ReadLiveValue(const model::Node& node,
                   const Control& control,
                   const model::Wire& modulator,
                   NodeContext& context) -> std::optional<float>
{
    const auto signals = context.Signals();
    const auto signal = signals.find(model::SignalKey(modulator));

    if (signal == signals.end())
        return std::nullopt;

    return model::Modulate(node, control.param, signal->second);
}

/// After a modulated checkbox or choice, on its row: what the wire picks this frame. It follows the wire
/// outright, so it has no amount.
void DrawFollowed(const model::Node& node,
                  const Control& control,
                  const model::Wire& modulator,
                  NodeContext& context)
{
    constexpr const char* kSwitchHelp =
        "The wire switches it: on when its number is 0.5 or more, off below.";
    constexpr const char* kChoiceHelp = "The wire picks the option: 0 is the first, 1 is the "
                                        "last, and the others are spread between.";

    const std::optional<float> value = ReadLiveValue(node, control, modulator, context);
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();

    if (value)
        ImGui::TextColored(kNumberWire, "now %s", NameOfValue(control, *value));
    else
        ImGui::TextDisabled("wired");

    context.Tooltip(control.kind == Control::Kind::Checkbox ? kSwitchHelp : kChoiceHelp);
}

/// How far along the track just drawn `value` sits, 0..1. A slider may have a logarithmic track
/// over a setting a wire moves evenly (Speed's, finest around 0), so ask ImGui where it put it.
auto TrackPosition(const model::Node& node, const Control& control, float value) -> float
{
    const model::ParamDef& def = model::ParamsFor(node)[static_cast<size_t>(control.param)];

    if (!control.logarithmic || def.logarithmic)
        return model::SliderPosition(def, value, def.get(node, def));

    const float grab = ImGui::GetStyle().GrabMinSize;
    const float usable = std::max(1.f, ImGui::GetItemRectSize().x - 4.f - grab);
    const float deadzone = ImGui::GetStyle().LogSliderDeadzone * 0.5f / usable;
    const float epsilon = 0.01f; // ImGui's for a "%.2f" slider

    return ImGui::ScaleRatioFromValueT<double, double, double>(
        ImGuiDataType_Double, value, control.min, control.max, epsilon, deadzone);
}

/// Marks `value` on the slider just drawn, at its top and bottom edges so the number stays clear.
void DrawLiveMarker(const model::Node& node, const Control& control, float value)
{
    constexpr float kNotch = 4.f;

    // On the track as ImGui spaces it for the slider's own value, so it lines up with the grab.
    const float position = TrackPosition(node, control, value);
    const float grab = 2.f + ImGui::GetStyle().GrabMinSize * 0.5f; // the grab centre's end stop

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const float x = min.x + grab + position * (max.x - min.x - 2.f * grab);
    const ImU32 colour = ImGui::GetColorU32(WireColor(model::PortKind::Number));

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddLine(ImVec2(x, min.y), ImVec2(x, min.y + kNotch), colour, 2.f);
    draw->AddLine(ImVec2(x, max.y - kNotch), ImVec2(x, max.y), colour, 2.f);
}

/// The slider for how far the wire moves the setting, `width` wide.
void DrawAmountSlider(const model::Node& node,
                      const Control& control,
                      float width,
                      NodeContext& context)
{
    double amount = model::DepthOf(node, control.param);

    ImGui::SetNextItemWidth(width);
    const bool changed = DrawValueSlider(AmountSliderSpec(), amount);

    if (changed)
        SetAmount(node, control, static_cast<float>(amount), context);

    context.EndEditIfReleased();
    context.Tooltip("How far the wire moves the setting, either side of the slider. Below 0 it "
                    "moves it the other way.");
}

/// The room the live value can need: the wider of the setting's two ends, so the row under the
/// slider doesn't shift as the value moves.
auto MeasureLiveValue(const model::Node& node, const Control& control) -> float
{
    const double max = control.maxFor != nullptr ? control.maxFor(node) : control.max;
    float widest = ImGui::CalcTextSize(DescribeLiveValue(control.format, std::nullopt).c_str()).x;

    for (const double end : {control.min, max})
    {
        const char* format = control.formatFor != nullptr ? control.formatFor(end) : control.format;
        const std::string text = DescribeLiveValue(format, end);
        widest = std::max(widest, ImGui::CalcTextSize(text.c_str()).x);
    }

    return widest;
}

/// Under a wired slider: what the setting is this frame, then how far the wire moves it.
void DrawModulatedSlider(const model::Node& node,
                         const Control& control,
                         const model::Wire& modulator,
                         NodeContext& context)
{
    const auto live = ReadLiveValue(node, control, modulator, context);
    const float left = ImGui::GetItemRectMin().x;
    const float right = ImGui::GetItemRectMax().x;

    if (live)
        DrawLiveMarker(node, control, *live);

    const bool ownFormat = control.formatFor != nullptr;
    const char* format = ownFormat ? control.formatFor(live.value_or(0.f)) : control.format;
    const std::optional<double> shown = live ? std::optional<double>(*live) : std::nullopt;
    const std::string text = DescribeLiveValue(format, shown);

    ImGui::SetCursorScreenPos(ImVec2(left, ImGui::GetCursorScreenPos().y));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(live ? kNumberWire : kDim, "%s", text.c_str());
    context.Tooltip("Where the wire has the setting right now.");
    // Beside the live value where the word and number fit; on a narrow node, on a line of its own.
    const float after = MeasureLiveValue(node, control) + ImGui::GetStyle().ItemSpacing.x;
    const float beside = right - left - after;
    const bool fitsBeside = ImGui::CalcTextSize("amount -0.00").x <= beside;

    if (fitsBeside)
        ImGui::SameLine(0.f, left + after - ImGui::GetItemRectMax().x);
    else
        ImGui::SetCursorScreenPos(ImVec2(left, ImGui::GetCursorScreenPos().y));

    DrawAmountSlider(node, control, fitsBeside ? beside : right - left, context);
}

/// The number wired into a setting that is the wire's number itself: shown, not a slider to drag.
void DrawWiredNumber(const model::Node& node,
                     const Control& control,
                     const model::Wire& modulator,
                     NodeContext& context)
{
    const auto signals = context.Signals();
    const auto signal = signals.find(model::SignalKey(modulator));
    ImGui::AlignTextToFramePadding();

    if (signal != signals.end())
        ImGui::TextColored(kNumberWire, control.format, static_cast<double>(signal->second));
    else
        ImGui::TextDisabled("%s", model::ParamsFor(node)[static_cast<size_t>(control.param)].label);
}

/// The setting's own slider, `width` wide.
void DrawSettingSlider(const model::Node& node,
                       const Control& control,
                       float width,
                       NodeContext& context)
{
    double value = control.get(node);
    ImGui::SetNextItemWidth(width);
    const bool changed = DrawValueSlider(SliderSpecOf(node, control), value);

    if (changed)
        SetSlider(node, control, value, context);

    context.EndEditIfReleased();
}

/// A slider and, with a wire into it (`modulator`), what the wire does to it.
void DrawSliderRow(const model::Node& node,
                   const Control& control,
                   const model::Wire* modulator,
                   float width,
                   NodeContext& context)
{
    const bool wired = modulator != nullptr;
    const bool isWiresNumber =
        wired && model::ParamsFor(node)[static_cast<size_t>(control.param)].passThrough;

    if (isWiresNumber)
    {
        DrawWiredNumber(node, control, *modulator, context);
        return;
    }

    DrawSettingSlider(node, control, width, context);
    ExplainControl(node, control, context);

    if (wired)
        DrawModulatedSlider(node, control, *modulator, context);
}

/// One row per input: its pin and label (drawn by the canvas), then its tooltip on hover. A click on a
/// row goes to the node type's handler, if it has one (a switcher holds that input).
void DrawInputRows(const model::Node& node, NodeContext& context)
{
    const auto& onClick = Ui(node.type).inputClicked;

    for (const auto& spec : NodeInputs(node, context))
    {
        const RowClick click = context.InputRow(node, spec);

        context.Explain(
            {.name = spec.label, .what = model::InputHelp(node, spec.input), .now = spec.clickNow});

        if (click != RowClick::None && onClick != nullptr)
            onClick(node, spec.input, click, context);
    }
}

/// The open list of a choice's options. Each says what the choice is for.
void DrawOptionList(const model::Node& node, const Control& control, NodeContext& context)
{
    const int current = static_cast<int>(control.get(node));
    const auto set = control.set; // copied: an edit may replace the node its controls came from
    const char* what = control.tooltip != nullptr ? control.tooltip : "Click to choose it.";

    for (int i = 0; i < static_cast<int>(control.options.size()); ++i)
    {
        const char* option = control.options[static_cast<size_t>(i)];

        if (ImGui::Selectable(option, i == current) && i != current)
            context.EditOnce(node, control.undo, [&](model::Node& n) { set(n, i); });

        ExplainItemWithOption({.name = option, .what = what});
    }
}

/// A choice's button, which opens the list of its options.
void DrawListButton(const model::Node& node,
                    const Control& control,
                    float width,
                    NodeContext& context)
{
    const int current = static_cast<int>(control.get(node));
    const bool valid = current >= 0 && current < static_cast<int>(control.options.size());
    const char* shown = valid ? control.options[static_cast<size_t>(current)] : "?";

    if (ImGui::Button((std::string(shown) + control.id).c_str(), ImVec2(width, 0.f)))
        context.OpenPopup(node, context.control);

    ExplainControl(node, control, context);
}

void DrawRadioButtons(const model::Node& node, const Control& control, NodeContext& context)
{
    const auto set = control.set; // copied: an edit may replace the node its controls came from
    const int current = static_cast<int>(control.get(node));

    for (int i = 0; i < static_cast<int>(control.options.size()); ++i)
    {
        if (i > 0)
            ImGui::SameLine();

        const char* option = control.options[static_cast<size_t>(i)];
        if (ImGui::RadioButton(option, current == i) && i != current)
            context.EditOnce(node, control.undo, [&](model::Node& n) { set(n, i); });

        ExplainControl(node, control, context);
    }
}

void DrawCheckbox(const model::Node& node, const Control& control, NodeContext& context)
{
    const auto set = control.set; // copied, as above
    bool on = control.get(node) != 0.0;

    if (ImGui::Checkbox(control.label != nullptr ? control.label : control.id, &on))
    {
        const char* undo = on || control.undoOff == nullptr ? control.undo : control.undoOff;
        context.EditOnce(node, undo, [&](model::Node& n) { set(n, on ? 1.0 : 0.0); });
    }
    ExplainControl(node, control, context);
}

/// A dim or red line, wrapped to the node's width: a compiler message would otherwise run past its edge.
void DrawTextLine(const model::Node& node,
                  const Control& control,
                  float width,
                  NodeContext& context)
{
    const std::string text = control.text != nullptr ? control.text(node, context) : control.label;
    if (text.empty())
        return;

    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    ImGui::TextColored(control.warning ? kRed : kDim, "%s", text.c_str());
    ImGui::PopTextWrapPos();
    ExplainControl(node, control, context);
}

/// The pin at the start of a setting's row, and the wire into it, if there is one.
auto DrawSettingPin(const model::Node& node, const Control& control, NodeContext& context)
    -> const model::Wire*
{
    if (control.param < 0)
        return nullptr;

    const int input = model::ParamInput(node, control.param);
    const char* label = model::ParamsFor(node)[static_cast<size_t>(control.param)].label;
    context.ParamPin(node, {input, {}, model::PortKind::Number, label});
    ImGui::SameLine(0.f, 4.f);

    return context.SceneGraph().WireInto(node.id, input);
}

void DrawLabelBefore(const model::Node& node, const Control& control, NodeContext& context)
{
    const bool labelsItself = control.kind == Control::Kind::Checkbox ||
                              control.kind == Control::Kind::Text ||
                              control.kind == Control::Kind::Fold;
    if (control.label == nullptr || labelsItself)
        return;

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(control.label);
    ExplainControl(node, control, context);
    ImGui::SameLine();
}

/// The control's own widget, `width` wide. `modulator`: the wire into its setting, if there is one.
void DrawWidget(const model::Node& node,
                const Control& control,
                const model::Wire* modulator,
                float width,
                NodeContext& context)
{
    switch (control.kind)
    {
        case Control::Kind::Inputs:
            DrawInputRows(node, context);
            break;
        case Control::Kind::Slider:
            DrawSliderRow(node, control, modulator, width, context);
            break;
        case Control::Kind::Checkbox:
            DrawCheckbox(node, control, context);
            break;
        case Control::Kind::Choice:
            if (control.radio)
                DrawRadioButtons(node, control, context);
            else
                DrawListButton(node, control, width, context);
            break;
        case Control::Kind::Text:
            DrawTextLine(node, control, width, context);
            break;
        case Control::Kind::Custom:
            control.draw(node, context);
            ExplainControl(node, control, context);
            break;
        case Control::Kind::Fold:
            nodes::DrawFoldHeading(node, control, context);
            break;
        case Control::Kind::Colour:
            nodes::DrawColourRow(node, control, context);
            break;
        case Control::Kind::Params:
            break; // NodeControls has made it the param sliders
    }
}

/// `isAlone`: on a line of its own, as wide as the node, whatever's beside it on the 2D graph.
void DrawControl(const std::vector<Control>& controls,
                 size_t index,
                 const model::Node& node,
                 NodeContext& context,
                 float& rowStart,
                 bool isAlone = false)
{
    const Control& control = controls[index];
    const bool joinsRow = control.sameLine && !isAlone;
    const bool hasOwnWidth = control.width > 0.f && !isAlone;
    const size_t onRow = isAlone ? index + 1 : controls.size();

    if (joinsRow)
        ImGui::SameLine();
    else
        rowStart = ImGui::GetCursorScreenPos().x;

    ImGui::PushID(static_cast<int>(index));
    context.control = static_cast<int>(index);

    const model::Wire* modulator = DrawSettingPin(node, control, context);
    DrawLabelBefore(node, control, context);

    const float rest = hasOwnWidth ? control.width
                                   : RemainingWidth(std::span(controls).first(onRow), index, node,
                                                    rowStart, context.width);
    // A wired checkbox or choice shares its row with what the wire picks. Anything else keeps it all.
    const bool followsWire =
        control.kind == Control::Kind::Checkbox || control.kind == Control::Kind::Choice;
    const bool sharesRow = modulator != nullptr && followsWire;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float width = sharesRow ? std::floor((rest - spacing) * 0.6f) : rest;

    DrawWidget(node, control, modulator, width, context);

    if (sharesRow)
        DrawFollowed(node, control, *modulator, context);

    context.control = -1;
    ImGui::PopID();
}

/// Whether param `param` has a row now. One that does nothing as things are is hidden, unless it's
/// wired: its wire needs a pin to plug into.
auto ShowsParam(const model::Node& node, int param, NodeContext& context) -> bool
{
    const model::ParamDef& def = model::ParamsFor(node)[static_cast<size_t>(param)];
    const model::Graph& graph = context.SceneGraph();
    const bool isVisible = def.visible == nullptr || def.visible(node);

    // Most settings: no need to look through the scene's wires.
    if (isVisible && !def.shownWithInput)
        return true;

    if (isVisible && graph.WireInto(node.id, *def.shownWithInput) != nullptr)
        return true;

    return graph.Upstream(node.id, model::ParamInput(node, param)) != nullptr;
}

/// The rows a `Params` control stands for: every param's, or just param `only`'s (-1: every one).
void AppendParamRows(std::vector<Control>& controls,
                     const model::Node& node,
                     int only,
                     NodeContext& context)
{
    const int count = static_cast<int>(model::ParamsFor(node).size());

    for (int param = 0; param < count; ++param)
    {
        const bool isAsked = only < 0 || param == only;

        if (isAsked && ShowsParam(node, param, context))
            controls.push_back(ParamSlider(node, param));
    }
}

} // namespace

auto StateColor(NodeState state) -> ImVec4
{
    switch (state)
    {
        case NodeState::Empty:
            return kDim;
        case NodeState::Missing:
            return kRed;
        case NodeState::Ready:
            return CurrentTheme().ready;
        case NodeState::Waiting:
            return kAmber;
        case NodeState::Live:
            return kGreen;
        case NodeState::Idle:
            break;
    }
    return CurrentTheme().idle;
}

auto Ui(NodeType type) -> const NodeUi&
{
    return Uis()[static_cast<size_t>(type)];
}

auto NodeUis() -> std::span<const NodeUi>
{
    return Uis();
}

auto NodeTitle(const model::Node& node, NodeContext& context) -> std::string
{
    const NodeUi& ui = Ui(node.type);
    return ui.title != nullptr ? ui.title(node, context) : model::Label(node);
}

auto NodeStatusOf(const model::Node& node, NodeContext& context) -> NodeStatus
{
    const NodeUi& ui = Ui(node.type);
    if (ui.status != nullptr)
        return ui.status(node, context);
    return context.Live() ? NodeStatus{NodeState::Live, "The scene is live."} : NodeStatus{};
}

auto NodeInputs(const model::Node& node, NodeContext& context) -> std::vector<InputSpec>
{
    const NodeUi& ui = Ui(node.type);
    if (ui.inputs != nullptr)
        return ui.inputs(node, context);
    std::vector<InputSpec> inputs;
    for (int i = 0; i < model::ParamInput(node, 0); ++i)
        inputs.push_back({i, {}, *model::InputKind(node, i), ui.inputLabel});
    return inputs;
}

auto OutputLabel(std::string_view name) -> std::string
{
    std::string label(name);
    if (!label.empty())
        label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
    return label;
}

auto NameOfValue(const Control& control, float value) -> const char*
{
    if (control.kind == Control::Kind::Checkbox)
        return value >= 0.5f ? "on" : "off";

    const float option = std::max(value - static_cast<float>(control.min), 0.f);
    const auto index = static_cast<size_t>(option);
    return index < control.options.size() ? control.options[index] : "?";
}

auto ParamSlider(const model::Node& node, int param) -> Control
{
    const model::ParamDef& def = model::ParamsFor(node)[static_cast<size_t>(param)];
    Control slider;
    slider.param = param;
    if (def.lost) // a note in its place, after the pin its wire keeps
    {
        slider.kind = Control::Kind::Text;
        slider.warning = true;
        slider.label = def.tooltip;
        return slider;
    }
    if (def.kind == model::ParamKind::Event) // nothing to set: its name after its pin, and what a wire does
    {
        slider.kind = Control::Kind::Text;
        slider.label = def.label;
        slider.tooltip = def.tooltip;
        return slider;
    }
    slider.kind = def.kind == model::ParamKind::Checkbox ? Control::Kind::Checkbox
                  : def.kind == model::ParamKind::Choice ? Control::Kind::Choice
                                                         : Control::Kind::Slider;
    slider.label = def.kind != model::ParamKind::Slider ? def.label : nullptr;
    slider.options = def.options;
    slider.undoOff = def.undoOff;
    slider.id = "##param"; // each control has its own ImGui id scope (its index), so this needn't be unique
    // The node type keeps its params alive (ParamsFor), so the slider may point at this one.
    slider.get = [p = &def](const model::Node& n) { return static_cast<double>(p->get(n, *p)); };
    slider.set = [p = &def](model::Node& n, double value) { p->set(n, *p, static_cast<float>(value)); };
    slider.min = def.low;
    slider.max = def.high;
    slider.integer = def.integer;
    slider.logarithmic = def.logarithmic;
    slider.format = def.format;
    slider.formatFor = def.formatFor;
    slider.undo = def.undo;
    slider.field = def.name;
    slider.tooltip = def.tooltip;
    return slider;
}

void AddSlidersUnderHeadings(std::vector<Control>& controls,
                             model::NodeType type,
                             std::span<const SliderHeading> headings)
{
    const auto params = model::Def(type).params;

    for (int param = 0; param < static_cast<int>(params.size()); ++param)
    {
        const std::string_view name = params[static_cast<size_t>(param)].name;
        const auto heading = std::ranges::find(headings, name, &SliderHeading::firstParam);

        if (heading != headings.end())
        {
            Control text;
            text.kind = Control::Kind::Text;
            text.id = heading->id;
            text.text = heading->text;
            controls.push_back(text);
        }

        controls.push_back(ParamRow(param));
    }
}

auto SliderSpecOf(const model::Node& node, const Control& control) -> ValueSliderSpec
{
    const bool ownFormat = control.formatFor != nullptr;
    const double max = control.maxFor != nullptr ? control.maxFor(node) : control.max;

    return {.id = control.id,
            .min = control.min,
            .max = max,
            .format = ownFormat ? control.formatFor(control.get(node)) : control.format,
            // One that says something in place of a number ("cut") has a unit at its top end.
            .unitFormat = ownFormat ? control.formatFor(max) : control.format,
            .flags = control.logarithmic ? ImGuiSliderFlags_Logarithmic : ImGuiSliderFlags_None,
            .integer = control.integer};
}

auto AmountSliderSpec() -> ValueSliderSpec
{
    return {.id = "##depth", .min = -1.0, .max = 1.0, .format = "amount %.2f"};
}

void SetSlider(const model::Node& node, const Control& control, double value, NodeContext& context)
{
    const char* field = control.field != nullptr ? control.field : control.id;
    context.Edit(node, control.undo, field, [&](model::Node& n) { control.set(n, value); });
}

void SetAmount(const model::Node& node, const Control& control, float amount, NodeContext& context)
{
    const std::string name = model::ParamsFor(node)[static_cast<size_t>(control.param)].name;
    context.Edit(node, "Change Amount", ("depth:" + name).c_str(),
                 [&](model::Node& n) { n.depths[name] = amount; });
}

auto NodeControls(const model::Node& node, NodeContext& context) -> std::vector<Control>
{
    const NodeUi& ui = Ui(node.type);
    const bool madeForNode = ui.controlsFor != nullptr;
    std::vector<Control> controls;

    for (auto& control : madeForNode ? ui.controlsFor(node, context) : ui.controls)
    {
        if (control.kind == Control::Kind::Params)
            AppendParamRows(controls, node, control.param, context);
        else
            controls.push_back(std::move(control));
    }

    controls = nodes::GatherColours(node, std::move(controls), context);
    return nodes::FoldSettings(node, std::move(controls), context);
}

void DrawNodeBody(const model::Node& node, NodeContext& context)
{
    const auto controls = NodeControls(node, context);
    float rowStart = ImGui::GetCursorScreenPos().x;
    for (size_t i = 0; i < controls.size(); ++i)
    {
        if (Visible(controls[i], node))
            DrawControl(controls, i, node, context, rowStart);
    }
}

void DrawNodeControl(const model::Node& node,
                     const std::vector<Control>& controls,
                     int index,
                     NodeContext& context)
{
    float rowStart = 0.f;
    DrawControl(controls, static_cast<size_t>(index), node, context, rowStart, true);
}

void DrawNodePopup(const model::Node& node, int kind, NodeContext& context)
{
    if (kind == kColourPopup)
        return DrawColourPicker(node, context);

    const auto controls = NodeControls(node, context);
    const bool exists = kind >= 0 && kind < static_cast<int>(controls.size());

    if (!exists)
    {
        ImGui::CloseCurrentPopup();
        return;
    }

    const Control& control = controls[static_cast<size_t>(kind)];
    const bool isChoice = control.kind == Control::Kind::Choice;
    const bool hasOwnList = control.kind == Control::Kind::Custom && control.popup != nullptr;

    if (isChoice)
        DrawOptionList(node, control, context);
    else if (hasOwnList)
        control.popup(node, context);
    else
        ImGui::CloseCurrentPopup();
}

} // namespace gv::app
