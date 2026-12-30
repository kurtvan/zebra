// Turns nodes and wires into blocks, lines and little screens. See GraphPicture.hpp.

#include "GraphPicture.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace gv::prototype {

namespace {

constexpr Vec3 kWhite{1.0f, 1.0f, 1.0f};
constexpr Vec3 kGrey{0.80f, 0.82f, 0.84f};
constexpr Vec3 kDarkGrey{0.36f, 0.39f, 0.43f};

/// How much of its front a group has lost: none until what's on it is fading, then quickly, so the
/// front is never left blank.
auto HoleOf(const PlacedNode& placed) -> float
{
    const float left = 1.0f - SmoothStep(0.05f, 0.95f, placed.open);
    return 1.0f - left * left * left;
}

/// Half of the nearest whole number of pixels to a size (and at least `fewest`), in a node's units,
/// so alike things look alike.
auto HalfInWholePixels(float size, float pixelsPerUnit, float fewest) -> float
{
    return std::max(std::round(size * pixelsPerUnit), fewest) * 0.5f / pixelsPerUnit;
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

/// A square block: a pin, or part of a slider.
auto Box(const Mat4& body, Vec3 at, Vec3 half, Vec3 tone, bool isBare) -> Solid
{
    return {.body = body * Moved(at),
            .half = half,
            .corner = 0.0f,
            .edge = 0.0f,
            .tone = tone,
            .castsShadow = 0.0f,
            .isBare = isBare ? 1.0f : 0.0f};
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

/// What a slider is drawn from: its groove, where its knob is, how far off the middle, and its two
/// tones.
struct SliderLook {
    Rect groove{};
    float knob{0.0f};
    float above{0.0f};
    Vec3 empty{}, full{};
};

auto RoundSlider(const Mat4& body, const SliderLook& look) -> std::array<Solid, 3>
{
    const auto& [groove, knob, above, empty, full] = look;
    return {Bar(body, groove.left, groove.right, groove.top, above, empty),
            Bar(body, groove.left, knob, groove.top, above + 0.8f, full),
            Ball(body, {knob, groove.top, above + 4.0f}, 10.0f, kWhite)};
}

/// Two flat strips and a solid handle, their sizes whole pixels.
auto SquareSlider(const Mat4& body, const SliderLook& look, float pixelsPerUnit)
    -> std::array<Solid, 3>
{
    constexpr float kFlat = 0.05f;
    const auto& [groove, knob, above, empty, full] = look;
    const float thick = HalfInWholePixels(5.0f, pixelsPerUnit, 1.0f);
    const float wide = HalfInWholePixels(7.0f, pixelsPerUnit, 2.0f);
    const float reach = HalfInWholePixels(7.0f, pixelsPerUnit, 1.0f) * 2.0f;

    const auto strip = [&](float right, float lift, Vec3 tone) {
        const float half = std::max((right - groove.left) * 0.5f, 0.0f);
        return Box(body, {groove.left + half, groove.top, above + lift}, {half, thick, kFlat}, tone,
                   true);
    };
    return {strip(groove.right, 0.5f, empty), strip(knob, 1.0f, full),
            Box(body, {knob, groove.top, above + 2.0f}, {wide, thick + reach, 2.0f}, full, true)};
}

/// A pin of flat colour, or an empty one: paper with an edge of ink. `side` is the one in view,
/// which it faces. `hasOutline`: blocks get one anyway.
auto SquarePin(const Mat4& body,
               Vec3 at,
               float half,
               float line,
               Side side,
               bool hasOutline,
               std::optional<Vec3> colour) -> std::vector<Solid>
{
    constexpr float kDeep = 4.0f;
    const bool isSideways = side == Side::Inputs || side == Side::Outputs;
    const auto facing = [&](float wide, float lift, Vec3 tone) {
        const float deep = kDeep + lift;
        const Vec3 size = isSideways ? Vec3{deep, wide, wide} : Vec3{wide, wide, deep};
        Solid pin = Box(body, at, size, tone, true);
        pin.side = static_cast<float>(side);
        return pin;
    };
    if (colour)
        return {facing(half, 0.0f, *colour)};

    if (hasOutline)
    {
        Solid pin = facing(half, 0.0f, kWhite);
        pin.isBare = 0.0f;
        return {pin};
    }
    return {facing(half, 0.0f, kInk), facing(half - line, 0.5f, kWhite)};
}

auto ScreensIn(const Drawing& drawing) -> ScreensNow
{
    return {.graph = drawing.graph,
            .seconds = drawing.seconds,
            .view = drawing.view.Lens() * drawing.view.Eye(),
            .picture = drawing.picture,
            .shape = drawing.width / drawing.height};
}

auto IsOnTheBeat(const Level& level, const Wire& wire) -> bool
{
    const Node& to = level.nodes[static_cast<std::size_t>(wire.to)];
    const int moves = to.rows[static_cast<std::size_t>(wire.toRow)].setting;
    return WireCarries(level, wire) == Carries::Audio || moves == kHeight;
}

/// How far along a wire the last beat has run. From 1 it's arrived.
auto PulseAt(double seconds) -> float
{
    return 1.25f * (1.0f - std::pow(BeatAt(seconds), 0.4f));
}

} // namespace

void GraphPicture::DrawShapes(const Drawing& drawing, const Paper& paper)
{
    m_numbered = 0;
    m_allLooks.clear();
    m_routed.resize(drawing.graph.levels.size());
    int depth = 0;
    for (const PlacedLevel& level : drawing.placed)
    {
        GatherLevel(drawing, level);
        DrawLevel(drawing, level, ++depth, paper);
    }
}

void GraphPicture::GatherLevel(const Drawing& drawing, const PlacedLevel& level)
{
    m_blocks.clear();
    m_tubes.clear();
    m_lines.clear();
    m_looks.clear();
    for (const PlacedNode& placed : level.nodes)
        GatherNode(drawing, level, placed);

    GatherWires(drawing, level);
}

/// With a number of its own, so its outline can be told from the next one's.
void GraphPicture::AddBlock(const Solid& block)
{
    m_blocks.push_back(block);
    m_blocks.back().number = static_cast<float>(++m_numbered);
}

void GraphPicture::GatherNode(const Drawing& drawing,
                              const PlacedLevel& level,
                              const PlacedNode& placed)
{
    const Level& shown = LevelOf(drawing, level);
    const Node& node = shown.nodes[static_cast<std::size_t>(placed.node)];
    if (!IsInSight(drawing, node, placed.body))
        return;

    const bool isPicked = drawing.picked == Picked{level.level, placed.node};
    AddBlock({.body = placed.body,
              .half = node.half,
              .corner = drawing.style.corner,
              .edge = drawing.style.edge,
              .open = HoleOf(placed),
              .swell = drawing.style.swell,
              .isGroup = node.IsGroup() ? 1.0f : 0.0f,
              .tone = isPicked ? kInk * 1.6f : kWhite,
              .side = static_cast<float>(node.side)});
    if (IsTiny(drawing, node, placed.body))
        return;

    GatherScreen(drawing, node, placed); // first: it goes by the number of the block just added
    GatherPins(drawing, shown, node, placed);
    if (ShowsSliders(placed))
        GatherSliders(drawing, node, placed, isPicked);
}

void GraphPicture::GatherScreen(const Drawing& drawing, const Node& node, const PlacedNode& placed)
{
    // A place in big pixels is either there or not, so there it's gone sooner.
    const float shows = FaceStrength(placed);
    const float strength = drawing.style.isPixelled ? 2.0f * shows - 1.0f : shows;
    if (node.screen == Screen::None || strength <= 0.01f)
        return;

    m_looks.push_back({.shows = node.screen,
                       .face = ScreenOf(node),
                       .height = node.half.z + kAboveFace,
                       .body = placed.body,
                       .strength = strength,
                       .corner = drawing.style.isSquare ? 0.0f : 10.0f,
                       .under = m_blocks.back().tone,
                       .number = m_blocks.back().number});
}

void GraphPicture::GatherSliders(const Drawing& drawing,
                                 const Node& node,
                                 const PlacedNode& placed,
                                 bool isPicked)
{
    const float pixels = PixelsPerUnitInView(drawing, node, placed.body);
    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const int place = node.rows[static_cast<std::size_t>(row)].setting;
        if (place < 0)
            continue;

        const Setting& setting = drawing.graph.settings[static_cast<std::size_t>(place)];
        const Rect groove = GrooveOf(node, row);
        const SliderLook look{.groove = groove,
                              .knob = Mix(groove.left, groove.right, ShareOf(setting, setting.now)),
                              .above = node.half.z,
                              .empty = isPicked ? kDarkGrey : kGrey,
                              .full = isPicked ? kWhite : kInk};
        const std::array<Solid, 3> slider = drawing.style.isSquare
                                                ? SquareSlider(placed.body, look, pixels)
                                                : RoundSlider(placed.body, look);
        for (const Solid& part : slider)
            AddBlock(part);
    }
}

void GraphPicture::GatherPins(const Drawing& drawing,
                              const Level& level,
                              const Node& node,
                              const PlacedNode& placed)
{
    const auto isWiredInto = [&](int row) {
        return std::ranges::any_of(level.wires, [&](const Wire& wire) {
            return wire.to == placed.node && wire.toRow == row;
        });
    };
    const bool isSquare = drawing.style.isSquare;
    const bool showsInputs = node.side == Side::Front || node.side == Side::Inputs;
    const bool showsOutputs = node.side == Side::Front || node.side == Side::Outputs;

    if (node.output && showsOutputs)
        AddPin(drawing, placed, node, PinPlace(node, OutputPin(node, -1), false, isSquare),
               ColourOf(*node.output));
    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        if (shown.input && showsInputs)
        {
            const std::optional<Vec3> colour =
                isWiredInto(row) ? std::optional(ColourOf(*shown.input)) : std::nullopt;
            AddPin(drawing, placed, node, PinPlace(node, InputPin(node, row), true, isSquare),
                   colour);
        }
        if (shown.output && showsOutputs)
            AddPin(drawing, placed, node, PinPlace(node, OutputPin(node, row), false, isSquare),
                   ColourOf(*shown.output));
    }
}

/// `colour`: its wire's. None: it's empty.
void GraphPicture::AddPin(const Drawing& drawing,
                          const PlacedNode& placed,
                          const Node& node,
                          Vec3 at,
                          std::optional<Vec3> colour)
{
    if (!drawing.style.isSquare)
    {
        AddBlock(Ball(placed.body, at, colour ? 10.5f : 8.0f, colour.value_or(kWhite)));
        return;
    }

    const float pixels = PixelsPerUnitInView(drawing, node, placed.body);
    const float half = HalfInWholePixels(12.0f, pixels, drawing.line * 2.0f + 1.0f);
    for (const Solid& part : SquarePin(placed.body, at, half, drawing.line / pixels, node.side,
                                       drawing.style.isPixelled, colour))
        AddBlock(part);
}

void GraphPicture::GatherWires(const Drawing& drawing, const PlacedLevel& level)
{
    const Level& shown = LevelOf(drawing, level);
    const std::vector<Way>* ways = drawing.style.isSquare ? &RouteLevel(drawing, level) : nullptr;
    for (std::size_t i = 0; i < shown.wires.size(); ++i)
    {
        const Wire& wire = shown.wires[i];
        const auto isSeen = [&](int node) {
            const auto place = static_cast<std::size_t>(node);
            return IsInSight(drawing, shown.nodes[place], level.nodes[place].body);
        };
        if (!isSeen(wire.from) && !isSeen(wire.to))
            continue;

        if (ways != nullptr)
            GatherLines(drawing, level, wire, (*ways)[i]);
        else
            GatherTube(drawing, level, wire);
    }
}

/// Worked out again only when a node or a pin has moved.
auto GraphPicture::RouteLevel(const Drawing& drawing, const PlacedLevel& level)
    -> const std::vector<Way>&
{
    const Level& shown = LevelOf(drawing, level);
    std::vector<WireEnds> wires;
    for (const Wire& wire : shown.wires)
        wires.push_back(EndsOf(shown, wire, true));
    std::vector<Rect> nodes;
    for (const Node& node : shown.nodes)
        nodes.push_back(CoverOf(node));

    RoutedLevel& routed = m_routed[static_cast<std::size_t>(level.level)];
    const bool isSame = routed.wires == wires && routed.nodes == nodes;
    if (!isSame)
    {
        std::vector<Way> ways = RouteWires(wires, nodes);
        routed = {std::move(wires), std::move(nodes), std::move(ways)};
    }
    return routed.ways;
}

void GraphPicture::GatherTube(const Drawing& drawing, const PlacedLevel& level, const Wire& wire)
{
    const Level& shown = LevelOf(drawing, level);
    // Straight out of a side turned by hand, but only across if every node is turned.
    const auto outOf = [&](int place) -> const Mat4& {
        const PlacedNode& node = level.nodes[static_cast<std::size_t>(place)];
        return node.side == Side::Front ? node.body : level.frame;
    };
    const WireEnds ends = EndsOf(shown, wire, false);
    const Vec3 start = PointAt(level.frame, ends.start);
    const Vec3 end = PointAt(level.frame, ends.end);
    const float scale = ScaleOf(level.frame);
    const float reach = std::clamp(Length(end - start) / scale * 0.45f, 50.0f, 240.0f);

    m_tubes.push_back({.start = start,
                       .thickness = 4.6f * scale,
                       .leaves = start + Along(outOf(wire.from), {reach, 0.0f, 0.0f}),
                       .pulse = IsOnTheBeat(shown, wire) ? 1.0f : 0.0f,
                       .arrives = end - Along(outOf(wire.to), {reach, 0.0f, 0.0f}),
                       .ran = PulseAt(drawing.seconds),
                       .end = end,
                       .colour = ColourOf(WireCarries(shown, wire))});
}

/// Straight pieces a couple of pixels wide, with the beat as a square running along them.
void GraphPicture::GatherLines(const Drawing& drawing,
                               const PlacedLevel& level,
                               const Wire& wire,
                               const Way& way)
{
    const Level& shown = LevelOf(drawing, level);
    const Vec3 colour = ColourOf(WireCarries(shown, wire));
    const auto add = [&](Vec3 from, Vec3 to, float width) {
        m_lines.push_back({.from = PointAt(level.frame, from),
                           .width = width,
                           .to = PointAt(level.frame, to),
                           .colour = colour});
    };
    for (std::size_t i = 1; i < way.size(); ++i)
        add(way[i - 1], way[i], drawing.wire);

    const float ran = PulseAt(drawing.seconds);
    if (!IsOnTheBeat(shown, wire) || ran >= 1.0f)
        return;

    const Vec3 beat = PlaceAlong(way, ran);
    add(beat, beat, drawing.wire * 3.0f);
}

void GraphPicture::DrawLevel(const Drawing& drawing,
                             const PlacedLevel& level,
                             int depth,
                             const Paper& paper)
{
    const Sheet sheet{.eye = drawing.view.Eye(),
                      .lens = drawing.view.Lens(),
                      .width = drawing.width,
                      .height = drawing.height,
                      .line = drawing.line,
                      .picture = drawing.paled,
                      .isSquare = drawing.style.isSquare,
                      .isPixelled = drawing.style.isPixelled,
                      .floor = level.frame};
    m_solids.Load(m_blocks);
    glEnable(GL_DEPTH_TEST);
    DrawShadows(sheet, depth);

    // BigPixels draws the big pixels' outlines, once every level is there.
    if (!drawing.style.isPixelled)
    {
        m_wires.Draw(m_tubes, Stage::Outline, sheet);
        m_solids.Draw(Stage::Outline, sheet);
    }
    m_wires.Draw(m_tubes, Stage::Tone, sheet);

    const ScreensNow screens = ScreensIn(drawing);
    paper.NoteSurfaces(true);
    m_solids.Draw(Stage::Tone, sheet);
    m_wireLines.Draw(m_lines, screens.view, drawing.width, drawing.height,
                     drawing.style.isPixelled);
    if (drawing.style.isPixelled)
        m_screens.ClearPlaces(m_looks, screens.view);
    paper.NoteSurfaces(false);

    if (!drawing.style.isPixelled)
        m_screens.Draw(m_looks, screens);
    m_allLooks.insert(m_allLooks.end(), m_looks.begin(), m_looks.end());
}

/// Each spot is darkened once, however many shadows fall on it.
void GraphPicture::DrawShadows(const Sheet& sheet, int depth)
{
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_NOTEQUAL, depth, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    m_solids.Draw(Stage::Shadow, sheet);
    m_wires.Draw(m_tubes, Stage::Shadow, sheet);
    glDisable(GL_STENCIL_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void GraphPicture::FillScreens(const Drawing& drawing, const Paper& small, int times)
{
    m_screens.FillPlaces(m_allLooks, ScreensIn(drawing), small, times);
}

} // namespace gv::prototype
