// The Beat node on the canvas: which number it puts out, the pulse's shape, decay and height, the
// lead, and a plot of the number.

#include "app/nodes/NodeUi.hpp"
#include "app/nodes/SignalPlot.hpp"

namespace gv::app::nodes {

namespace {

using model::BeatParams;

constexpr const char* kOutputs[] = {"Pulse", "Phase", "Tempo"};
constexpr const char* kShapes[] = {"Exponential", "Linear", "Gate"};

auto PutsOutPulse(const model::Node& node) -> bool
{
    return model::ParamsOf<BeatParams>(node).output == model::BeatOutput::Pulse;
}

auto OutputChoice() -> Control
{
    Control output;
    output.kind = Control::Kind::Choice;
    output.id = "##output";
    output.label = "Output";
    output.options = kOutputs;
    output.get = [](const model::Node& node) {
        return static_cast<double>(model::ParamsOf<BeatParams>(node).output);
    };
    output.set = [](model::Node& node, double value) {
        model::ParamsOf<BeatParams>(node).output = static_cast<model::BeatOutput>(value);
    };
    output.undo = "Change Beat Output";
    output.tooltip =
        "Pulse: jumps on each beat, then falls. Phase: 0 to 1 from one beat to the next. "
        "Tempo: 60 to 200 BPM as 0 to 1.";
    return output;
}

auto ShapeChoice() -> Control
{
    Control shape;
    shape.kind = Control::Kind::Choice;
    shape.id = "##shape";
    shape.label = "Shape";
    shape.options = kShapes;
    shape.get = [](const model::Node& node) {
        return static_cast<double>(model::ParamsOf<BeatParams>(node).shape);
    };
    shape.set = [](model::Node& node, double value) {
        model::ParamsOf<BeatParams>(node).shape = static_cast<model::PulseShape>(value);
    };
    shape.undo = "Change Beat Shape";
    shape.tooltip =
        "Exponential: a sharp hit. Linear: a straight fall. Gate: full, then off (strobes).";
    shape.visible = PutsOutPulse;
    return shape;
}

auto FollowStrengthCheckbox() -> Control
{
    Control strength;
    strength.kind = Control::Kind::Checkbox;
    strength.id = "##followStrength";
    strength.label = "Follow strength";
    strength.get = ParamGet<BeatParams, &BeatParams::followStrength>;
    strength.set = ParamSet<BeatParams, &BeatParams::followStrength>;
    strength.undo = "Turn On Beat Follow Strength";
    strength.undoOff = "Turn Off Beat Follow Strength";
    strength.tooltip = "Strong beats jump higher than soft ones. Off: every beat jumps to 1.";
    strength.visible = PutsOutPulse;
    return strength;
}

auto MeasuredLeadCheckbox() -> Control
{
    Control lead;
    lead.kind = Control::Kind::Checkbox;
    lead.id = "##measuredLead";
    lead.label = "Lead by measured delay";
    lead.get = ParamGet<BeatParams, &BeatParams::measuredLead>;
    lead.set = ParamSet<BeatParams, &BeatParams::measuredLead>;
    lead.undo = "Turn On Beat Measured Lead";
    lead.undoOff = "Turn Off Beat Measured Lead";
    lead.tooltip =
        "Fires early by the measured time from sound to screen (40 ms until it's measured), "
        "so the flash lands on the beat you hear. Off: set the lead yourself.";
    return lead;
}

auto PlotControl() -> Control
{
    Control plot;
    plot.kind = Control::Kind::Custom;
    plot.id = "##plot";
    plot.draw = DrawSignalPlot;
    plot.tooltip = "The number over the last two seconds. Wire it into a setting's diamond to move "
                   "that setting.";
    return plot;
}

} // namespace

auto BeatUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Beat;
    ui.header = &Theme::nodeTitleNumber;
    ui.folder = AddFolder::Audio;
    ui.inputLabel = "Audio";

    ui.controls = {{Control::Kind::Inputs},  OutputChoice(),         ShapeChoice(), ParamRow(0),
                   FollowStrengthCheckbox(), MeasuredLeadCheckbox(), ParamRow(1),   PlotControl()};
    ui.addItems = {{"Beat", nullptr,
                    "A number that follows the music's beat: a pulse on each beat, the "
                    "phase between beats, or the tempo."}};
    return ui;
}

} // namespace gv::app::nodes
