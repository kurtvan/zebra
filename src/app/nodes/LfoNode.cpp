// The LFO node on the canvas: its Tempo and Beat phase pins for a Beat node, its shape, rate,
// phase and period. Its live graph is the shared Number preview (SignalPreviews).

#include "app/nodes/NodeUi.hpp"

#include "model/nodes/LfoNode.hpp"

#include <algorithm>
#include <iterator>
#include <string>

namespace gv::app::nodes {

namespace {

using model::LfoParams;

constexpr const char* kShapes[] = {"Sine", "Triangle", "Saw", "Square"}; // by LfoShape
constexpr const char* kBeats[] = {"1/4 beat", "1/2 beat", "1 beat",
                                  "2 beats",  "4 beats",  "8 beats"}; // by kLfoBeats

constexpr int kTempoParam = 2; //!< model/nodes/LfoNode.cpp's params, in order.
constexpr int kBeatPhaseParam = 3;

/// The name of param `Param`, after its pin: only a wire gives it a number, so it has no slider.
template<int Param>
auto WiredNumberName(const model::Node& node, NodeContext&) -> std::string
{
    return model::ParamsFor(node)[Param].label;
}

/// A pin only a wire gives a number (param `Param`): its name after the pin, no slider.
template<int Param>
auto WiredNumberRow() -> Control
{
    const model::ParamDef& def = model::Def(model::NodeType::Lfo).params[Param];
    Control row;
    row.kind = Control::Kind::Text;
    row.param = Param;
    row.text = WiredNumberName<Param>;
    row.tooltip = def.tooltip;
    return row;
}

auto ShapeChoice() -> Control
{
    Control shape;
    shape.kind = Control::Kind::Choice;
    shape.id = "##shape";
    shape.label = "Shape";
    shape.options = kShapes;
    shape.get = [](const model::Node& node) {
        return static_cast<double>(model::ParamsOf<LfoParams>(node).shape);
    };
    shape.set = [](model::Node& node, double value) {
        model::ParamsOf<LfoParams>(node).shape = static_cast<model::LfoShape>(value);
    };
    shape.undo = "Change LFO Shape";
    return shape;
}

auto BeatsChoice() -> Control
{
    Control beats;
    beats.kind = Control::Kind::Choice;
    beats.id = "##beats";
    beats.label = "Every";
    beats.options = kBeats;
    beats.get = [](const model::Node& node) {
        const float value = model::ParamsOf<LfoParams>(node).beats;
        const auto* found = std::ranges::find(model::kLfoBeats, value);
        return static_cast<double>(found - std::begin(model::kLfoBeats));
    };
    beats.set = [](model::Node& node, double value) {
        model::ParamsOf<LfoParams>(node).beats = model::kLfoBeats[static_cast<size_t>(value)];
    };
    beats.undo = "Change LFO Rate";
    beats.tooltip = "One cycle's length in beats: of the tempo wired in, else of the MIDI clock "
                    "while it runs, in time with the song.";
    return beats;
}

} // namespace

auto LfoUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Lfo;
    ui.header = &Theme::nodeTitleNumber;
    ui.folder = AddFolder::Signals;

    ui.controls = {WiredNumberRow<kTempoParam>(),
                   WiredNumberRow<kBeatPhaseParam>(),
                   ShapeChoice(),
                   BeatsChoice(),
                   ParamRow(0),
                   ParamRow(1)};
    ui.addItems = {{"LFO", nullptr,
                    "A number that rises and falls in time with the beat, to move a setting."}};
    return ui;
}

} // namespace gv::app::nodes
