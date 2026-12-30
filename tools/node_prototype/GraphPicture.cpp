// Turns nodes and wires into blocks, lines and little screens. See GraphPicture.hpp.

#include "GraphPicture.hpp"

#include "Displays.hpp"
#include "Signals.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace gv::prototype {

namespace {

constexpr Vec3 kWhite{1.0f, 1.0f, 1.0f};
constexpr Vec3 kGrey{0.80f, 0.82f, 0.84f};
constexpr Vec3 kMiddleGrey{0.56f, 0.59f, 0.62f};
constexpr Vec3 kDarkGrey{0.36f, 0.39f, 0.43f};

/// How much of its front a group has lost: none until what's on it is fading, then quickly, so the
/// front is never left blank.
auto HoleOf(const PlacedNode& placed) -> float
{
    const float left = 1.0f - SmoothStep(0.05f, 0.95f, placed.open);
    return 1.0f - left * left * left;
}

auto ScreensIn(const Drawing& drawing) -> ScreensNow
{
    return {.graph = drawing.graph,
            .seconds = drawing.seconds,
            .view = drawing.view.Lens() * drawing.view.Eye(),
            .picture = drawing.picture,
            .shape = drawing.width / drawing.height};
}

auto IsOnTheBeat(const Graph& graph, const Level& level, const Wire& wire) -> bool
{
    const Pin pin{wire.from, wire.fromRow, false};
    const Node& from = level.nodes[static_cast<std::size_t>(wire.from)];
    if (CarriedBy(level, pin) == Carries::Audio || from.gives == Gives::Band)
        return true;
    if (wire.fromRow < 0)
        return false;

    const int passedOn = from.rows[static_cast<std::size_t>(wire.fromRow)].setting;
    return passedOn >= 0 && graph.settings[static_cast<std::size_t>(passedOn)].isOnBeat;
}

auto ColourOfWire(const Level& level, const Wire& wire) -> Vec3
{
    return ColourOf(CarriedBy(level, {wire.from, wire.fromRow, false}));
}

auto PixelSizesOn(const Drawing& drawing, const Mat4& body) -> PixelSizes
{
    return {.perUnit = PixelsPerUnit(drawing, body),
            .line = drawing.line,
            .areSquare = drawing.style.isSquare,
            .areBig = drawing.style.isPixelled};
}

/// Where a setting's wire can move its slider, along the groove.
auto ReachOf(const Setting& setting, const Rect& groove) -> Stretch
{
    const float middle = ShareOf(setting, setting.value);
    const float half = std::abs(setting.amount) * 0.5f;
    return {Mix(groove.left, groove.right, std::max(middle - half, 0.0f)),
            Mix(groove.left, groove.right, std::min(middle + half, 1.0f))};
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
    m_displayLooks.clear();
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
              .tone = isPicked ? kInk * 1.6f : kWhite});
    if (IsTiny(node, PixelsPerUnit(drawing, placed.body)))
        return;

    GatherScreen(drawing, level, placed); // first: it goes by the number of the block just added
    GatherPins(drawing, level, placed);
    if (FaceStrength(placed) > 0.5f && placed.front > kEdgeOn)
        GatherSliders(drawing, node, placed, isPicked);
}

void GraphPicture::GatherScreen(const Drawing& drawing,
                                const PlacedLevel& level,
                                const PlacedNode& placed)
{
    const Node& node = LevelOf(drawing, level).nodes[static_cast<std::size_t>(placed.node)];
    // A place in big pixels is either there or not, so there it's gone sooner.
    const float shows = FaceStrength(placed);
    const float strength = drawing.style.isPixelled ? 2.0f * shows - 1.0f : shows;
    const ScreenShown shown = ScreenShownBy(drawing.graph, level.level, placed.node);
    if (shown.screen == Screen::None || strength <= 0.01f)
        return;

    const ScreenLook look{.shows = shown.screen,
                          .face = ScreenOf(node),
                          .height = node.half.z + kAboveFace,
                          .body = placed.body,
                          .strength = strength,
                          .corner = drawing.style.isSquare ? 0.0f : 10.0f,
                          .under = m_blocks.back().tone,
                          .number = m_blocks.back().number};
    if (IsDisplay(shown.screen))
        GatherDisplay(drawing, shown, look);
    else
        m_looks.push_back(look);
}

/// Its marks, made for the big pixels it will be seen in, or for smooth shapes.
void GraphPicture::GatherDisplay(const Drawing& drawing,
                                 const ScreenShown& shown,
                                 const ScreenLook& on)
{
    constexpr float kSoftLine = 1.7f; // times a usual one
    DisplayLook look{.height = on.height,
                     .body = on.body,
                     .strength = on.strength,
                     .corner = on.corner,
                     .number = on.number};
    if (drawing.style.isPixelled)
    {
        look.place =
            PlaceDots(on.face, on.height, on.body, drawing.view, {drawing.width, drawing.height});
    }
    else
    {
        const float line = drawing.line / PixelsPerUnit(drawing, on.body);
        look.place = {.face = on.face,
                      .canvas = {.wide = on.face.right - on.face.left,
                                 .tall = on.face.top - on.face.bottom,
                                 .line = drawing.style.isSquare ? line : line * kSoftLine}};
    }
    look.marks = DrawDisplay(drawing.graph, shown, look.place.canvas);
    m_displayLooks.push_back(std::move(look));
}

void GraphPicture::GatherSliders(const Drawing& drawing,
                                 const Node& node,
                                 const PlacedNode& placed,
                                 bool isPicked)
{
    const PixelSizes pixels = PixelSizesOn(drawing, placed.body);
    const auto add = [&](SliderLook look) {
        look.above = node.half.z;
        look.empty = isPicked ? kDarkGrey : kGrey;
        look.between = kMiddleGrey;
        look.full = isPicked ? kWhite : kInk;
        for (const Solid& part : SliderBlocks(placed.body, look, pixels))
            AddBlock(part);
    };

    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        if (shown.setting < 0)
            continue;

        const Setting& setting = drawing.graph.settings[static_cast<std::size_t>(shown.setting)];
        const Rect groove = GrooveOf(node, row);
        const auto placeOf = [&](float value) {
            return Mix(groove.left, groove.right, ShareOf(setting, value));
        };
        SliderLook look{.groove = groove, .knob = placeOf(setting.value), .fillsFrom = groove.left};
        if (setting.isMoved)
        {
            look.reach = ReachOf(setting, groove);
            look.now = placeOf(setting.now);
        }
        add(look);
        if (!shown.hasAmount)
            continue;

        const Rect amount = AmountGrooveOf(node, row);
        const float still = (amount.left + amount.right) * 0.5f;
        add({.groove = amount,
             .knob = still + setting.amount * (amount.right - still),
             .fillsFrom = still,
             .tall = 0.6f});
    }
}

/// Those a wire in hand can go in stand out, and the one it's over most.
void GraphPicture::GatherPins(const Drawing& drawing,
                              const PlacedLevel& level,
                              const PlacedNode& placed)
{
    constexpr float kAccepts = 1.6f;
    constexpr float kIsOver = 2.1f;
    const Level& shown = LevelOf(drawing, level);
    const Node& node = shown.nodes[static_cast<std::size_t>(placed.node)];
    const WireInHand* held = WireHeldOn(drawing, level);
    const PixelSizes pixels = PixelSizesOn(drawing, placed.body);
    for (const Pin& pin : PinsOf(shown, placed.node))
    {
        const bool isAccepting =
            held != nullptr && CanWire(placed, pin.isInput) && Accepts(shown, *held, pin);
        const bool isColoured = !pin.isInput || isAccepting || WireInto(shown, pin) >= 0;
        PinLook look{.at = pin.isInput ? InputPin(node, pin.row) : OutputPin(node, pin.row)};
        if (isColoured)
            look.colour = ColourOf(CarriedBy(shown, pin));
        if (isAccepting)
            look.grown = held->over == pin ? kIsOver : kAccepts;
        for (const Solid& part : PinBlocks(placed.body, look, pixels))
            AddBlock(part);
    }
}

void GraphPicture::GatherWires(const Drawing& drawing, const PlacedLevel& level)
{
    const Level& shown = LevelOf(drawing, level);
    const WireInHand* held = WireHeldOn(drawing, level);
    const RoutedLevel* routed = drawing.style.isSquare ? &RouteLevel(drawing, level) : nullptr;
    const Vec3 toward = SeenIn(drawing, level).toward;
    for (std::size_t i = 0; i < shown.wires.size(); ++i)
    {
        const Wire& wire = shown.wires[i];
        const auto isSeen = [&](int node) {
            const auto place = static_cast<std::size_t>(node);
            return IsInSight(drawing, shown.nodes[place], level.nodes[place].body);
        };
        const bool isInHand = held != nullptr && held->lifted == static_cast<int>(i);
        if (isInHand || (!isSeen(wire.from) && !isSeen(wire.to)))
            continue;

        if (routed != nullptr)
            GatherLines(drawing, level, wire, PiecesOf(routed->ways[i], routed->wires[i], toward));
        else
            GatherTube(drawing, level, wire);
    }

    if (held != nullptr)
        GatherWireInHand(drawing, level, *held);
    GatherTagLines(drawing, level);
}

/// Worked out again only when a node or a pin has moved.
auto GraphPicture::RouteLevel(const Drawing& drawing, const PlacedLevel& level)
    -> const RoutedLevel&
{
    const Level& shown = LevelOf(drawing, level);
    const SeenLevel seen = SeenIn(drawing, level);
    std::vector<Rect> nodes;
    for (int node = 0; node < static_cast<int>(shown.nodes.size()); ++node)
        nodes.push_back(CoverOf(seen, node));
    std::vector<WireEnds> wires;
    for (const Wire& wire : shown.wires)
        wires.push_back(EndsOf(seen, wire, nodes));

    RoutedLevel& routed = m_routed[static_cast<std::size_t>(level.level)];
    const bool isSame = routed.wires == wires && routed.nodes == nodes;
    if (!isSame)
    {
        std::vector<Way> ways = RouteWires(wires, nodes);
        routed = {std::move(wires), std::move(nodes), std::move(ways)};
    }
    return routed;
}

void GraphPicture::GatherTube(const Drawing& drawing, const PlacedLevel& level, const Wire& wire)
{
    const Level& shown = LevelOf(drawing, level);
    const SeenLevel seen = SeenIn(drawing, level);
    const auto bodyOf = [&](int node) -> const Mat4& {
        return level.nodes[static_cast<std::size_t>(node)].body;
    };
    const Vec3 start = PointAt(level.frame, PlaceOf(seen, {wire.from, wire.fromRow, false}));
    const Vec3 end = PointAt(level.frame, PlaceOf(seen, {wire.to, wire.toRow, true}));
    const float scale = ScaleOf(level.frame);
    const float reach = std::clamp(Length(end - start) / scale * 0.45f, 50.0f, 240.0f);

    m_tubes.push_back({.start = start,
                       .thickness = 4.6f * scale,
                       .leaves = start + Along(bodyOf(wire.from), {reach, 0.0f, 0.0f}),
                       .pulse = IsOnTheBeat(drawing.graph, shown, wire) ? 1.0f : 0.0f,
                       .arrives = end - Along(bodyOf(wire.to), {reach, 0.0f, 0.0f}),
                       .ran = PulseAt(drawing.seconds),
                       .end = end,
                       .colour = ColourOfWire(shown, wire)});
}

/// Straight pieces a couple of pixels wide, with the beat as a square running along them.
void GraphPicture::GatherLines(const Drawing& drawing,
                               const PlacedLevel& level,
                               const Wire& wire,
                               const std::vector<Piece>& pieces)
{
    const Level& shown = LevelOf(drawing, level);
    const Vec3 colour = ColourOfWire(shown, wire);
    for (const Piece& piece : pieces)
        AddLine(level, piece, drawing.wire, colour);

    const float ran = PulseAt(drawing.seconds);
    if (!IsOnTheBeat(drawing.graph, shown, wire) || ran >= 1.0f)
        return;

    const Vec3 beat = PlaceAlong(pieces, ran);
    AddLine(level, {beat, beat}, drawing.wire * 3.0f, colour);
}

void GraphPicture::AddLine(const PlacedLevel& level, const Piece& piece, float width, Vec3 colour)
{
    m_lines.push_back({.from = PointAt(level.frame, piece.from),
                       .width = width,
                       .to = PointAt(level.frame, piece.to),
                       .colour = colour});
}

/// From the pin it's in to the hand, in front of everything.
void GraphPicture::GatherWireInHand(const Drawing& drawing,
                                    const PlacedLevel& level,
                                    const WireInHand& held)
{
    constexpr float kOutOfPin = 12.0f;
    constexpr float kInFront = 300.0f;
    const SeenLevel seen = SeenIn(drawing, level);
    const Vec3 pin = EndOf(seen, held.fixed);
    const Vec3 onPlane = AtHeight(pin, seen.toward, kWirePlane);
    const Vec3 start = held.fixed.isInput ? held.loose : onPlane;
    const Vec3 end = held.fixed.isInput ? onPlane : held.loose;
    const Way way = RouteWires({{.start = start,
                                 .end = end,
                                 .leaves = start.x + kOutOfPin,
                                 .arrives = end.x - kOutOfPin}},
                               {})
                        .front();

    const Vec3 colour = ColourOf(CarriedBy(seen.level, held.fixed));
    for (std::size_t i = 1; i < way.size(); ++i)
    {
        const bool isByPin = i == (held.fixed.isInput ? way.size() - 1 : 1);
        const float height = isByPin ? pin.z : kInFront;
        AddLine(level,
                {AtHeight(way[i - 1], seen.toward, height), AtHeight(way[i], seen.toward, height)},
                drawing.wire, colour);
    }
}

/// A thin line from each name tag to its pin, where there's no wire to lead there.
void GraphPicture::GatherTagLines(const Drawing& drawing, const PlacedLevel& level)
{
    const SeenLevel seen = SeenIn(drawing, level);
    const WireInHand* held = WireHeldOn(drawing, level);
    const int lifted = held != nullptr ? held->lifted : -1;
    for (const PlacedNode& placed : level.nodes)
    {
        for (const Tag& tag : TagsOf(seen, placed.node))
        {
            if (drawing.style.isSquare && HasWire(seen.level, tag.pin, lifted))
                continue;

            const Vec3 pin = EndOf(seen, tag.pin);
            const Vec3 onPlane = AtHeight(pin, seen.toward, kWirePlane);
            const bool isOnLeft = tag.box.right < onPlane.x;
            const Vec3 edge{isOnLeft ? tag.box.right : tag.box.left, onPlane.y, kWirePlane};
            const float underPin = pin.z - kPinHalf * 0.5f; // so it stops at the pin's edge
            AddLine(level,
                    {AtHeight(edge, seen.toward, underPin), AtHeight(pin, seen.toward, underPin)},
                    drawing.line, kInk);
        }
    }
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
    {
        m_displays.DrawDots(m_displayLooks, screens.view, drawing.hasDarkDisplays);
        m_screens.ClearPlaces(m_looks, screens.view);
    }
    paper.NoteSurfaces(false);

    if (!drawing.style.isPixelled)
    {
        m_displays.DrawSmooth(m_displayLooks, screens.view, drawing.hasDarkDisplays);
        m_screens.Draw(m_looks, screens);
    }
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
