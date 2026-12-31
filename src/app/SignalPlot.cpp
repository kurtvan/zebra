// Draws the graph and the meter of a Number or Audio node's preview (SignalPlot.hpp).

#include "app/SignalPlot.hpp"

#include "app/Theme.hpp"
#include "thumbnails/FieldPreview.hpp"

#include <algorithm>
#include <cmath>

namespace gv::app {

namespace {

constexpr float kMeterHeight = 16.f;
constexpr float kInset = 3.f;

void PaintWell(ImDrawList* draw, ImVec2 min, ImVec2 max)
{
    const Theme& theme = CurrentTheme();
    draw->AddRectFilled(min, max, ImGui::GetColorU32(theme.thumbnailWell), 3.f);
    draw->AddRect(min, max, ImGui::GetColorU32(theme.previewOutline), 3.f);
}

} // namespace

auto SignalPlotHeight(thumbnails::SignalShape shape, float width) -> float
{
    if (shape == thumbnails::SignalShape::Meter)
        return kMeterHeight;

    return width * thumbnails::kPreviewHeight / thumbnails::kPreviewWidth;
}

auto MeterFill(float level) -> float
{
    return std::clamp(std::sqrt(std::max(level, 0.f)), 0.f, 1.f);
}

void DrawSignalGraph(ImDrawList* draw,
                     ImVec2 min,
                     ImVec2 max,
                     const std::vector<float>& samples,
                     const ImVec4& colour)
{
    PaintWell(draw, min, max);
    if (samples.empty())
        return;

    const Theme& theme = CurrentTheme();
    const auto range = thumbnails::PlotRangeOf(samples);
    const float top = min.y + kInset;
    const float bottom = max.y - kInset;
    const float span = std::max(range.high - range.low, 1e-6f);
    auto heightOf = [&](float value) {
        const float along = std::clamp((value - range.low) / span, 0.f, 1.f);
        return bottom - along * (bottom - top);
    };

    // The 0 and 1 lines, so a value's size reads.
    for (const float guide : {0.f, 1.f})
        draw->AddLine(ImVec2(min.x, heightOf(guide)), ImVec2(max.x, heightOf(guide)),
                      ImGui::GetColorU32(theme.plotGuide));

    // The newest sample sits at the right edge; older ones step left.
    const float step =
        (max.x - min.x) / static_cast<float>(thumbnails::SignalHistory::kSampleCount - 1);
    std::vector<ImVec2> points;
    for (size_t i = 0; i < samples.size(); ++i)
    {
        const size_t fromRight = samples.size() - 1 - i;
        points.emplace_back(max.x - static_cast<float>(fromRight) * step, heightOf(samples[i]));
    }

    const ImU32 fill = ImGui::GetColorU32(theme.plotFill);
    for (size_t i = 1; i < points.size(); ++i)
        draw->AddQuadFilled(points[i - 1], points[i], ImVec2(points[i].x, bottom),
                            ImVec2(points[i - 1].x, bottom), fill);

    draw->AddPolyline(points.data(), static_cast<int>(points.size()), ImGui::GetColorU32(colour),
                      ImDrawFlags_None, 1.5f);
    draw->AddCircleFilled(points.back(), 3.f, ImGui::GetColorU32(theme.plotMarker));
}

void DrawSignalMeter(ImDrawList* draw,
                     ImVec2 min,
                     ImVec2 max,
                     const std::vector<float>& samples,
                     const ImVec4& colour)
{
    PaintWell(draw, min, max);
    if (samples.empty())
        return;

    const float fill = MeterFill(samples.back());
    const float length = (max.x - min.x - 2.f * kInset) * fill;
    if (length <= 0.f)
        return;

    const ImVec2 from(min.x + kInset, min.y + kInset);
    const ImVec2 to(from.x + length, max.y - kInset);
    draw->AddRectFilled(from, to, ImGui::GetColorU32(colour), 2.f);
}

} // namespace gv::app
