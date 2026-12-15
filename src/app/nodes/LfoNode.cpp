#include "app/nodes/NodeUi.hpp"

#include "model/nodes/LfoNode.hpp"

#include <algorithm>
#include <iterator>

namespace gv::app::nodes {

namespace {

using model::LfoParams;

constexpr const char* kShapes[] = {"Sine", "Triangle", "Saw", "Square"};            // by LfoShape
constexpr const char* kBeats[] = {"1/4 beat", "1/2 beat", "1 beat", "2 beats", "4 beats", "8 beats"}; // by kLfoBeats

} // namespace

auto LfoUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Lfo;
    ui.header = &Theme::nodeTitleNumber;
    ui.folder = AddFolder::Signals;

    Control shape;
    shape.kind = Control::Kind::Choice;
    shape.id = "##shape";
    shape.label = "Shape";
    shape.options = kShapes;
    shape.get = [](const model::Node& node) { return static_cast<double>(model::ParamsOf<LfoParams>(node).shape); };
    shape.set = [](model::Node& node, double value) { model::ParamsOf<LfoParams>(node).shape = static_cast<model::LfoShape>(value); };
    shape.undo = "Change LFO Shape";

    Control beats;
    beats.kind = Control::Kind::Choice;
    beats.id = "##beats";
    beats.label = "Every";
    beats.options = kBeats;
    beats.get = [](const model::Node& node) {
        const float value = model::ParamsOf<LfoParams>(node).beats;
        return static_cast<double>(std::ranges::find(model::kLfoBeats, value) - std::begin(model::kLfoBeats));
    };
    beats.set = [](model::Node& node, double value) { model::ParamsOf<LfoParams>(node).beats = model::kLfoBeats[static_cast<size_t>(value)]; };
    beats.undo = "Change LFO Rate";
    beats.tooltip = "One cycle's length while the MIDI clock runs, in time with the song.";

    ui.controls = {shape, beats, {Control::Kind::Params}};
    ui.addItems = {{"LFO", nullptr, "A number that rises and falls in time with the beat, to move a setting."}};
    return ui;
}

} // namespace gv::app::nodes
