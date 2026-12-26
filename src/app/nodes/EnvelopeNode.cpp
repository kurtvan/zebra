// The Envelope node's canvas controls: auto-level and its settings. Its level is drawn by the node
// previews (SignalPreviews), under the title.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

using model::EnvelopeParams;

} // namespace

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
    autoLevel.tooltip = "On: it adjusts itself, so quiet and loud parts of a song both move "
                        "things fully. Off: you set Gain yourself.";

    ui.controls = {
        {Control::Kind::Inputs}, ParamRow(0), ParamRow(1), autoLevel, ParamRow(2), ParamRow(3)};
    ui.addItems = {{"Envelope"}};
    return ui;
}

} // namespace gv::app::nodes
