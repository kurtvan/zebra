// How the Switcher looks on the canvas: which input is on and when it moves on, and its settings. What
// it's doing comes from the engine (SwitcherState); nothing is worked out here.

#include "app/nodes/NodeUi.hpp"

#include "model/nodes/NodeDef.hpp"

#include <cmath>
#include <optional>
#include <string>

namespace gv::app::nodes {

namespace {

using model::SwitcherParams;

constexpr const char* kUnits[] = {"seconds", "beats", "bars"}; // by IntervalUnit

/// ", 12 s" / ", 3 beats" until the input showing moves on; ", no clock" while it waits for the MIDI clock.
auto Countdown(const engine::SwitcherState& now) -> std::string
{
    if (now.waitingForClock)
        return ", no clock";

    if (now.secondsToNext >= 0.0)
        return ", " + std::to_string(std::lround(std::ceil(now.secondsToNext))) + " s";

    if (now.beatsToNext < 0.0)
        return {};

    const long beats = std::lround(std::ceil(now.beatsToNext));
    return ", " + std::to_string(beats) + (beats == 1 ? " beat" : " beats");
}

/// What `input` is doing now: on, or coming next. Empty: neither.
auto InputDoing(const engine::SwitcherState& now, int input) -> std::string
{
    if (now.passing == input)
        return "on" + Countdown(now);

    return now.next == input ? "next" : "";
}

/// What a double-click on an input's row does. Empty: nothing.
auto ClickTooltip(const engine::SwitcherState* now, int input, bool presets) -> std::string
{
    if (now != nullptr && now->passing == input && now->waitingForClock)
        return "Waiting for the MIDI clock to run.";

    if (presets)
        return "Double-click to go live on this preset now.";

    return now != nullptr ? "Double-click to switch to this video now." : "";
}

/// What the rows of a switcher's inputs share.
struct InputsNow {
    std::optional<engine::SwitcherState> state; //!< Its scene isn't live: none.
    bool presets{false};                        //!< It switches presets, not videos.
};

/// The row of `input`. The last one is always free (FollowWires).
auto SwitcherInput(const model::Node& node,
                   int input,
                   const InputsNow& now,
                   const NodeContext& context) -> InputSpec
{
    InputSpec spec{input, {}, model::PortKind::Picture, std::to_string(input + 1)};
    spec.choice = true;
    spec.clickable = context.SceneGraph().WireInto(node.id, input) != nullptr;

    if (!spec.clickable)
    {
        spec.label += "  (free)";
        return spec;
    }

    const engine::SwitcherState* state = now.state ? &*now.state : nullptr;
    spec.tooltip = ClickTooltip(state, input, now.presets);

    if (state == nullptr)
        return spec;

    const std::string doing = InputDoing(*state, input);
    spec.label += doing.empty() ? "" : "  " + doing;
    spec.share = state->ShareOf(input);
    return spec;
}

auto SwitcherInputs(const model::Node& node, NodeContext& context) -> std::vector<InputSpec>
{
    const int inputCount = model::ParamsOf<SwitcherParams>(node).inputCount;
    const InputsNow now{context.Switcher(node), !model::SwitchesVideos(context.SceneGraph(), node)};
    std::vector<InputSpec> inputs;

    for (int input = 0; input < inputCount; ++input)
        inputs.push_back(SwitcherInput(node, input, now, context));

    return inputs;
}

/// A double-click switches to the input.
void ClickInput(const model::Node& node, int input, RowClick click, NodeContext& context)
{
    if (click == RowClick::Double)
        context.JumpSwitcher(node, input);
}

auto CountsSeconds(const model::Node& node) -> bool
{
    return model::ParamsOf<SwitcherParams>(node).unit == model::IntervalUnit::Seconds;
}

} // namespace

auto SwitcherUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Switcher;
    ui.width = 220.f;
    ui.header = &Theme::nodeTitleSwitcher;
    ui.folder = AddFolder::Routing;
    ui.inputs = SwitcherInputs;
    ui.inputClicked = ClickInput;

    Control seconds;
    seconds.kind = Control::Kind::Slider;
    seconds.id = "##seconds";
    seconds.label = "Every";
    seconds.get = ParamGet<SwitcherParams, &SwitcherParams::intervalSeconds>;
    seconds.set = ParamSet<SwitcherParams, &SwitcherParams::intervalSeconds>;
    seconds.min = model::kMinPlaylistInterval;
    seconds.max = model::kMaxPlaylistInterval;
    seconds.logarithmic = true;
    seconds.format = "%.3g";
    seconds.undo = "Change Interval";
    seconds.field = "interval";
    seconds.tooltip = "Double-click (or Cmd+click) to type a value.";
    seconds.visible = CountsSeconds;

    Control count = seconds;
    count.id = "##count";
    count.get = ParamGet<SwitcherParams, &SwitcherParams::intervalCount>;
    count.set = ParamSet<SwitcherParams, &SwitcherParams::intervalCount>;
    count.min = 1;
    count.max = model::kMaxPlaylistCount;
    count.integer = true;
    count.format = "%d";
    count.visible = [](const model::Node& node) { return !CountsSeconds(node); };

    Control unit;
    unit.kind = Control::Kind::Choice;
    unit.id = "##unit";
    unit.sameLine = true;
    unit.width = 76.f;
    unit.options = kUnits;
    unit.get = [](const model::Node& node) { return static_cast<double>(model::ParamsOf<SwitcherParams>(node).unit); };
    unit.set = [](model::Node& node, double value) { model::ParamsOf<SwitcherParams>(node).unit = static_cast<model::IntervalUnit>(value); };
    unit.undo = "Change Interval Unit";
    unit.tooltip = "Beats and bars follow the MIDI clock.";

    Control shuffle;
    shuffle.kind = Control::Kind::Checkbox;
    shuffle.id = "##shuffle";
    shuffle.label = "Shuffle";
    shuffle.get = ParamGet<SwitcherParams, &SwitcherParams::shuffle>;
    shuffle.set = ParamSet<SwitcherParams, &SwitcherParams::shuffle>;
    shuffle.undo = "Shuffle";
    shuffle.undoOff = "Play in Order";
    shuffle.tooltip = "Off: top to bottom. On: random order, never the same input twice in a row.";

    ui.controls = {seconds, count, unit, shuffle, {Control::Kind::Inputs}};
    ui.addItems = {{"Switcher", nullptr, "Switches videos or Milkdrop presets: whatever you wire into it."}};
    return ui;
}

auto ShareThroughWire(const model::Wire& wire, const NodeContext& context) -> double
{
    const model::Node* to = wire.param.empty() ? context.SceneGraph().Find(wire.toNode) : nullptr;
    const bool intoSwitcher = to != nullptr && to->type == model::NodeType::Switcher;
    const auto now = intoSwitcher ? context.Switcher(*to) : std::nullopt;

    return now ? now->ShareOf(wire.toInput) : 0.0;
}

} // namespace gv::app::nodes
