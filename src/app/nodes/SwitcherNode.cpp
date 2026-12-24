// How the Switcher looks on the canvas: which input is on and when it moves on, a click on an input to
// hold it, and its settings. What it's doing comes from the engine (SwitcherState); nothing is worked
// out here.

#include "app/nodes/NodeUi.hpp"

#include "model/nodes/NodeDef.hpp"

#include <algorithm>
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

/// ", 40%": how much of the picture `input` is.
auto Percent(const engine::SwitcherState& now, int input) -> std::string
{
    return ", " + std::to_string(std::lround(now.ShareOf(input) * 100.0)) + "%";
}

/// What `input` is doing now: showing, fading, on its way, or coming next. Empty: none of them.
auto InputDoing(const engine::SwitcherState& now, int input) -> std::string
{
    const bool isHeld = now.held == input;
    const bool isFading = now.fadingOut >= 0;

    if (now.passing == input && isFading)
        return isHeld ? "held, fading in" : "fading in" + Percent(now, input);

    if (now.passing == input)
        return isHeld ? "held" : "on" + Countdown(now);

    if (isFading && now.fadingOut == input)
        return "fading out" + Percent(now, input);

    if (isHeld)
        return "held, loading";

    return now.next == input ? "next" : "";
}

/// What the rows of a switcher's inputs share.
struct InputsNow {
    std::optional<engine::SwitcherState> state; //!< None if it isn't running.
    bool presets{false};                        //!< It switches presets, not videos.
};

/// What a click on an input's row does. `live`: its scene is.
auto ClickTooltip(const InputsNow& inputs, int input, bool live) -> std::string
{
    const engine::SwitcherState* now = inputs.state ? &*inputs.state : nullptr;

    if (now != nullptr && now->held == input)
        return "Held. Click to let the switcher carry on from here.";

    if (now != nullptr && now->passing == input && now->waitingForClock)
        return "Waiting for the MIDI clock to run. Click to hold this input.";

    if (now != nullptr)
        return "Click to show this input and hold it.";

    if (live)
        return "This switcher isn't in the picture, so a click does nothing.";

    return inputs.presets
               ? "This scene isn't live, so a click does nothing. Double-click to go live on "
                 "this preset."
               : "This scene isn't live, so a click does nothing.";
}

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
    spec.tooltip = ClickTooltip(now, input, context.Live());

    if (state == nullptr)
        return spec;

    const std::string doing = InputDoing(*state, input);
    spec.label += doing.empty() ? "" : "  " + doing;
    spec.share = state->ShareOf(input);
    spec.held = state->held == input;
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

/// A click holds the input, or resumes from it. A double-click counts as one click, except on a
/// preset switcher whose scene isn't live: it goes live on that preset, as from the Scenes list.
void ClickInput(const model::Node& node, int input, RowClick click, NodeContext& context)
{
    const bool running = context.Switcher(node).has_value();

    if (running && click == RowClick::Single)
        return context.ToggleSwitcherHold(node, input);

    if (!context.Live() && click == RowClick::Double)
        context.GoLiveOnInput(node, input);
}

/// "Held on 3" and Resume, while a click holds one. Below the inputs, so they stay where they
/// were clicked.
void DrawHold(const model::Node& node, NodeContext& context)
{
    const auto now = context.Switcher(node);
    const bool isHeld = now && now->held >= 0;

    if (!isHeld)
        return;

    const float right = ImGui::GetCursorScreenPos().x + context.width;
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(CurrentTheme().warning, "Held on %d", now->held + 1);
    ImGui::SameLine();

    const float rest = right - ImGui::GetCursorScreenPos().x;

    if (ImGui::Button("Resume##hold", ImVec2(rest, 0.f)))
        context.ResumeSwitcher(node);

    context.Tooltip("Lets the switcher carry on from this input, for a whole interval first. "
                    "The hold is only for trying things out: it isn't saved with the show.");
}

auto CountsSeconds(const model::Node& node) -> bool
{
    return model::ParamsOf<SwitcherParams>(node).unit == model::IntervalUnit::Seconds;
}

/// How long a change takes, in seconds. Never more than the interval; the setting keeps what was
/// asked for, in case the interval grows again.
auto FadeSecondsSlider() -> Control
{
    Control fade;
    fade.kind = Control::Kind::Slider;
    fade.id = "##fadeseconds";
    fade.label = "Fade";
    fade.get = [](const model::Node& node) {
        const auto& params = model::ParamsOf<SwitcherParams>(node);
        const double asked = CountsSeconds(node) ? params.fadeSeconds : params.fadeBeats;
        return std::min(asked, engine::LongestFade(params));
    };
    fade.set = [](model::Node& node, double value) {
        auto& params = model::ParamsOf<SwitcherParams>(node);
        (CountsSeconds(node) ? params.fadeSeconds : params.fadeBeats) = value;
    };
    fade.maxFor = [](const model::Node& node) {
        return engine::LongestFade(model::ParamsOf<SwitcherParams>(node));
    };
    fade.formatFor = [](double value) { return value > 0.0 ? "%.3g s" : "cut"; };
    fade.visible = CountsSeconds;
    fade.undo = "Change Fade";
    fade.field = "fade";
    fade.tooltip =
        "How long a change takes. The fade starts when the interval ends, so changes stay on "
        "the bar lines, and it's never longer than the interval. 0 is a cut. "
        "Videos and other pictures still cut; only presets fade.";
    return fade;
}

/// The same in beats, for one that counts beats or bars.
auto FadeBeatsSlider() -> Control
{
    Control fade = FadeSecondsSlider();
    fade.id = "##fadebeats";
    fade.formatFor = [](double value) { return value > 0.0 ? "%.3g beats" : "cut"; };
    fade.visible = [](const model::Node& node) { return !CountsSeconds(node); };
    return fade;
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

    Control hold;
    hold.id = "##hold";
    hold.draw = DrawHold;

    ui.controls = {seconds,
                   count,
                   unit,
                   FadeSecondsSlider(),
                   FadeBeatsSlider(),
                   shuffle,
                   {Control::Kind::Inputs},
                   hold};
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
