// Turns nodes and wires into shapes, text and little screens. See GraphPicture.hpp.

#include "GraphPicture.hpp"

#include "Trail.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace gv::prototype {

namespace {

constexpr float kTitleSize = 20.0f;
constexpr float kRowSize = 14.0f;
constexpr float kSideSize = 11.0f;
constexpr float kAboveFace = 0.7f;
constexpr float kSmallestText = 3.5f;    // pixels: any smaller is only a smudge
constexpr float kSmallestDetail = 26.0f; // pixels across: under this a node is only its block
constexpr Vec3 kWhite{1.0f, 1.0f, 1.0f};
constexpr Vec3 kGrey{0.80f, 0.82f, 0.84f};
constexpr Vec3 kDarkGrey{0.36f, 0.39f, 0.43f};

/// How many pixels a node's unit takes up.
auto PixelsPerUnit(const Drawing& drawing, const Mat4& body) -> float
{
    return ScaleOf(body) / drawing.view.HeightSeen() * drawing.height;
}

auto IsInSight(const Drawing& drawing, const Node& node, const Mat4& body) -> bool
{
    constexpr float kLeanRoom = 1.35f;
    const float scale = ScaleOf(body);
    const Vec3 off = PointAt(body, {}) - drawing.view.Now().at;
    const float reach = (node.half.x + node.half.z) * scale;
    const float reachUp = (node.half.y + node.half.z) * scale;
    return std::abs(off.x) - reach < drawing.view.WidthSeen() * 0.5f * kLeanRoom &&
           std::abs(off.y) - reachUp < drawing.view.HeightSeen() * 0.5f * kLeanRoom;
}

/// What's on a group's face goes before the face opens.
auto FaceStrength(const PlacedNode& placed) -> float
{
    return 1.0f - SmoothStep(0.0f, 0.16f, placed.open);
}

/// How much of its front a group has lost: quickly at first, so the front is never left blank.
auto HoleOf(const PlacedNode& placed) -> float
{
    const float left = 1.0f - SmoothStep(0.0f, 0.95f, placed.open);
    return 1.0f - left * left * left;
}

auto ValueText(const Setting& setting) -> std::string
{
    std::array<char, 24> text{};
    std::snprintf(text.data(), text.size(), "%.*f", setting.decimals,
                  static_cast<double>(setting.now));
    return text.data();
}

auto Ball(const Mat4& body, Vec3 at, float radius, Vec3 tone) -> Solid
{
    return {.body = body * Moved(at),
            .half = {radius, radius, radius},
            .corner = radius,
            .edge = radius,
            .tone = tone,
            .castsShadow = 0.0f};
}

/// A thin rounded bar lying on the face.
auto Bar(const Mat4& body, float left, float right, float height, float above, Vec3 tone) -> Solid
{
    constexpr float kThick = 3.2f;
    const float half = std::max((right - left) * 0.5f, kThick);
    return {.body = body * Moved({left + half, height, above}),
            .half = {half, kThick, kThick},
            .corner = kThick,
            .edge = kThick,
            .tone = tone,
            .castsShadow = 0.0f};
}

/// The plane of a node's left side (or right), its text reading from the front backwards or the other way.
auto SidePlane(float side, float halfWidth) -> Mat4
{
    Mat4 plane;
    plane.at = {0, 0, -side, 0, 0, 1, 0, 0, side, 0, 0, 0, side * (halfWidth + 0.6f), 0, 0, 1};
    return plane;
}

} // namespace

auto ColourOf(Carries carries) -> Vec3
{
    switch (carries)
    {
        case Carries::Number:
            return {1.00f, 0.47f, 0.10f};
        case Carries::Audio:
            return {0.10f, 0.74f, 0.33f};
        case Carries::Object:
            return {0.62f, 0.30f, 1.00f};
        case Carries::Field:
            return {0.05f, 0.74f, 0.76f};
        case Carries::Picture:
            break;
    }
    return {0.16f, 0.36f, 1.00f};
}

GraphPicture::GraphPicture(Lettering& lettering)
    : m_lettering(lettering)
{
}

void GraphPicture::Draw(const Drawing& drawing)
{
    int depth = 0;
    for (const PlacedLevel& level : drawing.placed)
    {
        GatherLevel(drawing, level);
        DrawShapes(drawing, level, ++depth);
        DrawFaces(drawing, level);
    }
}

void GraphPicture::GatherLevel(const Drawing& drawing, const PlacedLevel& level)
{
    m_blocks.clear();
    m_tubes.clear();
    for (const PlacedNode& placed : level.nodes)
        GatherNode(drawing, level, placed);

    GatherWires(drawing, level);
}

void GraphPicture::GatherNode(const Drawing& drawing,
                              const PlacedLevel& level,
                              const PlacedNode& placed)
{
    const Level& shown = drawing.graph.levels[static_cast<std::size_t>(level.level)];
    const Node& node = shown.nodes[static_cast<std::size_t>(placed.node)];
    if (!IsInSight(drawing, node, placed.body))
        return;

    const bool isPicked = drawing.picked == Picked{level.level, placed.node};
    m_blocks.push_back({.body = placed.body,
                        .half = node.half,
                        .corner = 36.0f,
                        .edge = 24.0f,
                        .open = HoleOf(placed),
                        .swell = 0.62f,
                        .isGroup = node.IsGroup() ? 1.0f : 0.0f,
                        .tone = isPicked ? kInk * 1.6f : kWhite});

    const bool isTiny = PixelsPerUnit(drawing, placed.body) * node.half.x * 2.0f < kSmallestDetail;
    if (isTiny)
        return;

    GatherPins(shown, node, placed);
    if (FaceStrength(placed) > 0.5f)
        GatherSliders(drawing, node, placed, isPicked);
}

void GraphPicture::GatherSliders(const Drawing& drawing,
                                 const Node& node,
                                 const PlacedNode& placed,
                                 bool isPicked)
{
    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const int place = node.rows[static_cast<std::size_t>(row)].setting;
        if (place < 0)
            continue;

        const Setting& setting = drawing.graph.settings[static_cast<std::size_t>(place)];
        const Rect groove = GrooveOf(node, row);
        const float knob = Mix(groove.left, groove.right, ShareOf(setting, setting.now));
        const float above = node.half.z;
        m_blocks.push_back(Bar(placed.body, groove.left, groove.right, groove.top, above,
                               isPicked ? kDarkGrey : kGrey));
        m_blocks.push_back(Bar(placed.body, groove.left, knob, groove.top, above + 0.8f,
                               isPicked ? kWhite : kInk));
        m_blocks.push_back(Ball(placed.body, {knob, groove.top, above + 4.0f}, 10.0f, kWhite));
    }
}

void GraphPicture::GatherPins(const Level& level, const Node& node, const PlacedNode& placed)
{
    constexpr float kWiredPin = 10.5f;
    constexpr float kFreePin = 8.0f;

    const auto isWiredInto = [&](int row) {
        return std::ranges::any_of(level.wires, [&](const Wire& wire) {
            return wire.to == placed.node && wire.toRow == row;
        });
    };
    const auto addPin = [&](Vec3 at, Carries carries, bool isWired) {
        const Vec3 tone = isWired ? ColourOf(carries) : kWhite;
        m_blocks.push_back(Ball(placed.body, at, isWired ? kWiredPin : kFreePin, tone));
    };

    if (node.output)
        addPin(OutputPin(node, -1), *node.output, true);
    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        if (shown.input)
            addPin(InputPin(node, row), *shown.input, isWiredInto(row));
        if (shown.output)
            addPin(OutputPin(node, row), *shown.output, true);
    }
}

void GraphPicture::GatherWires(const Drawing& drawing, const PlacedLevel& level)
{
    const Level& shown = drawing.graph.levels[static_cast<std::size_t>(level.level)];
    const float scale = ScaleOf(level.frame);
    const float beat = BeatAt(drawing.seconds);
    const float ran = 1.25f * (1.0f - std::pow(beat, 0.4f));

    for (const Wire& wire : shown.wires)
    {
        const Node& from = shown.nodes[static_cast<std::size_t>(wire.from)];
        const Node& to = shown.nodes[static_cast<std::size_t>(wire.to)];
        const Mat4& fromBody = level.nodes[static_cast<std::size_t>(wire.from)].body;
        const Mat4& toBody = level.nodes[static_cast<std::size_t>(wire.to)].body;
        if (!IsInSight(drawing, from, fromBody) && !IsInSight(drawing, to, toBody))
            continue;

        const Vec3 start = PointAt(fromBody, OutputPin(from, wire.fromRow));
        const Vec3 end = PointAt(toBody, InputPin(to, wire.toRow));
        const float reach = std::clamp(Length(end - start) / scale * 0.45f, 50.0f, 240.0f);
        const Carries carries = WireCarries(shown, wire);
        const int moves = to.rows[static_cast<std::size_t>(wire.toRow)].setting;
        const bool isOnTheBeat = carries == Carries::Audio || moves == kHeight;

        m_tubes.push_back({.start = start,
                           .thickness = 4.6f * scale,
                           .leaves = start + Along(fromBody, {reach, 0.0f, 0.0f}),
                           .pulse = isOnTheBeat ? 1.0f : 0.0f,
                           .arrives = end - Along(toBody, {reach, 0.0f, 0.0f}),
                           .ran = ran,
                           .end = end,
                           .colour = ColourOf(carries)});
    }
}

void GraphPicture::DrawShapes(const Drawing& drawing, const PlacedLevel& level, int depth)
{
    const Sheet sheet{.eye = drawing.view.Eye(),
                      .lens = drawing.view.Lens(),
                      .width = drawing.width,
                      .height = drawing.height,
                      .line = drawing.line,
                      .picture = drawing.paled,
                      .floor = level.frame};
    glEnable(GL_DEPTH_TEST);

    // Shadows, each spot darkened once however many fall on it.
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_NOTEQUAL, depth, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    m_solids.Draw(m_blocks, Stage::Shadow, sheet);
    m_wires.Draw(m_tubes, Stage::Shadow, sheet);
    glDisable(GL_STENCIL_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    for (const Stage stage : {Stage::Outline, Stage::Tone})
    {
        m_wires.Draw(m_tubes, stage, sheet);
        m_solids.Draw(m_blocks, stage, sheet);
    }
}

/// The screens and the text, which lie on the nodes and blend at their edges.
void GraphPicture::DrawFaces(const Drawing& drawing, const PlacedLevel& level)
{
    const Level& shown = drawing.graph.levels[static_cast<std::size_t>(level.level)];
    const Mat4 view = drawing.view.Lens() * drawing.view.Eye();
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    m_screens.Begin(drawing.graph, drawing.seconds, view, drawing.picture,
                    drawing.width / drawing.height);

    for (const PlacedNode& placed : level.nodes)
    {
        const Node& node = shown.nodes[static_cast<std::size_t>(placed.node)];
        const float pixels = PixelsPerUnit(drawing, placed.body);
        if (!IsInSight(drawing, node, placed.body) || pixels * kTitleSize < kSmallestText)
            continue;

        if (node.screen != Screen::None)
            m_screens.Draw({.shows = node.screen,
                            .face = ScreenOf(node),
                            .height = node.half.z + kAboveFace,
                            .body = placed.body,
                            .strength = FaceStrength(placed)});

        WriteFace(drawing, node, placed, drawing.picked == Picked{level.level, placed.node});
        WriteSides(node, placed);
    }

    m_lettering.Draw(view);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void GraphPicture::WriteFace(const Drawing& drawing,
                             const Node& node,
                             const PlacedNode& placed,
                             bool isPicked)
{
    const Vec3 ink = isPicked ? kPaper : kInk;
    const float strength = FaceStrength(placed);
    Vec3 title = TitleAt(node);
    title.z += kAboveFace;
    m_lettering.Write(node.title, title, placed.body,
                      {.size = kTitleSize, .colour = ink, .strength = strength, .weight = 0.055f});

    if (PixelsPerUnit(drawing, placed.body) * kRowSize < kSmallestText)
        return;

    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        const float line = RowTop(node, row) - 17.0f;
        const TextStyle style{.size = kRowSize, .colour = ink, .strength = strength};
        m_lettering.Write(shown.name, {title.x, line, title.z}, placed.body, style);
        if (shown.setting < 0)
            continue;

        const std::string value =
            ValueText(drawing.graph.settings[static_cast<std::size_t>(shown.setting)]);
        const float right = GrooveOf(node, row).right + 6.0f;
        const float left = right - WidthOf(value, kRowSize);
        m_lettering.Write(value, {left, line, title.z}, placed.body, style);
    }
}

/// The names of the inputs on the left side and the outputs on the right, seen once it's turned.
void GraphPicture::WriteSides(const Node& node, const PlacedNode& placed)
{
    const float leftShows = SmoothStep(0.25f, 0.6f, node.turn);
    const float rightShows = SmoothStep(0.25f, 0.6f, -node.turn);

    const auto write = [&](const std::string& name, float side, float height, float strength) {
        const Mat4 plane = placed.body * SidePlane(side, node.half.x);
        const float start = -WidthOf(name, kSideSize) * 0.5f;
        m_lettering.Write(name, {start, height + 12.5f, 0.0f}, plane,
                          {.size = kSideSize, .strength = strength, .weight = 0.03f});
    };

    if (node.output)
        write(node.IsGroup() ? "Picture" : "Out", 1.0f, OutputPin(node, -1).y, rightShows);
    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        if (shown.input)
            write(shown.name, -1.0f, InputPin(node, row).y, leftShows);
        if (shown.output)
            write(shown.name, 1.0f, OutputPin(node, row).y, rightShows);
    }
}

} // namespace gv::prototype
