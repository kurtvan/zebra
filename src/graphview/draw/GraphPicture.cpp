// Turns nodes and wires into blocks, lines and little screens. See GraphPicture.hpp.

#include "graphview/draw/GraphPicture.hpp"

#include "graphview/Displays.hpp"
#include "graphview/PicturesSeen.hpp"
#include "graphview/Signals.hpp"
#include "graphview/StudyLook.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace gv::graphview {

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
    return {.perUnit = PixelsPerUnit(drawing, body), .line = drawing.line};
}

/// Where a setting's wire can move its slider, along the groove.
auto ReachOf(const Setting& setting, const Rect& groove) -> Stretch
{
    const float middle = ShareOf(setting, setting.value);
    const float half = std::abs(setting.amount) * 0.5f;
    return {Mix(groove.left, groove.right, std::max(middle - half, 0.0f)),
            Mix(groove.left, groove.right, std::min(middle + half, 1.0f))};
}

auto SliderLookOf(const Node& node, int row, const Setting& setting) -> SliderLook
{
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
    return look;
}

auto AmountLookOf(const Node& node, int row, const Setting& setting) -> SliderLook
{
    const Rect groove = AmountGrooveOf(node, row);
    const float still = (groove.left + groove.right) * 0.5f;
    return {.groove = groove,
            .knob = still + setting.amount * (groove.right - still),
            .fillsFrom = still,
            .tall = 0.6f};
}

/// On the node's front, in its greys.
auto Inked(SliderLook look, const Node& node, bool isPicked) -> SliderLook
{
    look.above = node.half.z;
    look.empty = isPicked ? kDarkGrey : kGrey;
    look.between = kMiddleGrey;
    look.full = isPicked ? kWhite : kInk;
    return look;
}

auto TickLookOf(const Node& node, int row, bool isPicked) -> TickLook
{
    return {.box = TickBoxOf(node, row),
            .above = node.half.z,
            .isOn = node.rows[static_cast<std::size_t>(row)].isOn,
            .empty = isPicked ? kDarkGrey : kWhite,
            .full = isPicked ? kWhite : kInk};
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

    const bool isPicked = IsPicked(drawing, level, placed);
    if (StudyNow().isOn())
        return GatherStudyNode(drawing, level, placed, isPicked);

    AddBlock({.body = placed.body,
              .half = node.half,
              .open = HoleOf(placed),
              .tone = isPicked ? kInk * 1.6f : kWhite,
              .isGroup = node.IsGroup() ? 1.0f : 0.0f});
    GatherScreen(drawing, level, placed); // first: it goes by the number of the block just added
    GatherPins(drawing, level, placed);
    if (IsTiny(node, PixelsPerUnit(drawing, placed.body)))
        return;

    if (!node.isCollapsed && FaceStrength(placed) > 0.5f && placed.front > kEdgeOn)
        GatherRows(drawing, node, placed, isPicked);
}

/// The look study's (StudyLook.hpp): a black block as big as its picture, or as tall as all that
/// hangs from it while it's seen from the side. A group has more pages behind it, and a selected
/// one a second border.
void GraphPicture::GatherStudyNode(const Drawing& drawing,
                                   const PlacedLevel& level,
                                   const PlacedNode& placed,
                                   bool isPicked)
{
    const Node& node = LevelOf(drawing, level).nodes[static_cast<std::size_t>(placed.node)];
    const float pixel = 1.0f / PixelsPerUnit(drawing, placed.body);
    const bool isFromFront = std::abs(placed.front) > std::abs(placed.left);
    const Rect picture = PictureOnFace(node);
    const Rect face =
        isFromFront ? picture : Rect{-node.half.x, -node.half.y, node.half.x, node.half.y};
    const Vec3 middle{(face.left + face.right) * 0.5f, (face.bottom + face.top) * 0.5f, 0.0f};
    const Vec3 half{(face.right - face.left) * 0.5f, (face.top - face.bottom) * 0.5f, node.half.z};

    const auto addCard = [&](float grown, float aside, float behind, Vec3 tone) {
        const float height = node.half.z - behind;
        AddBlock({.body = placed.body * Moved({middle.x + aside, middle.y + aside, height}),
                  .half = {half.x + grown, half.y + grown, 0.05f},
                  .tone = tone,
                  .castsShadow = 0.0f,
                  .isPlain = 1.0f});
    };
    if (isPicked && isFromFront)
    {
        addCard(5.0f * pixel, 0.0f, 4.0f, kInk);
        addCard(3.0f * pixel, 0.0f, 2.0f, kWhite);
    }
    if (node.IsGroup() && isFromFront && HoleOf(placed) <= 0.0f)
    {
        addCard(0.0f, 6.0f * pixel, 12.0f, kWhite);
        addCard(0.0f, 3.0f * pixel, 8.0f, kWhite);
    }
    AddBlock({.body = placed.body * Moved(middle),
              .half = half,
              .open = HoleOf(placed),
              .tone = kInk,
              .isGroup = 0.0f});
    GatherScreen(drawing, level, placed);
}

void GraphPicture::GatherScreen(const Drawing& drawing,
                                const PlacedLevel& level,
                                const PlacedNode& placed)
{
    const Node& node = LevelOf(drawing, level).nodes[static_cast<std::size_t>(placed.node)];
    const float strength = ScreenStrength(node, placed);
    const ScreenShown shown = ScreenShownBy(drawing.graph, level.level, placed.node);
    const bool isTiny = IsScreenTiny(node, shown.screen, PixelsPerUnit(drawing, placed.body));
    if (shown.screen == Screen::None || strength <= 0.0f || isTiny)
        return;

    ScreenLook look{.face = ScreenOf(node),
                    .height = node.half.z + kAboveFace,
                    .body = placed.body,
                    .strength = strength,
                    .under = m_blocks.back().tone,
                    .number = m_blocks.back().number};
    if (IsDisplay(shown.screen))
        return GatherDisplay(drawing, shown, look);

    const ScreenPicture* picture = PictureOf(drawing, shown);
    if (picture != nullptr)
        look.picture = *picture;
    m_looks.push_back(std::move(look));
}

/// Placed on the big pixels it will be seen in.
void GraphPicture::GatherDisplay(const Drawing& drawing,
                                 const ScreenShown& shown,
                                 const ScreenLook& on)
{
    m_displayLooks.push_back({.shown = shown,
                              .place = PlaceDots(on.face, on.height, on.body, drawing.view,
                                                 {drawing.width, drawing.height}),
                              .height = on.height,
                              .body = on.body,
                              .number = on.number});
}

/// What's on its rows but the words: sliders with their amounts, and checkboxes.
void GraphPicture::GatherRows(const Drawing& drawing,
                              const Node& node,
                              const PlacedNode& placed,
                              bool isPicked)
{
    const PixelSizes pixels = PixelSizesOn(drawing, placed.body);
    const auto add = [&](const Parts& parts) {
        for (const Solid& part : parts)
            AddBlock(part);
    };

    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        if (shown.kind == Row::Kind::Checkbox && !shown.isControlDrawn)
            add(TickBlocks(placed.body, TickLookOf(node, row, isPicked), pixels));
        if (shown.setting < 0)
            continue;

        const Setting& setting = drawing.graph.settings[static_cast<std::size_t>(shown.setting)];
        const SliderLook slider = Inked(SliderLookOf(node, row, setting), node, isPicked);
        add(SliderBlocks(placed.body, slider, pixels));
        if (!shown.hasAmount)
            continue;

        const SliderLook amount = Inked(AmountLookOf(node, row, setting), node, isPicked);
        add(SliderBlocks(placed.body, amount, pixels));
    }
}

/// Those a wire in hand can go in stand out, and the one it's over most. The rest step back. So do
/// those that are lit: a press would take them, or a node in hand would be wired by them.
auto GraphPicture::LookOfPin(const Drawing& drawing,
                             const PlacedLevel& level,
                             const PlacedNode& placed,
                             const Pin& pin) -> PinLook
{
    constexpr float kAccepts = 1.6f;
    constexpr float kIsOver = 2.1f;
    constexpr float kStepsBack = 0.6f;
    constexpr float kLeastLit = 7.0f; // pixels across, however small its node is

    const Level& shown = LevelOf(drawing, level);
    const Node& node = shown.nodes[static_cast<std::size_t>(placed.node)];
    PinLook look{.at = pin.isInput ? InputPin(node, pin.row) : OutputPin(node, pin.row)};

    const LitWire* lit = FindLit(drawing, level, pin);
    if (lit != nullptr)
    {
        const float pixelsWide = 2.0f * kPinHalf * PixelsPerUnit(drawing, placed.body);
        look.colour = lit->wire >= 0 ? lit->colour : ColourOf(CarriedBy(shown, pin));
        look.grown = std::max(kIsOver, kLeastLit / pixelsWide);
        return look;
    }

    const WireInHand* held = WireHeldOn(drawing, level);
    const bool isAccepting = held != nullptr && CanWire(placed, pin.isInput) &&
                             std::ranges::find(held->takers, pin) != held->takers.end();
    const bool isAside = held != nullptr && !isAccepting && pin != held->fixed;
    const bool isWired = !pin.isInput || node.rows[static_cast<std::size_t>(pin.row)].isWired;

    if ((isWired && !isAside) || isAccepting)
        look.colour = ColourOf(CarriedBy(shown, pin));
    if (isAccepting)
        look.grown = held->over == pin ? kIsOver : kAccepts;
    if (isAside)
        look.grown = kStepsBack;
    return look;
}

/// Of a node that's too small for them, only one that's lit.
void GraphPicture::GatherPins(const Drawing& drawing,
                              const PlacedLevel& level,
                              const PlacedNode& placed)
{
    const Level& shown = LevelOf(drawing, level);
    const Node& node = shown.nodes[static_cast<std::size_t>(placed.node)];
    const PixelSizes pixels = PixelSizesOn(drawing, placed.body);
    const bool hasOnlyLit = IsTiny(node, pixels.perUnit);
    if (hasOnlyLit && drawing.lit.empty())
        return;

    for (const Pin& pin : PinsOf(shown, placed.node))
    {
        if (hasOnlyLit && FindLit(drawing, level, pin) == nullptr)
            continue;

        const PinLook look = LookOfPin(drawing, level, placed, pin);
        for (const Solid& part : PinBlocks(placed.body, look, pixels))
            AddBlock(part);
    }
}

void GraphPicture::GatherWires(const Drawing& drawing, const PlacedLevel& level)
{
    const Level& shown = LevelOf(drawing, level);
    const WireInHand* held = WireHeldOn(drawing, level);
    const SeenLevel seen = SeenIn(drawing, level);
    const std::vector<LitWire> lit = LitOn(drawing, level);
    WireRoutes& routes = m_routed[static_cast<std::size_t>(level.level)];
    RouteLevel(seen, routes);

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

        const std::vector<Piece> pieces = PiecesOf(routes.ways[i], routes.wires[i], seen.toward);
        const auto glow = std::ranges::find(lit, static_cast<int>(i), &LitWire::wire);
        if (glow != lit.end())
            GatherGlow(drawing, level, pieces, glow->colour);
        GatherLines(drawing, level, wire, pieces);
    }

    if (held != nullptr)
        GatherWireInHand(drawing, level, *held);

    GatherTagLines(drawing, level);
}

/// Round a wire, just behind it.
void GraphPicture::GatherGlow(const Drawing& drawing,
                              const PlacedLevel& level,
                              const std::vector<Piece>& pieces,
                              Vec3 colour)
{
    constexpr float kWider = 4.0f; // than the wire
    constexpr float kBehind = 2.0f;
    const Vec3 back{0.0f, 0.0f, -kBehind};
    for (const Piece& piece : pieces)
        AddLine(level, {piece.from + back, piece.to + back}, drawing.wire * kWider, colour);
}

/// Straight pieces a couple of pixels wide, with the beat as a square running along them.
void GraphPicture::GatherLines(const Drawing& drawing,
                               const PlacedLevel& level,
                               const Wire& wire,
                               const std::vector<Piece>& pieces)
{
    const Level& shown = LevelOf(drawing, level);
    const Vec3 colour = ColourOfWire(shown, wire);
    const std::vector<Piece> dashes = wire.isBroken ? DashesOf(pieces) : std::vector<Piece>{};
    for (const Piece& piece : wire.isBroken ? dashes : pieces)
        AddLine(level, piece, drawing.wire, colour);

    const float ran = PulseAt(drawing.seconds);
    if (wire.isBroken || !IsOnTheBeat(drawing.graph, shown, wire) || ran >= 1.0f)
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
            if (HasWire(seen.level, tag.pin, lifted))
                continue;

            const Vec3 pin = EndOf(seen, tag.pin);
            const Vec3 onPlane = AtHeight(pin, seen.toward, kWirePlane);
            const bool isOnLeft = tag.box.right < onPlane.x;
            const Vec3 edge{isOnLeft ? tag.box.right : tag.box.left, onPlane.y, kWirePlane};
            const float underPin = pin.z - kPinHalf * 0.5f; // so it stops at the pin's edge
            AddLine(level,
                    {AtHeight(edge, seen.toward, underPin), AtHeight(pin, seen.toward, underPin)},
                    drawing.line, drawing.isOnWhite ? kInk : kPaper);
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
                      .floor = level.frame};
    m_solids.Load(m_blocks);
    glEnable(GL_DEPTH_TEST);
    DrawShadows(sheet, depth);

    // BigPixels draws the outlines, once every level is there.
    const Mat4 view = drawing.view.Lens() * drawing.view.Eye();
    paper.NoteSurfaces(true);
    m_solids.Draw(Stage::Tone, sheet);
    m_wireLines.Draw(m_lines, view, drawing.width, drawing.height);
    m_displays.Draw(drawing.graph, m_displayLooks, view, drawing.hasDarkDisplays || StudyNow().isOn());
    m_screens.ClearPlaces(m_looks, view);
    paper.NoteSurfaces(false);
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
    glDisable(GL_STENCIL_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void GraphPicture::FillScreens(const Drawing& drawing, const Paper& small, int times)
{
    const Mat4 view = drawing.view.Lens() * drawing.view.Eye();
    m_screens.FillPlaces(m_allLooks, drawing.pictures.colours, view, small, times);
}

} // namespace gv::graphview
