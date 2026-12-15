// The Beat node on the canvas: the pulse's shape, decay and height, and the lead. Its pulse, phase
// and tempo are drawn by the node previews (SignalPreviews), a graph each, under the title.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

using model::BeatParams;

constexpr const char* kShapes[] = {"Exponential", "Linear", "Gate"};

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
    shape.tooltip = "How the pulse falls. Exponential: a sharp hit. Linear: a straight fall. "
                    "Gate: full, then off (strobes).";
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
    strength.tooltip = "Strong beats pulse higher than soft ones. Off: every beat jumps to 1.";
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
    lead.tooltip = "Fires early by the measured time from sound to screen (40 ms until it's "
                   "measured), so the flash lands on the beat you hear. Off: set the lead "
                   "yourself.";
    return lead;
}

} // namespace

auto BeatUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Beat;
    ui.header = &Theme::nodeTitleNumber;
    ui.folder = AddFolder::Audio;
    ui.inputLabel = "Audio";

    ui.controls = {{Control::Kind::Inputs},  ShapeChoice(),          ParamRow(0),
                   FollowStrengthCheckbox(), MeasuredLeadCheckbox(), ParamRow(1)};
    ui.addItems = {{"Beat", nullptr,
                    "Numbers that follow the music's beat: a pulse on each beat, the phase "
                    "from one beat to the next, and the tempo."}};
    return ui;
}

} // namespace gv::app::nodes
