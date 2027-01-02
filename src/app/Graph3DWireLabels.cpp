// Plans and draws the labels on selected wires. See Graph3DWireLabels.hpp.

#include "app/Graph3DWireLabels.hpp"

#include "app/PaperLook.hpp"
#include "app/Widgets.hpp"
#include "app/WireLook.hpp"
#include "graphview/Trail.hpp"
#include "graphview/WireInHand.hpp"
#include "thumbnails/SignalHistory.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace gv::app {

using graphview::ScreenPicture;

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

/// The label's drawing, at its foot.
auto DrawingBox(const graphview::Rect& label, LabelDrawing drawing) -> graphview::Rect
{
    const float bottom = label.bottom + kLabelPadding;
    return {label.left + kLabelPadding, bottom, label.right - kLabelPadding,
            bottom + HeightOf(drawing)};
}

void Write(ImVec2 at, const std::string& words)
{
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), kPixelLetters, at,
                                        ImGui::GetColorU32(ImGuiCol_Text), words.c_str());
}

/// The newest at the right edge, with a mark on it.
void DrawLine(const Box& box, const std::vector<float>& recent)
{
    constexpr float kHalfMark = 1.5f;
    const std::vector<float> heights =
        thumbnails::PlotHeights(recent, thumbnails::SignalShape::Graph);
    const float right = box.max.x - kHalfMark;
    const float step =
        (right - box.min.x) / static_cast<float>(thumbnails::SignalHistory::kSampleCount - 1);
    const float low = box.max.y - kHalfMark;
    const float high = box.min.y + kHalfMark;

    std::vector<ImVec2> points;
    for (size_t i = 0; i < heights.size(); ++i)
    {
        const auto age = static_cast<float>(heights.size() - 1 - i);
        points.emplace_back(right - age * step, low + (high - low) * heights[i]);
    }
    if (points.empty())
        return;

    const ImU32 ink = ImGui::GetColorU32(ImGuiCol_Text);
    const ImVec2 now = points.back();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddPolyline(points.data(), static_cast<int>(points.size()), ink, ImDrawFlags_None, 1.f);
    draw->AddRectFilled({now.x - kHalfMark, now.y - kHalfMark},
                        {now.x + kHalfMark, now.y + kHalfMark}, ink);
}

void DrawMeter(const Box& box, float level)
{
    const ImU32 ink = ImGui::GetColorU32(ImGuiCol_Text);
    const float wide = (box.max.x - box.min.x) * thumbnails::MeterFill(level);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRect(box.min, box.max, ink);
    draw->AddRectFilled(box.min, {box.min.x + wide, box.max.y}, ink);
}

/// The biggest of this shape in `box`, in its middle.
auto FitShape(const Box& box, float shape) -> Box
{
    const ImVec2 middle((box.min.x + box.max.x) * 0.5f, (box.min.y + box.max.y) * 0.5f);
    const float tall = std::min(box.max.y - box.min.y, (box.max.x - box.min.x) / shape);
    const float wide = tall * shape;
    return {{middle.x - wide * 0.5f, middle.y - tall * 0.5f},
            {middle.x + wide * 0.5f, middle.y + tall * 0.5f}};
}

/// Just as it is: never tinted, also when it's an old one. The words say that it is.
void DrawPicture(const Box& box, const ScreenPicture& picture)
{
    const Box fit = FitShape(box, picture.shape);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const auto drawTexture = [&](unsigned int texture, float strength) {
        draw->AddImage(static_cast<ImTextureID>(texture), fit.min, fit.max, {0.f, 1.f}, {1.f, 0.f},
                       ImGui::GetColorU32(IM_COL32_WHITE, strength)); // its bottom row is first
    };

    if (picture.isSeeThrough)
        DrawCheckerboard(draw, fit.min, fit.max);
    if (picture.fadingFrom == 0)
        return drawTexture(picture.texture, 1.f);

    drawTexture(picture.fadingFrom, 1.f);
    drawTexture(picture.texture, picture.mix);
}

/// The Library's picture of a preset isn't what's in the wire.
auto IsOfWire(const ScreenPicture& picture) -> bool
{
    return picture.texture != 0 && !picture.isStandIn;
}

void DrawPictureOrWords(const Box& box, const ScreenPicture& picture)
{
    if (IsOfWire(picture))
        return DrawPicture(box, picture);

    const float wide = static_cast<float>(picture.words.size()) * kLabelLetter;
    Write({std::floor((box.min.x + box.max.x - wide) * 0.5f),
           std::floor((box.min.y + box.max.y - kPixelLetters) * 0.5f)},
          picture.words);
}

} // namespace

void Graph3DWireLabels::Plan(graphview::Hands& hands,
                             const graphview::Graph& graph,
                             const NodeContext& context,
                             const Graph3DArea& pane,
                             const RecentValues& recentOf,
                             bool hasPictures)
{
    m_shown.clear();
    m_pane = pane;
    const bool isInTheWay = hands.BoxSeen() || hands.WireHeld();
    const std::vector<graphview::WireSeen> wires =
        isInTheWay ? std::vector<graphview::WireSeen>{} : hands.WiresPicked();
    if (wires.empty())
        return;

    const model::SignalValues signals = context.Signals();
    const model::SignalInputs inputs = context.SignalInputs();
    const int level = hands.LevelHere();
    AddShown(wires, graph, level, context, {signals, inputs.levels, recentOf, hasPictures});
    Place(hands.WaysOf(wires), graph, level);
}

/// One for each wire, without a place yet.
void Graph3DWireLabels::AddShown(const std::vector<graphview::WireSeen>& wires,
                                 const graphview::Graph& graph,
                                 int level,
                                 const NodeContext& context,
                                 const ValuesNow& now)
{
    const model::Graph& scene = context.SceneGraph();
    const model::FlatGraph flat =
        model::HasGroups(scene) ? model::FlattenGroups(scene) : model::FlatGraph{};
    const graphview::Level& on = graph.levels[static_cast<size_t>(level)];
    for (const graphview::WireSeen& seen : wires)
    {
        const graphview::Wire& wire = on.wires[static_cast<size_t>(seen.place)];
        const graphview::Pin from{wire.from, wire.fromRow, false};
        const auto source = FindWireSource(scene, flat, NameOf(graph, level, from));

        WireContents contents = source ? ReadContents(*source, now) : WireContents{};
        WireLabel label = DescribeWire(on, wire, contents);
        m_shown.push_back({std::move(label), std::move(contents), CarriedBy(on, from)});
    }
}

/// Leaves out those there's no room for.
void Graph3DWireLabels::Place(const graphview::WireWays& ways,
                              const graphview::Graph& graph,
                              int level)
{
    std::vector<LabelToPlace> toPlace;
    for (size_t i = 0; i < m_shown.size(); ++i)
        toPlace.push_back({ways.ways[i], SizeOf(m_shown[i].label)});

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

void Graph3DWireLabels::AskForPictures(graphview::PicturesSeen& seen) const
{
    const auto across = [&](float x) { return x / m_pane.size.x * 2.f - 1.f; };
    const auto up = [&](float y) { return y / m_pane.size.y * 2.f - 1.f; };
    for (const Shown& shown : m_shown)
    {
        const std::string& picture = shown.contents.picture;
        const bool isAskedFor =
            std::ranges::find(seen.places, picture, &graphview::PictureSeen::picture) !=
            seen.places.end();
        if (picture.empty() || isAskedFor)
            continue;

        const graphview::Rect box = DrawingBox(shown.box, LabelDrawing::Picture);
        seen.places.push_back(
            {picture, {across(box.left), up(box.bottom), across(box.right), up(box.top)}});
    }
}

void Graph3DWireLabels::Draw(const graphview::ScreenPictures& pictures) const
{
    if (m_shown.empty())
        return;

    const PaperLook look(true);
    for (const Shown& shown : m_shown)
    {
        const auto found = pictures.byId.find(shown.contents.picture);
        DrawLabel(shown, found != pictures.byId.end() ? found->second : ScreenPicture{});
    }
}

/// In a window of its own, to lie over the controls, but one that the pointer goes through.
void Graph3DWireLabels::DrawLabel(const Shown& shown, const ScreenPicture& picture) const
{
    constexpr float kStripe = 3.f; // in the wire's colour
    const Box box = OnScreen(shown.box, m_pane);
    const Box drawing = OnScreen(DrawingBox(shown.box, shown.label.drawing), m_pane);
    const auto number = static_cast<int>(&shown - m_shown.data());

    ImGui::SetCursorScreenPos(box.min);
    ImGui::BeginChild(("wire-label-" + std::to_string(number)).c_str(),
                      {box.max.x - box.min.x, box.max.y - box.min.y}, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollbar);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(box.min, {box.min.x + kStripe, box.max.y}, ColourOfWire(shown.carries));
    draw->AddRect(box.min, box.max, ImGui::GetColorU32(ImGuiCol_Border));

    std::vector<std::string> lines = shown.label.lines;
    if (IsOfWire(picture) && picture.isOld)
        lines.front() += ", not playing";
    for (size_t i = 0; i < lines.size(); ++i)
        Write({box.min.x + kLabelPadding,
               box.min.y + kLabelPadding + static_cast<float>(i) * kLabelLine},
              lines[i]);

    if (shown.label.drawing == LabelDrawing::Line)
        DrawLine(drawing, shown.contents.recent);
    if (shown.label.drawing == LabelDrawing::Meter)
        DrawMeter(drawing, *shown.contents.level);
    if (shown.label.drawing == LabelDrawing::Picture)
        DrawPictureOrWords(drawing, picture);
    ImGui::EndChild();
}

} // namespace gv::app
