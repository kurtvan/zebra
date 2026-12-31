// A node's outputs and controls as rows of its block (BlockRows.hpp).

#include "app/BlockRows.hpp"

#include "app/OffScreen.hpp"
#include "app/nodes/ColourRow.hpp"
#include "app/nodes/SliderText.hpp"
#include "graphview/Face.hpp"
#include "model/nodes/BandNode.hpp"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string_view>

namespace gv::app {

using graphview::BlockPin;
using graphview::BlockRow;
using graphview::BlockSetting;

namespace {

constexpr float kUsualBlockWidth = 2.f * graphview::kHalfWidth;
constexpr float kBlockMargins =
    2.f * graphview::kFaceMargin;                 // both sides of what's on a block's front
constexpr std::string_view kHeadingRow = "fold:"; // BlockRow::id of a heading, before its name

auto Print(const char* format, double value) -> std::string
{
    char text[128];
    std::snprintf(text, sizeof(text), format, value);
    return text;
}

/// The slider's format for `value`.
auto FormatFor(const Control& control, double value) -> const char*
{
    return control.formatFor != nullptr ? control.formatFor(value) : control.format;
}

// --- Rows that draw themselves today ------------------------------------------------------------

auto SignalOf(const model::Node& node, const LevelReading& level) -> float
{
    const auto found = level.signals.find(node.id);
    return found != level.signals.end() ? found->second : 0.f;
}

/// What stands in for a control that draws itself (Control::Kind::Custom): a line of text.
struct DrawnControl {
    std::string_view id; //!< Control::id.
    const char* name;
    /// The line, or "" while the control draws nothing. Null: just the name.
    std::string (*describe)(const model::Node&, const LevelReading&){nullptr};
    enum class Is
    {
        Control, //!< Drawn on the block itself where it can be used (Graph3DControls).
        Words,   //!< It only says something, and the line says it too.
        Panel    //!< Too big for the block: shown beside it.
    };
    Is is{Is::Control};
    bool staysInReach{false}; //!< BlockRow::staysInReach.
};

using model::Node;
using Level = LevelReading;

auto DescribeOnOff(const Node& node, const Level& level) -> std::string
{
    return SignalOf(node, level) >= 0.5f ? "on = 1" : "off = 0";
}

auto DescribeHold(const Node& node, const Level& level) -> std::string
{
    const auto now = level.context.Switcher(node);
    const bool isHeld = now && now->held >= 0;
    return isHeld ? "Held on " + std::to_string(now->held + 1) : "";
}

constexpr DrawnControl kDrawnControls[] = {
    {"##now", "Now",
     [](const Node& node, const Level& level) { return Print("now %.2f", SignalOf(node, level)); },
     DrawnControl::Is::Words},
    {"##value", "Answer",
     [](const Node& node, const Level& level) { return Print("= %.3f", SignalOf(node, level)); },
     DrawnControl::Is::Words},
    {"##state", "State", DescribeOnOff, DrawnControl::Is::Words},
    {"##output", "State", DescribeOnOff, DrawnControl::Is::Words},
    {"##tempo", "Tempo",
     [](const Node& node, const Level& level) {
         return nodes::ReadBeatTempo(level.context.SignalInputs().levels, node.id).text;
     },
     DrawnControl::Is::Words},
    {"##formula-row", "Formula",
     [](const Node& node, const Level&) {
         return "Formula: " + model::ParamsOf<model::ExpressionParams>(node).formula;
     }},
    {"##strip", "Range",
     [](const Node& node, const Level&) {
         return model::BandRangeText(model::ParamsOf<model::BandParams>(node));
     }},
    {"##hold", "Hold", DescribeHold},
    {"##browser", "Preset browser",
     [](const Node& node, const Level& level) {
         return std::string(level.context.PresetBrowser(node).open ? "Preset browser" : "");
     },
     DrawnControl::Is::Panel},
    {.id = "##stepping", .name = "Previous and next preset", .staysInReach = true},
    {"##buttons", "File buttons"},
    {"##restart", "Reset"},
    {"##file", "File"},
    {"##syphon", "Syphon source"},
    {"##text", "Words"},
    {"##font", "Font"},
    {"##track", "Track"},
    {"##ramp", "Colours"},
    {"##sliders", "Choose sliders"},
};

/// Null: the table has no such control.
auto FindDrawnControl(const Control& control) -> const DrawnControl*
{
    const auto known =
        std::ranges::find(kDrawnControls, std::string_view(control.id), &DrawnControl::id);
    return known != std::end(kDrawnControls) ? &*known : nullptr;
}

auto DrawsItself(const Control& control, DrawnControl::Is as) -> bool
{
    const DrawnControl* known =
        control.kind == Control::Kind::Custom ? FindDrawnControl(control) : nullptr;
    return known != nullptr && known->is == as;
}

auto StaysInReach(const Control& control) -> bool
{
    const DrawnControl* known =
        control.kind == Control::Kind::Custom ? FindDrawnControl(control) : nullptr;
    return known != nullptr && known->staysInReach;
}

/// The line of text for a control that draws itself. One the table lacks is told by its id, and
/// fails test_scene_blocks.cpp.
auto DescribeDrawnControl(const model::Node& node,
                          const Control& control,
                          const LevelReading& level) -> BlockRow
{
    BlockRow row{.id = control.id, .name = control.id, .text = control.id};
    const DrawnControl* known = FindDrawnControl(control);

    if (known == nullptr)
        return row;

    row.name = known->name;
    row.text = known->describe != nullptr ? known->describe(node, level) : known->name;
    return row;
}

// --- Settings -----------------------------------------------------------------------------------

/// What `value` reads as beside the setting's name: "0.20 s", "on", or an option.
auto NumberText(const Control& control, double value) -> std::string
{
    if (control.kind != Control::Kind::Slider)
        return NameOfValue(control, static_cast<float>(value));

    return Print(NumberFormat(FormatFor(control, value)).c_str(), value);
}

/// Where a slider on powers of ten starts, as ImGui has it: at `low`, or at the smallest number its
/// format can show.
auto SmallestOf(const Control& control, double value) -> double
{
    model::ParamDef track;
    track.low = std::max(static_cast<float>(control.min), 0.f);
    track.format = control.format;
    track.formatFor = control.formatFor;
    return model::SliderFloor(track, static_cast<float>(value));
}

auto ReadSetting(const model::Node& node, const Control& control) -> BlockSetting
{
    BlockSetting setting;
    setting.value = control.get(node);
    setting.low = control.min;
    setting.high = control.maxFor != nullptr ? control.maxFor(node) : control.max;
    setting.isWhole = control.integer;
    setting.isLogarithmic = control.logarithmic;
    setting.number = NumberText(control, setting.value);
    setting.text = setting.number;
    setting.options.assign(control.options.begin(), control.options.end());

    if (control.kind == Control::Kind::Slider)
        setting.text = Print(FormatFor(control, setting.value), setting.value);

    if (control.logarithmic)
        setting.smallest = SmallestOf(control, setting.value);

    return setting;
}

/// The wire into `node`'s input `input`, or null.
auto WireInto(const model::Node& node, int input, const LevelReading& level) -> const model::Wire*
{
    const auto wires = level.wiresInto.find(node.id);
    if (wires == level.wiresInto.end())
        return nullptr;

    const auto found = std::ranges::find_if(wires->second, [&](const model::Wire* wire) {
        return model::WireInput(level.context.SceneGraph(), *wire) == input;
    });
    return found != wires->second.end() ? *found : nullptr;
}

/// The value `wire` gives the setting of `param` now.
auto ReadValueNow(const model::Node& node,
                  int param,
                  const model::Wire& wire,
                  const LevelReading& level) -> std::optional<double>
{
    const auto signal = level.signals.find(model::SignalKey(wire));
    if (signal == level.signals.end())
        return std::nullopt;

    return model::Modulate(node, param, signal->second);
}

/// Fills in what a wire does to the setting of param `control.param`.
void ReadWhatMovesIt(BlockSetting& setting,
                     const model::Node& node,
                     const Control& control,
                     const LevelReading& level)
{
    const model::Wire* wire = WireInto(node, model::ParamInput(node, control.param), level);
    if (wire == nullptr)
        return;

    const model::ParamDef& def = model::ParamsFor(node)[static_cast<size_t>(control.param)];
    const bool hasAmount = def.kind == model::ParamKind::Slider && !def.passThrough;

    if (hasAmount)
        setting.amount = model::DepthOf(node, control.param);

    setting.now = ReadValueNow(node, control.param, *wire, level);
    if (setting.now)
        setting.nowNumber = NumberText(control, *setting.now);
}

/// The setting's name: the label beside it, or else the words its format has before the number.
auto NameOfSetting(const model::Node& node, const Control& control) -> std::string
{
    if (control.param >= 0)
        return model::ParamsFor(node)[static_cast<size_t>(control.param)].label;

    if (control.label != nullptr)
        return control.label;

    return control.kind == Control::Kind::Slider ? WordsAround(control.format).first : "";
}

// --- Rows ---------------------------------------------------------------------------------------

auto KindOfSetting(Control::Kind kind) -> std::optional<BlockRow::Kind>
{
    switch (kind)
    {
        case Control::Kind::Slider:
            return BlockRow::Kind::Slider;
        case Control::Kind::Choice:
            return BlockRow::Kind::Choice;
        case Control::Kind::Checkbox:
            return BlockRow::Kind::Checkbox;
        default:
            return std::nullopt;
    }
}

auto ReadHeading(const Control& control) -> BlockRow
{
    const bool saysChanged = !control.open && control.changed > 0;
    return {.kind = BlockRow::Kind::Heading,
            .id = std::string(kHeadingRow) + control.label,
            .name = control.label,
            .text = saysChanged ? std::to_string(control.changed) + " changed" : "",
            .isOpen = control.open};
}

/// A colour's name and swatch, with the id of a heading: it's opened as one.
auto ReadColourRow(const model::Node& node, const Control& control, const LevelReading& level)
    -> BlockRow
{
    const model::Rgb now = nodes::ColourNow(node, *control.colour, level.context);
    return {.kind = BlockRow::Kind::Colour,
            .id = RowIdOf(node, control),
            .name = control.colour->label,
            .isOpen = control.open,
            .colour = graphview::Vec3{now.red, now.green, now.blue}};
}

/// How tall `controls[index]` is when it's `width` wide: Dear ImGui lays it out where nothing can
/// be seen or clicked.
auto MeasureControl(const model::Node& node,
                    const std::vector<Control>& controls,
                    size_t index,
                    float width,
                    NodeContext& context) -> float
{
    context.width = width;
    const auto draw = [&] { DrawNodeControl(node, controls, static_cast<int>(index), context); };
    return MeasureOffScreen(draw).y;
}

/// How tall `controls[index]` is on a block. 0: it's rows of the block's own that show it.
auto HeightOnBlock(const model::Node& node,
                   const std::vector<Control>& controls,
                   size_t index,
                   const LevelReading& level) -> float
{
    const Control& control = controls[index];
    const bool isOneLine = control.kind == Control::Kind::Checkbox ||
                           control.kind == Control::Kind::Choice ||
                           control.kind == Control::Kind::Colour;
    if (!level.leavesRoomForControls)
        return 0.f;
    if (isOneLine)
        return ImGui::GetFrameHeight();
    if (!DrawsItself(control, DrawnControl::Is::Control))
        return 0.f;

    const float width = std::max(BlockWidthOf(node.type), kUsualBlockWidth) - kBlockMargins;
    return MeasureControl(node, controls, index, width, level.context);
}

/// The row of any control but the inputs, which are several.
auto ReadControl(const model::Node& node, const Control& control, const LevelReading& level)
    -> BlockRow
{
    if (control.kind == Control::Kind::Custom)
        return DescribeDrawnControl(node, control, level);
    if (control.kind == Control::Kind::Fold)
        return ReadHeading(control);
    if (control.kind == Control::Kind::Colour)
        return ReadColourRow(node, control, level);

    BlockRow row{.id = RowIdOf(node, control),
                 .name = NameOfSetting(node, control),
                 .isBesideLast = control.sameLine,
                 .isPartOfColour = control.colour.has_value()};
    const auto kind = KindOfSetting(control.kind);

    if (control.param >= 0)
        row.pin = BlockPin{row.id, graphview::Carries::Number};

    if (!kind)
    {
        row.text = control.text != nullptr ? control.text(node, level.context) : control.label;
        row.isWarning = control.warning;
        return row;
    }

    row.kind = *kind;
    row.setting = ReadSetting(node, control);

    if (control.param >= 0)
        ReadWhatMovesIt(*row.setting, node, control, level);

    return row;
}

auto PinRow(BlockRow::Kind kind, const std::string& pin, std::string name, model::PortKind carries)
    -> BlockRow
{
    return {.kind = kind,
            .id = pin,
            .name = std::move(name),
            .pin = BlockPin{pin, WireKindOf(carries)}};
}

void AppendInputs(std::vector<BlockRow>& rows, const model::Node& node, const LevelReading& level)
{
    for (const InputSpec& spec : NodeInputs(node, level.context))
    {
        rows.push_back(PinRow(BlockRow::Kind::Input, InputPinId(spec.input, spec.texture),
                              spec.label, spec.kind));
        if (spec.choice && level.leavesRoomForControls)
            rows.back().controlHeight = ImGui::GetFrameHeight();
    }
}

/// The row of `controls[index]`, unless it's a line that says nothing now.
void AppendControlRow(std::vector<BlockRow>& rows,
                      const model::Node& node,
                      const std::vector<Control>& controls,
                      size_t index,
                      const LevelReading& level)
{
    const Control& control = controls[index];
    BlockRow row = ReadControl(node, control, level);
    const bool saysNothing =
        row.kind == BlockRow::Kind::Text && row.text.empty() && !row.pin.has_value();
    if (saysNothing)
        return;

    if (level.leavesRoomForControls && DrawsItself(control, DrawnControl::Is::Panel))
        row = {.kind = BlockRow::Kind::Panel, .id = control.id};
    else
        row.controlHeight = HeightOnBlock(node, controls, index, level);

    row.staysInReach = row.controlHeight > 0.f && StaysInReach(control);
    rows.push_back(std::move(row));
}

} // namespace

auto WireKindOf(model::PortKind kind) -> graphview::Carries
{
    using graphview::Carries;
    constexpr Carries kByPortKind[] = {Carries::Picture, Carries::Number, Carries::Audio,
                                       Carries::Object, Carries::Field};
    return kByPortKind[static_cast<size_t>(kind)];
}

auto InputPinId(int input, const std::string& texture) -> std::string
{
    const std::string id = "in:" + std::to_string(input);
    return texture.empty() ? id : id + ":" + texture;
}

auto SettingPinId(const std::string& param) -> std::string
{
    return "set:" + param;
}

auto OutputPinId(const model::OutputDef& output) -> std::string
{
    return std::string("out:") + output.name;
}

auto PinIdInto(const model::Node& to, const model::Wire& wire) -> std::string
{
    if (!wire.param.empty())
        return SettingPinId(wire.param);

    const int param = wire.toInput - model::ParamInput(to, 0);
    const auto params = model::ParamsFor(to);
    const bool intoSetting = param >= 0 && param < static_cast<int>(params.size());

    if (intoSetting)
        return SettingPinId(params[static_cast<size_t>(param)].name);

    return InputPinId(wire.toInput, wire.textureName);
}

auto FindPin(const model::Node& node, const std::string& id, bool isInput) -> std::optional<WireEnd>
{
    if (!isInput)
    {
        const auto outputs = model::Outputs(node);
        const auto output = std::ranges::find(outputs, id, OutputPinId);
        if (output == outputs.end())
            return std::nullopt;
        return WireEnd{node.id, true, static_cast<int>(output - outputs.begin()), {}};
    }

    const auto params = model::ParamsFor(node);
    for (int param = 0; param < static_cast<int>(params.size()); ++param)
    {
        if (SettingPinId(params[static_cast<size_t>(param)].name) == id)
            return WireEnd{node.id, false, model::ParamInput(node, param), {}};
    }

    int input = -1;
    if (std::sscanf(id.c_str(), "in:%d", &input) != 1)
        return std::nullopt;

    const std::string start = InputPinId(input, {});
    return WireEnd{node.id, false, input, id == start ? "" : id.substr(start.size() + 1)};
}

auto RowIdOf(const model::Node& node, const Control& control) -> std::string
{
    if (control.kind == Control::Kind::Colour)
        return std::string(kHeadingRow) + control.colour->label;
    if (control.param < 0)
        return control.id;

    return SettingPinId(model::ParamsFor(node)[static_cast<size_t>(control.param)].name);
}

auto ReadLevelWith(LevelContext& context, const model::SignalValues& signals) -> LevelReading
{
    LevelReading level{context, signals};
    for (const model::Wire& wire : context.SceneGraph().wires)
        level.wiresInto[wire.toNode].push_back(&wire);
    return level;
}

auto HeadingOfRow(const std::string& id) -> std::optional<std::string>
{
    if (!id.starts_with(kHeadingRow))
        return std::nullopt;

    return id.substr(kHeadingRow.size());
}

void ForgetSlidersButtons(std::set<std::string>& openFolds)
{
    const std::string button = ":" + HeadingOfRow(graphview::kSlidersRow).value();
    std::erase_if(openFolds, [&](const std::string& key) { return key.ends_with(button); });
}

auto BlockWidthOf(model::NodeType type) -> float
{
    constexpr float kCanvasMargins = 16.f; // Theme::nodePadding's
    const NodeUi& ui = Ui(type);
    const bool hasItsOwn =
        ui.controlsFor != nullptr || std::ranges::any_of(ui.controls, [](const Control& control) {
            return DrawsItself(control, DrawnControl::Is::Control);
        });
    const float wide = ui.width - kCanvasMargins + kBlockMargins;
    const bool needsMore = hasItsOwn && type != model::NodeType::Group && wide > kUsualBlockWidth;

    return needsMore ? wide : 0.f;
}

auto ReadRows(const model::Node& node, const LevelReading& level) -> std::vector<BlockRow>
{
    std::vector<BlockRow> rows;

    for (const model::OutputDef& output : model::Outputs(node))
        rows.push_back(PinRow(BlockRow::Kind::Output, OutputPinId(output), OutputLabel(output.name),
                              output.kind));

    const std::vector<Control> controls = NodeControls(node, level.context);
    for (size_t i = 0; i < controls.size(); ++i)
    {
        const bool isShown = controls[i].visible == nullptr || controls[i].visible(node);
        if (!isShown)
            continue;

        if (controls[i].kind == Control::Kind::Inputs)
            AppendInputs(rows, node, level);
        else
            AppendControlRow(rows, node, controls, i, level);
    }
    return rows;
}

} // namespace gv::app
