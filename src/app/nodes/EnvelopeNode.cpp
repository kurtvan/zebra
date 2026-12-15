// The Envelope node on the canvas: attack, release, auto-level, gain and threshold, and its level's
// plot.

#include "app/nodes/NodeUi.hpp"
#include "app/nodes/SignalPlot.hpp"

namespace gv::app::nodes {

using model::EnvelopeParams;

auto EnvelopeUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Envelope;
    ui.header = &Theme::nodeTitleNumber;
    ui.folder = AddFolder::Audio;
    ui.inputLabel = "Audio";

    Control autoLevel;
    autoLevel.kind = Control::Kind::Checkbox;
    autoLevel.id = "##autoLevel";
    autoLevel.label = "Auto-level";
    autoLevel.get = ParamGet<EnvelopeParams, &EnvelopeParams::autoLevel>;
    autoLevel.set = ParamSet<EnvelopeParams, &EnvelopeParams::autoLevel>;
    autoLevel.undo = "Turn On Envelope Auto-level";
    autoLevel.undoOff = "Turn Off Envelope Auto-level";
    autoLevel.tooltip = "The loudest of the last few seconds is 1, so quiet and loud passages both use the whole range. Off: the gain sets it.";

    Control level;
    level.kind = Control::Kind::Custom;
    level.id = "##level";
    level.draw = DrawSignalPlot;
    level.tooltip = "How loud the audio is now, from 0 to 1, over the last two seconds. Wire it into a setting's diamond to move that setting.";

    ui.controls = {{Control::Kind::Inputs}, ParamRow(0), ParamRow(1), autoLevel, ParamRow(2), ParamRow(3), level};
    ui.addItems = {{"Envelope", nullptr, "A number that follows how loud the music is, to move a setting."}};
    return ui;
}

} // namespace gv::app::nodes
