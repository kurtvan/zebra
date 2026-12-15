// The scrolling plot of a Number output, kept per node id while the canvas draws it.

#include "app/nodes/SignalPlot.hpp"

#include "app/WireLook.hpp"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace gv::app::nodes {

namespace {

constexpr size_t kHistory = 120; //!< Frames of the plot: 2 s at 60 fps.
constexpr float kInset = 3.f;

/// The last kHistory values of a node's output: what its plot scrolls through. Only for drawing;
/// not saved and not undone.
struct History {
    std::vector<float> values;
    int frame{
        -1}; //!< The ImGui frame of the last value, so a node drawn twice in a frame adds one.
};

auto OutputNow(const model::Node& node, NodeContext& context) -> float
{
    const auto signals = context.Signals();
    const auto it = signals.find(node.id);
    return it != signals.end() ? std::clamp(it->second, 0.f, 1.f) : 0.f;
}

void RememberValue(History& history, float value)
{
    if (history.frame == ImGui::GetFrameCount())
        return;

    history.frame = ImGui::GetFrameCount();
    history.values.push_back(value);

    if (history.values.size() > kHistory)
        history.values.erase(history.values.begin());
}

/// The plot's points: the newest at the right edge, 0 at the bottom and 1 at the top.
auto PlotPoints(const History& history, ImVec2 min, float width) -> std::vector<ImVec2>
{
    std::vector<ImVec2> points;
    const size_t missing = kHistory - history.values.size();

    for (size_t i = 0; i < history.values.size(); ++i)
    {
        const float x = static_cast<float>(missing + i) / static_cast<float>(kHistory - 1);
        const float y = (1.f - history.values[i]) * (kSignalPlotHeight - 2.f * kInset);
        points.emplace_back(min.x + x * width, min.y + kInset + y);
    }

    return points;
}

} // namespace

void DrawSignalPlot(const model::Node& node, NodeContext& context)
{
    static std::map<std::string, History> histories;
    History& history = histories[node.id];
    RememberValue(history, OutputNow(node, context));

    const ImVec2 min = ImGui::GetCursorScreenPos();
    const float width = context.width;
    const std::vector<ImVec2> points = PlotPoints(history, min, width);
    const ImVec2 max(min.x + width, min.y + kSignalPlotHeight);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    draw->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg), 3.f);
    draw->AddPolyline(points.data(), static_cast<int>(points.size()),
                      ImGui::GetColorU32(kNumberWire), ImDrawFlags_None, 1.5f);

    if (!points.empty())
        draw->AddCircleFilled(points.back(), 3.5f, ImGui::GetColorU32(CurrentTheme().plotMarker));

    ImGui::Dummy(ImVec2(width, kSignalPlotHeight));
}

} // namespace gv::app::nodes
