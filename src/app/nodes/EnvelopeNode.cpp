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
    autoLevel.tooltip = "The loudest of the last few seconds is 1, so quiet and loud passages both use the whole range. Off: the gain sets it.";

    ui.controls = {
        {Control::Kind::Inputs}, ParamRow(0), ParamRow(1), autoLevel, ParamRow(2), ParamRow(3)};
    ui.addItems = {{"Envelope", nullptr, "A number that follows how loud the music is, to move a setting."}};
    return ui;
}

} // namespace gv::app::nodes
