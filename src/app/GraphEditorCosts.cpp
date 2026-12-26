// What nodes cost, on the canvas: each frame's live costs from the engine, and the "x.x ms"
// badge over a node that costs over a millisecond (NodeCostBadge.hpp), with the numbers in its
// tooltip.

#include "app/GraphEditor.hpp"

#include "app/CanvasHelp.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"
#include "engine/Engine.hpp"

#include <algorithm>
#include <cstdio>

namespace gv::app {

namespace {

/// The badge's tooltip: what the node costs live and what its preview costs.
auto DescribeCosts(const LiveNodeCost* live, std::optional<double> previewMs) -> std::string
{
    char text[256] = "";

    if (live != nullptr)
    {
        std::snprintf(text, sizeof(text),
                      "In the live picture: %.1f ms of GPU and %.1f ms of CPU time a frame.",
                      live->gpuMs, live->cpuMs);
    }

    std::string described = text;

    if (previewMs)
    {
        std::snprintf(text, sizeof(text),
                      "%sIts preview: %.1f ms of GPU time each time it's drawn.",
                      described.empty() ? "" : "\n", *previewMs);
        described += text;
    }

    return described;
}

} // namespace

void GraphEditor::ReadNodeCosts(const ShellState& state, int scene)
{
    m_nodeCosts.clear();

    if (state.engine == nullptr)
        return;

    for (const engine::NodeCost& cost : state.engine->NodeCosts(scene))
        m_nodeCosts[cost.node] = {cost.gpuMs, cost.cpuMs};
}

void GraphEditor::DrawCostBadge(const model::Node& node, ImVec2 corner)
{
    const auto found = m_nodeCosts.find(node.id);
    const LiveNodeCost* live = found != m_nodeCosts.end() ? &found->second : nullptr;
    const auto liveMs =
        live != nullptr ? std::optional(std::max(live->gpuMs, live->cpuMs)) : std::nullopt;
    const auto previewMs = m_previews.CostOf(node.id);
    const auto badge = BadgeForCosts(liveMs, previewMs);

    if (!badge || !ShowsBadgeAtZoom(*badge, m_zoom))
        return;

    char text[32];
    std::snprintf(text, sizeof(text), badge->preview ? "preview %.1f ms" : "%.1f ms", badge->ms);
    const ImVec2 size = ImGui::CalcTextSize(text);
    const ImVec2 min(corner.x - size.x - 8.f, corner.y - size.y - 6.f);
    const ImVec2 max(corner.x, corner.y - 2.f);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, ImGui::GetColorU32(CurrentTheme().badgeBackground), 3.f);
    draw->AddText(ImVec2(min.x + 4.f, min.y + 2.f),
                  ImGui::GetColorU32(badge->amber ? kAmber : kDim), text);

    const bool hovered = ImGui::IsMouseHoveringRect(min, max);

    if (!hovered)
        return;

    const std::string costs = DescribeCosts(live, previewMs);

    if (HelpIsShowing())
        ExplainCanvasArea({.what = costs}, min, max);
    else
        m_bodyTooltip = costs;
}

} // namespace gv::app
