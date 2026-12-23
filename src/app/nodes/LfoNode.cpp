// The LFO node on the canvas: its Tempo and Beat phase pins for a Beat node, its shape, rate,
// phase and period, and a plot of one cycle with a playhead where it is now.

#include "app/nodes/NodeUi.hpp"

#include "app/WireLook.hpp"
#include "model/nodes/LfoNode.hpp"

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

namespace gv::app::nodes {

namespace {

using model::LfoParams;

constexpr const char* kShapes[] = {"Sine", "Triangle", "Saw", "Square"}; // by LfoShape
constexpr const char* kBeats[] = {"1/4 beat", "1/2 beat", "1 beat",
                                  "2 beats",  "4 beats",  "8 beats"}; // by kLfoBeats

constexpr int kTempoParam = 2; //!< model/nodes/LfoNode.cpp's params, in order.
constexpr int kBeatPhaseParam = 3;

constexpr int kCurvePoints = 64;
constexpr float kPlotHeight = 34.f;
constexpr float kPlotInset = 3.f; //!< The line's width stays inside the plot.

/// Where a point `position` (0..1) into the cycle at `value` sits in the plot starting at `min`.
auto PlotPoint(ImVec2 min, float width, double position, float value) -> ImVec2
{
    const float x = min.x + static_cast<float>(position) * width;
    const float y = min.y + kPlotInset + (1.f - value) * (kPlotHeight - 2.f * kPlotInset);
    return {x, y};
}

/// One cycle of the wave (the phase applied) as a line across the plot. A square's edges are
/// vertical: both its levels at the same x.
auto WaveLine(const LfoParams& params, ImVec2 min, float width) -> std::vector<ImVec2>
{
    const auto curve = model::LfoCurve(params, kCurvePoints);
    const bool square = params.shape == model::LfoShape::Square;
    std::vector<ImVec2> points;

    for (int i = 0; i <= kCurvePoints; ++i)
    {
        const double position = static_cast<double>(i) / kCurvePoints;
        const bool inside = i > 0 && i < kCurvePoints;
        const float value =
            i < kCurvePoints ? curve[static_cast<size_t>(i)] : model::LfoValueAt(params, 1.0);
        const float before = i > 0 ? curve[static_cast<size_t>(i - 1)] : value;

        if (square && inside && value != before)
            points.push_back(PlotPoint(min, width, position, before));

        points.push_back(PlotPoint(min, width, position, value));
    }
    return points;
}

/// One cycle of the wave (the phase applied) and a playhead where the LFO is now, its value on the
/// curve.
void DrawWave(const model::Node& node, NodeContext& context)
{
    const auto moved = model::ModulatedNode(context.SceneGraph(), node, context.Signals());
    const auto& params = model::ParamsOf<LfoParams>(moved);
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 max(min.x + context.width, min.y + kPlotHeight);
    const auto line = WaveLine(params, min, context.width);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    draw->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg), 3.f);
    draw->AddPolyline(line.data(), static_cast<int>(line.size()), ImGui::GetColorU32(kNumberWire),
                      ImDrawFlags_None, 1.5f);

    const double position = model::LfoPosition(moved, context.SignalInputs());
    const ImVec2 head =
        PlotPoint(min, context.width, position, model::LfoValueAt(params, position));
    draw->AddLine(ImVec2(head.x, min.y), ImVec2(head.x, max.y),
                  ImGui::GetColorU32(CurrentTheme().plotPlayhead));
    draw->AddCircleFilled(head, 3.5f, ImGui::GetColorU32(CurrentTheme().plotMarker));

    ImGui::Dummy(ImVec2(context.width, kPlotHeight));
}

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

auto WavePlot() -> Control
{
    Control wave;
    wave.kind = Control::Kind::Custom;
    wave.id = "##wave";
    wave.draw = DrawWave;
    wave.tooltip = "One cycle of the LFO, and where it is now (the dot). Wire it into a setting's "
                   "diamond to move that setting.";
    return wave;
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
                   ParamRow(1),
                   WavePlot()};
    ui.addItems = {{"LFO", nullptr,
                    "A number that rises and falls in time with the beat, to move a setting."}};
    return ui;
}

} // namespace gv::app::nodes
