// Measures a node as the 2D graph draws it. See CanvasNodeSize.hpp.

#include "app/CanvasNodeSize.hpp"

#include "app/LevelContext.hpp"
#include "app/OffScreen.hpp"
#include "app/PinPill.hpp"
#include "app/SignalPlot.hpp"
#include "app/Theme.hpp"
#include "model/nodes/NodeDef.hpp"
#include "thumbnails/FieldPreview.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <algorithm>
#include <vector>

namespace gv::app {

namespace {

constexpr float kPinWidth = 12.f;

auto CountWiresInto(const model::Graph& level, const model::Node& node, const InputSpec& spec)
    -> int
{
    return static_cast<int>(std::ranges::count_if(level.wires, [&](const model::Wire& wire) {
        return wire.toNode == node.id && wire.textureName == spec.texture &&
               model::WireInput(level, wire) == spec.input;
    }));
}

auto CountWiresFrom(const model::Graph& level, const model::Node& node, int output) -> int
{
    return static_cast<int>(std::ranges::count_if(level.wires, [&](const model::Wire& wire) {
        return wire.fromNode == node.id && wire.fromOutput == output;
    }));
}

/// Leaves room for what the canvas draws itself: its pins.
class MeasuringContext final : public LevelContext
{
public:
    using LevelContext::LevelContext;

    auto InputRow(const model::Node& node, const InputSpec& spec) -> RowClick override
    {
        constexpr float kToLabel = 6.f;
        const float base = ImGui::GetTextLineHeight() + 4.f;
        const int wires = CountWiresInto(SceneGraph(), node, spec);
        const float label = ImGui::CalcTextSize(spec.label.c_str()).x;
        ImGui::Dummy({kPinWidth + kToLabel + label, PinRowHeight(base, wires, PinSide::Left)});
        return RowClick::None;
    }

    void ParamPin(const model::Node&, const InputSpec&) override
    {
        ImGui::Dummy({kPinWidth, ImGui::GetFrameHeight()});
    }

    /// As the 2D graph does, whichever graph asks.
    auto ShowsColourRows() const -> bool override
    {
        return true;
    }
};

/// The title's row, which grows with the pins on it: its one output's, and a collapsed node's
/// inputs'.
auto TitleHeight(const model::Node& node, const model::Graph& level, NodeContext& context) -> float
{
    const float line = ImGui::GetFrameHeight();
    const bool hasOneOutput = model::Outputs(node).size() == 1;
    float height =
        hasOneOutput ? PinRowHeight(line, CountWiresFrom(level, node, 0), PinSide::Right) : line;
    if (node.expanded)
        return height;

    for (const InputSpec& spec : NodeInputs(node, context))
        height =
            std::max(height, PinRowHeight(line, CountWiresInto(level, node, spec), PinSide::Left));
    return height;
}

/// Several outputs have a row each, under the title.
void LeaveRoomForOutputs(const model::Node& node, const model::Graph& level)
{
    const auto outputs = static_cast<int>(model::Outputs(node).size());
    if (outputs < 2)
        return;

    const float line = ImGui::GetFrameHeight();
    for (int output = 0; output < outputs; ++output)
    {
        const int wires = CountWiresFrom(level, node, output);
        ImGui::Dummy({0.f, PinRowHeight(line, wires, PinSide::Right)});
    }
}

void LeaveRoomForPreview(const model::Node& node, float width)
{
    const auto signal = thumbnails::SignalShapeOf(node);
    const bool hasPreview = signal || thumbnails::HasPicturePreview(node) ||
                            thumbnails::HasPreview(node) || thumbnails::HasObjectPreview(node);
    if (!hasPreview || !node.preview)
        return;

    const float height = signal ? SignalPlotHeight(*signal, width)
                                : width * thumbnails::kPreviewHeight / thumbnails::kPreviewWidth;
    ImGui::Dummy({width, height});
}

} // namespace

auto MeasureCanvasNode(const model::Node& node,
                       const model::Graph& level,
                       bool hasPreviews,
                       NodeContext& app) -> model::ArrangeSize
{
    const ImVec4 padding = CurrentTheme().nodePadding; // left, top, right, bottom
    const float width = Ui(node.type).width;
    const model::SignalValues signals = app.Signals();
    MeasuringContext context(app, level, signals);
    context.width = width - padding.x - padding.z;

    const ImVec2 inner = MeasureOffScreen([&] {
        ImGui::Dummy({context.width, TitleHeight(node, level, context)});
        LeaveRoomForOutputs(node, level);
        if (!node.expanded)
            return;

        ImGui::Dummy({0.f, 1.f});
        if (hasPreviews)
            LeaveRoomForPreview(node, context.width);
        ImGui::PushItemWidth(context.width);
        DrawNodeBody(node, context);
        ImGui::PopItemWidth();
    });

    return {std::max(width, inner.x + padding.x + padding.z), inner.y + padding.y + padding.w};
}

} // namespace gv::app
