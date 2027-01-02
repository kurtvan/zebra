// Plans and draws the labels on selected wires. See Graph3DWireLabels.hpp.

#include "app/Graph3DWireLabels.hpp"

#include "app/PaperLook.hpp"
#include "app/WireLook.hpp"
#include "graphview/Trail.hpp"

#include <string>
#include <utility>

namespace gv::app {

namespace {

/// A piece of the screen.
struct Box {
    ImVec2 min{}, max{};
};

auto ColourOfWire(graphview::Carries carries) -> ImU32
{
    switch (carries)
    {
        case graphview::Carries::Picture:
            return ImGui::GetColorU32(kPictureWire);
        case graphview::Carries::Number:
            return ImGui::GetColorU32(kNumberWire);
        case graphview::Carries::Audio:
            return ImGui::GetColorU32(kAudioWire);
        case graphview::Carries::Object:
            return ImGui::GetColorU32(kScene3DWire);
        case graphview::Carries::Field:
            return ImGui::GetColorU32(kFieldWire);
    }
    return 0;
}

/// Where the trail is, and the button that turns every node.
auto SignsOver(const graphview::Graph& graph, int level, ImVec2 pane)
    -> std::vector<graphview::Rect>
{
    std::vector<graphview::Rect> signs{graphview::TurnButton(pane.x)};
    for (const graphview::TrailStep& step : graphview::TrailTo(graph, level, pane.y))
        signs.push_back(step.box);
    return signs;
}

/// `box` is from the pane's bottom left.
auto OnScreen(const graphview::Rect& box, const Graph3DArea& pane) -> Box
{
    const float bottom = pane.origin.y + pane.size.y;
    return {{pane.origin.x + box.left, bottom - box.top},
            {pane.origin.x + box.right, bottom - box.bottom}};
}

void Write(ImVec2 at, const std::string& words)
{
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), kPixelLetters, at,
                                        ImGui::GetColorU32(ImGuiCol_Text), words.c_str());
}

} // namespace

void Graph3DWireLabels::Plan(graphview::Hands& hands,
                             const graphview::Graph& graph,
                             const Graph3DArea& pane)
{
    m_shown.clear();
    m_pane = pane;
    if (hands.BoxSeen() || hands.WireHeld())
        return;

    const std::vector<graphview::WireSeen> wires = hands.WiresPicked();
    if (wires.empty())
        return;

    const int level = hands.LevelHere();
    const graphview::Level& on = graph.levels[static_cast<size_t>(level)];
    for (const graphview::WireSeen& seen : wires)
    {
        const graphview::Wire& wire = on.wires[static_cast<size_t>(seen.place)];
        m_shown.push_back(
            {DescribeWire(on, wire), CarriedBy(on, {wire.from, wire.fromRow, false})});
    }
    Place(hands.WaysOf(wires), graph, level);
}

/// Leaves out those there's no room for.
void Graph3DWireLabels::Place(const graphview::WireWays& ways,
                              const graphview::Graph& graph,
                              int level)
{
    std::vector<LabelToPlace> toPlace;
    for (size_t i = 0; i < m_shown.size(); ++i)
        toPlace.push_back({ways.ways[i], SizeOf(m_shown[i].lines)});

    const auto places = PlaceLabels(toPlace, {.nodes = ways.nodes,
                                              .signs = SignsOver(graph, level, m_pane.size),
                                              .paneWidth = m_pane.size.x,
                                              .paneHeight = m_pane.size.y});
    std::vector<Shown> placed;
    for (size_t i = 0; i < m_shown.size(); ++i)
    {
        if (!places[i])
            continue;

        m_shown[i].box = *places[i];
        placed.push_back(std::move(m_shown[i]));
    }
    m_shown = std::move(placed);
}

auto Graph3DWireLabels::Boxes() const -> std::vector<graphview::Rect>
{
    std::vector<graphview::Rect> boxes;
    for (const Shown& shown : m_shown)
        boxes.push_back(shown.box);
    return boxes;
}

void Graph3DWireLabels::Draw() const
{
    if (m_shown.empty())
        return;

    const PaperLook look(true);
    for (const Shown& shown : m_shown)
        DrawLabel(shown);
}

/// In a window of its own, to lie over the controls, but one that the pointer goes through.
void Graph3DWireLabels::DrawLabel(const Shown& shown) const
{
    constexpr float kStripe = 3.f; // in the wire's colour
    const Box box = OnScreen(shown.box, m_pane);
    const auto number = static_cast<int>(&shown - m_shown.data());

    ImGui::SetCursorScreenPos(box.min);
    ImGui::BeginChild(("wire-label-" + std::to_string(number)).c_str(),
                      {box.max.x - box.min.x, box.max.y - box.min.y}, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollbar);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(box.min, {box.min.x + kStripe, box.max.y}, ColourOfWire(shown.carries));
    draw->AddRect(box.min, box.max, ImGui::GetColorU32(ImGuiCol_Border));

    for (size_t i = 0; i < shown.lines.size(); ++i)
        Write({box.min.x + kLabelPadding,
               box.min.y + kLabelPadding + static_cast<float>(i) * kLabelLine},
              shown.lines[i]);

    ImGui::EndChild();
}

} // namespace gv::app
