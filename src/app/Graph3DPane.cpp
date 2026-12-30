// The 3D graph's frame in the Graph pane. See Graph3DPane.hpp.

#include "app/Graph3DPane.hpp"

#include "app/GraphHelp.hpp"
#include "app/ReadSceneBlocks.hpp"
#include "common/Profiler.hpp"
#include "graphview/LayOut.hpp"
#include "graphview/Places.hpp"

#include <algorithm>
#include <cmath>

namespace gv::app {

namespace {

constexpr float kPointsPerBigPixel = 2.f;

/// Takes the clicks where the graph is, so they reach nothing behind it.
void CoverPlace(const Graph3DPlace& place)
{
    ImGui::SetCursorScreenPos(place.origin);
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true); // else Return would press it
    ImGui::InvisibleButton("##3d-graph", place.size);
    ExplainItemWithOption(help::kGraph3D);
    ImGui::PopItemFlag();
}

/// In the graph's place. Returns whether the 2D graph was asked for.
auto DrawCannotDraw(const Graph3DPlace& place) -> bool
{
    ImGui::SetCursorScreenPos(place.origin);
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextUnformatted("The 3D graph can't be drawn on this Mac. Your show plays on, and the "
                           "2D graph still works.");
    ImGui::PopTextWrapPos();

    const bool wants2D = ImGui::Button("Show the 2D graph");
    ExplainItem(help::kShow2DGraph);
    return wants2D;
}

} // namespace

auto Graph3DPane::Draw(NodeContext& context, GraphArtist& artist, const Graph3DPlace& place) -> bool
{
    if (!artist.CanDraw())
        return DrawCannotDraw(place);

    const ImGuiIO& io = ImGui::GetIO();
    const float sharpness = std::max(io.DisplayFramebufferScale.x, 1.f);
    const auto inPixels = [&](float points) {
        return static_cast<int>(std::lround(points * sharpness));
    };

    unsigned int picture = 0;
    profiler::RunInZone("Graph: 3D", [&] {
        const graphview::Graph graph = graphview::LayOut(ReadSceneBlocks(context));
        m_view.SetShape(place.size.x / place.size.y);
        m_view.Jump(graphview::LookAtLevel(graph, m_view, 0));
        CoverPlace(place);
        picture = artist.DrawGraph({.graph = graph,
                                    .view = m_view,
                                    .width = inPixels(place.size.x),
                                    .height = inPixels(place.size.y),
                                    .sharpness = sharpness,
                                    .bigPixel = inPixels(kPointsPerBigPixel),
                                    .seconds = ImGui::GetTime()});
    });

    const ImVec2 corner(place.origin.x + place.size.x, place.origin.y + place.size.y);
    ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(picture), place.origin, corner,
                                         ImVec2(0, 1), ImVec2(1, 0)); // its bottom row is first
    return false;
}

} // namespace gv::app
