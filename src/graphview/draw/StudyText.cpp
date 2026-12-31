// The look study's words, sliders and pins. See StudyText.hpp.

#include "graphview/draw/StudyText.hpp"

#include "graphview/FaceWords.hpp"
#include "graphview/StudyLook.hpp"
#include "graphview/Wiring.hpp"
#include "graphview/Words.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>

namespace gv::graphview {

namespace {

constexpr float kDot = 14.0f / 13.0f; // a dot of the letters on rows: lines are made of the same
constexpr float kWords = 14.0f;
constexpr float kSmallWords = 12.0f;
constexpr float kTitle = 16.0f;
constexpr float kLine = 13.0f; // from a row's top to the line its words stand on

/// The two colours things are written in: on the picture, and under it on a white ground.
struct Inks {
    Vec3 full{kPaper}, edge{kInk};
    bool isInk{false};
};

/// Draws on one node's front.
class FacePen
{
public:
    FacePen(Lettering& lettering, const Mat4& face, Inks inks)
        : m_lettering(lettering)
        , m_face(face)
        , m_inks(inks)
    {
    }

    void Write(std::string_view text, float left, float line, float size) const
    {
        WriteOutlined(m_lettering, text, {left, line, 0.0f}, m_face, size, m_inks.isInk);
    }
    void WriteEndingAt(std::string_view text, float right, float line, float size) const
    {
        Write(text, right - WidthOf(text, size), line, size);
    }
    void Fill(const Rect& box, bool isFull) const
    {
        m_lettering.Fill(box.left, box.bottom, box.right, box.top, m_face,
                         isFull ? m_inks.full : m_inks.edge, 1.0f);
    }
    /// With an edge a dot wide round it.
    void FillOutlined(const Rect& box) const
    {
        FillFused({box});
    }
    /// Boxes that touch, as one shape: one edge round them all, and none between them.
    void FillFused(std::initializer_list<Rect> boxes) const
    {
        for (const Rect& box : boxes)
            Fill({box.left - kDot, box.bottom - kDot, box.right + kDot, box.top + kDot}, false);

        for (const Rect& box : boxes)
            Fill(box, true);
    }
    /// Words that lie partly on something filled: letters there are in the other colour.
    void
    WriteAcross(std::string_view text, float left, float line, float size, float filledTo) const
    {
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            const float at = left + static_cast<float>(i) * size * kLetterWidth;
            const bool isOnFilled = at + size * kLetterWidth * 0.5f < filledTo;
            if (isOnFilled)
                m_lettering.Write(text.substr(i, 1), {at, line, 0.0f}, m_face,
                                  {.size = size, .colour = m_inks.edge});
            else
                Write(text.substr(i, 1), at, line, size);
        }
    }

private:
    Lettering& m_lettering;
    const Mat4& m_face;
    Inks m_inks;
};

/// Where a slider is, across.
struct Track {
    float left{0.0f}, right{0.0f};
    float knob{0.0f};
    float fillsFrom{0.0f};
    std::optional<float> now{};
    float low{0.0f}, high{0.0f}; //!< How far its wire can move it.
};

auto TrackOf(const Setting& setting, float left, float right) -> Track
{
    const auto at = [&](float value) { return Mix(left, right, ShareOf(setting, value)); };
    Track track{.left = left, .right = right, .knob = at(setting.value), .fillsFrom = left};
    if (!setting.isMoved)
        return track;

    const float middle = ShareOf(setting, setting.value);
    const float half = std::abs(setting.amount) * 0.5f;
    track.now = at(setting.now);
    track.low = Mix(left, right, std::max(middle - half, 0.0f));
    track.high = Mix(left, right, std::min(middle + half, 1.0f));
    return track;
}

auto AmountTrack(const Setting& setting, float left, float right) -> Track
{
    const float still = (left + right) * 0.5f;
    return {.left = left,
            .right = right,
            .knob = still + setting.amount * (right - still),
            .fillsFrom = still};
}

/// A thin line, thicker up to the knob. While a wire moves it, an open square is where it is now,
/// between two marks for how far it goes.
void DrawTrack(const FacePen& pen, const Track& track, float y, float size)
{
    const float dot = kDot * size;
    const auto box = [&](float from, float to, float half) {
        return Rect{from, y - half * dot, to, y + half * dot};
    };
    const auto square = [&](float at, float half) {
        return Rect{at - half * dot, y - half * dot, at + half * dot, y + half * dot};
    };

    pen.FillOutlined(box(track.left, track.right, 0.5f));
    pen.FillOutlined(
        box(std::min(track.fillsFrom, track.knob), std::max(track.fillsFrom, track.knob), 1.5f));
    if (track.now)
    {
        pen.FillOutlined({track.low, y - 2.5f * dot, track.low + dot, y + 2.5f * dot});
        pen.FillOutlined({track.high - dot, y - 2.5f * dot, track.high, y + 2.5f * dot});
        pen.FillOutlined(square(*track.now, 3.5f));
        pen.Fill(square(*track.now, 2.5f), false);
    }
    pen.FillOutlined(
        {track.knob - 1.5f * dot, y - 4.5f * dot, track.knob + 1.5f * dot, y + 4.5f * dot});
}

/// A name and a value on one line, in their row.
void WriteNameAndValue(const FacePen& pen,
                       const Row& row,
                       const std::string& value,
                       float line,
                       float size,
                       float right)
{
    const float room = right - row.left;
    const std::string shown = CutToFit(value, size, row.name.empty() ? room : room * 0.6f);
    const float valueWide = shown.empty() ? 0.0f : WidthOf(shown, size) + 5.0f;
    const std::string name = CutToFit(row.name, size, room - valueWide);
    const bool isOutput = row.output && shown.empty();
    if (isOutput)
        pen.WriteEndingAt(name, right, line, size);
    else
        pen.Write(name, row.left, line, size);
    if (!shown.empty())
        pen.WriteEndingAt(shown, right, line, size);
}

/// C: a bar as tall as its words, filled up to its value.
void DrawBar(const FacePen& pen, const Row& row, const Setting& setting, float top)
{
    constexpr float kTall = 15.5f;
    const Track track = TrackOf(setting, row.left - 4.0f, row.right + 4.0f);
    const float bottom = top - kTall;
    const float line = top - 10.5f;

    const Rect filled{track.left, bottom, std::max(track.knob, track.left + 2.0f * kDot), top};
    const Rect restOfLine{track.left, bottom, track.right, bottom + kDot};
    pen.FillFused({filled, restOfLine});

    const std::string number = CutToFit(setting.number, kWords, (row.right - row.left) * 0.6f);
    const float numberAt = row.right - WidthOf(number, kWords);
    const std::string name = CutToFit(row.name, kWords, numberAt - row.left - 5.0f);
    if (track.now)
    {
        const float at = std::clamp(*track.now, track.left + kDot, track.right - kDot);
        pen.FillOutlined({at - kDot, bottom - kDot, at + kDot, top + kDot});
    }
    pen.WriteAcross(name, row.left, line, kWords, track.knob);
    pen.WriteAcross(number, numberAt, line, kWords, track.knob);
}

void DrawAmount(const FacePen& pen, const Row& row, const Setting& setting, float top)
{
    constexpr float kLabel = 48.0f;
    constexpr float kNumber = 36.0f;
    const bool isNarrow = row.right - row.left < 130.0f;
    const float line = top - 9.0f;
    const float labelled = isNarrow ? 0.0f : kLabel;
    if (!isNarrow)
        pen.Write("amount", row.left, line, 11.0f);
    pen.WriteEndingAt(NumberText(setting.amount, 2), row.right, line, 11.0f);
    DrawTrack(pen, AmountTrack(setting, row.left + labelled + 4.0f, row.right - kNumber),
              top - 5.5f, 0.75f);
}

void DrawSlider(const FacePen& pen, const Row& row, const Setting& setting, float top)
{
    const NodeLook look = StudyNow().look;
    const bool isBar = look == NodeLook::Bars;
    if (isBar)
        DrawBar(pen, row, setting, top - 2.0f);
    else if (look == NodeLook::Bottom)
    {
        // The number at the line's end, so the name has the row to itself.
        constexpr float kSmallest = 11.0f;
        const float wide = row.right - row.left;
        const bool fits = WidthOf(setting.number, kSmallest) < wide * 0.5f;
        const std::string number =
            fits ? setting.number : setting.number.substr(0, setting.number.find(' '));
        const float numberAt = row.right - WidthOf(number, kSmallest);
        const auto letters = static_cast<std::size_t>(wide / (kSmallWords * kLetterWidth));
        pen.Write(row.name.substr(0, letters), row.left, top - 11.0f, kSmallWords);
        pen.Write(number, numberAt, top - 23.0f, kSmallest);
        DrawTrack(pen, TrackOf(setting, row.left + 1.0f, numberAt - 6.0f), top - 19.0f, 0.9f);
    }
    else
    {
        const float size = kWords;
        WriteNameAndValue(pen, row, setting.number, top - 12.5f, size, row.right);
        DrawTrack(pen, TrackOf(setting, row.left + 1.0f, row.right - 1.0f), top - 19.5f, 1.0f);
    }
    if (row.hasAmount)
        DrawAmount(pen, row, setting,
                   top - (isBar ? 19.0f : (look == NodeLook::Bottom ? 27.0f : 25.0f)));
}

/// Open, with a solid square in it when it's on.
void DrawTick(const FacePen& pen, const Row& row, float top)
{
    constexpr float kWide = 9.0f * kDot;
    const Rect box{row.right - kWide, top - 3.0f - kWide, row.right, top - 3.0f};
    const auto inside = [&](float by) {
        return Rect{box.left + by, box.bottom + by, box.right - by, box.top - by};
    };
    pen.FillOutlined(box);
    pen.Fill(inside(kDot), false);
    if (row.isOn)
        pen.Fill(inside(2.0f * kDot), true);
}

/// Says that a value is one of a list: a triangle.
void DrawListMark(const FacePen& pen, float right, float line)
{
    const float middle = right - 2.5f * kDot;
    const auto part = [&](int i, float aside) {
        const float half = (2.5f - static_cast<float>(i)) * kDot + aside;
        const float top = line + (6.0f - static_cast<float>(i)) * kDot;
        return Rect{middle - half, top - kDot - aside, middle + half, top + aside};
    };
    for (int i = 0; i < 3; ++i)
        pen.Fill(part(i, kDot), false);
    for (int i = 0; i < 3; ++i)
        pen.Fill(part(i, 0.0f), true);
}

void WriteNote(const FacePen& pen, const Row& row, float line)
{
    for (const std::string& words : row.lines)
    {
        const std::string shown = CutToFit(words, kSmallWords, row.right - row.left);
        if (row.kind == Row::Kind::Warning)
        {
            const float right = row.left + WidthOf(shown, kSmallWords);
            pen.FillOutlined({row.left - 3.0f, line - 3.5f, right + 3.0f, line + 10.0f});
            pen.WriteAcross(shown, row.left, line, kSmallWords, 1e9f);
        }
        else
            pen.Write(shown, row.left, line, kSmallWords);
        line -= 15.0f;
    }
}

void DrawRow(const FacePen& pen, const Graph& graph, const Row& row, float top)
{
    const float size = StudyNow().look == NodeLook::Bottom ? kSmallWords : kWords;
    const float line = top - kLine + (kWords - size) * 0.5f;
    if (row.isControlDrawn || row.isHidden)
        return;
    if (!row.lines.empty())
        return WriteNote(pen, row, line);
    if (row.setting >= 0)
        return DrawSlider(pen, row, graph.settings[static_cast<std::size_t>(row.setting)], top);

    if (row.kind == Row::Kind::Heading)
    {
        Row heading = row;
        heading.name = (row.isOn ? "- " : "+ ") + row.name;
        return WriteNameAndValue(pen, heading, row.value, line, size, row.right);
    }

    const bool isTick = row.kind == Row::Kind::Checkbox;
    const bool isList = !row.value.empty();
    const float aside = isTick ? 14.0f : (isList ? 9.0f : 0.0f);
    if (isList && row.name.empty()) // an option alone stands where names do
    {
        const std::string option = CutToFit(row.value, size, row.right - row.left - aside);
        pen.Write(option, row.left, line, size);
        return DrawListMark(pen, row.left + WidthOf(option, size) + aside, line);
    }
    WriteNameAndValue(pen, row, row.value, line, size, row.right - aside);
    if (isTick)
        DrawTick(pen, row, top);
    if (isList)
        DrawListMark(pen, row.right, line);
}

/// Three small sliders, on a filled square while the node's show: a click hides them, or brings
/// them back.
void DrawSlidersButton(const FacePen& pen, float right, float line, bool isOn)
{
    constexpr float kWide = 11.0f * kDot;
    constexpr std::array<float, 3> kKnobs{6.0f, 2.0f, 5.0f};
    const float left = right - kWide;
    const float bottom = line - kDot;
    if (isOn)
        pen.FillOutlined({left - kDot, bottom - kDot, right + kDot, bottom + kWide + kDot});

    for (std::size_t i = 0; i < kKnobs.size(); ++i)
    {
        const float y = bottom + (1.5f + 4.0f * static_cast<float>(i)) * kDot;
        const float knob = left + kKnobs[i] * kDot;
        const Rect track{left, y, right, y + kDot};
        const Rect handle{knob, y - kDot, knob + 3.0f * kDot, y + 2.0f * kDot};
        for (const Rect& part : {track, handle})
        {
            if (isOn)
                pen.Fill(part, false);
            else
                pen.FillOutlined(part);
        }
    }
}

void WriteTitle(const FacePen& pen, const Node& node, bool isAlone)
{
    const Rect face = PictureOnFace(node);
    const float line = node.half.y - 17.0f;
    const float left = face.left + kStudyMargin;
    const float right = std::max(face.right, face.left + 120.0f) - kStudyMargin;
    const bool hasRows = !node.rows.empty() && !node.isCollapsed;
    const float marks = isAlone ? 0.0f : 14.0f + (hasRows ? 18.0f : 0.0f);
    const float room = right - left - marks;
    const float whole = kTitle * room / std::max(WidthOf(node.title, kTitle), 1.0f);
    const float size = std::clamp(std::floor(whole), 13.0f, kTitle);
    pen.Write(CutToFit(node.title, size, room), left, line, size);
    if (isAlone || !HasCollapseMark(node))
        return;

    pen.WriteEndingAt(node.isCollapsed ? "+" : "-", right, line, kTitle);
    if (hasRows)
        DrawSlidersButton(pen, right - 14.0f, line, !node.hidesSliders);
}

// --- Pins ---------------------------------------------------------------------------------------

constexpr int kReach = 6; // dots from a pin's middle to the edge of its drawing

/// The 2D graph's shapes (app/WireLook.hpp), in dots.
auto IsInShape(Carries carries, int x, int y) -> bool
{
    const int across = std::abs(x);
    const int up = std::abs(y);
    switch (carries)
    {
        case Carries::Picture:
            return x * x + y * y <= 18;
        case Carries::Number:
            return across + up <= 5;
        case Carries::Audio:
            return across <= 3 && up <= 3;
        case Carries::Object:
            return x >= -3 && 5 - x >= up * 2 - 1 && up <= 4;
        case Carries::Field:
            return up <= 4 && across + (up + 1) / 2 <= 5;
    }
    return false;
}

auto IsAtEdge(Carries carries, int x, int y, bool isInside) -> bool
{
    for (const auto& [right, up] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
    {
        if (IsInShape(carries, x + right, y + up) != isInside)
            return true;
    }
    return false;
}

/// An edge of ink, a ring of colour and the colour or ink in it. Nullopt: nothing's there.
auto ShadeOfDot(Carries carries, int x, int y, bool isWired) -> std::optional<Vec3>
{
    const bool isInside = IsInShape(carries, x, y);
    if (!isInside)
        return IsAtEdge(carries, x, y, false) ? std::optional(kInk) : std::nullopt;

    const bool isColoured = isWired || IsAtEdge(carries, x, y, true);
    return isColoured ? ColourOf(carries) : kInk;
}

void DrawPin(Lettering& lettering,
             Carries carries,
             bool isWired,
             Vec3 at,
             const Mat4& on,
             float dot)
{
    for (int y = -kReach; y <= kReach; ++y)
    {
        for (int x = -kReach; x <= kReach; ++x)
        {
            const std::optional<Vec3> shade = ShadeOfDot(carries, x, y, isWired);
            if (!shade)
                continue;

            const float left = at.x + (static_cast<float>(x) - 0.5f) * dot;
            const float bottom = at.y + (static_cast<float>(y) - 0.5f) * dot;
            lettering.Fill(left, bottom, left + dot, bottom + dot, on, *shade, 1.0f);
        }
    }
}

/// A setting that nothing's wired to, seen from the front: only a hint that a wire could go there.
void DrawSpeck(Lettering& lettering, Carries carries, Vec3 at, const Mat4& on)
{
    for (const auto& [half, colour] : {std::pair{2.6f, kInk}, {1.5f, ColourOf(carries)}})
        lettering.Fill(at.x - half, at.y - half, at.x + half, at.y + half, on, colour, 1.0f);
}

} // namespace

void WriteOutlined(Lettering& lettering,
                   std::string_view text,
                   Vec3 at,
                   const Mat4& on,
                   float size,
                   bool isInk)
{
    constexpr int kEdge = 2; // dots
    const float dot = size / 13.0f;
    const Vec3 colour = isInk ? kInk : kPaper;
    const Vec3 edge = isInk ? kPaper : kInk;
    for (int x = -kEdge; x <= kEdge; ++x)
    {
        for (int y = -kEdge; y <= kEdge; ++y)
        {
            const bool isCorner = std::abs(x) + std::abs(y) > 3;
            const Vec3 aside{static_cast<float>(x) * dot, static_cast<float>(y) * dot, 0.0f};
            if (!isCorner)
                lettering.Write(text, at + aside, on, {.size = size, .colour = edge});
        }
    }
    lettering.Write(text, at, on, {.size = size, .colour = colour});
}

void WriteStudyFace(Lettering& lettering,
                    const Drawing& drawing,
                    const Node& node,
                    const PlacedNode& placed)
{
    constexpr float kLeastPixels = 9.0f; // smaller words are only in the picture's way
    const float pixels = PixelsPerUnit(drawing, placed.body);
    if (FaceStrength(placed) < 0.5f)
        return;

    const Mat4 face = placed.body * Moved({0.0f, 0.0f, node.half.z + 3.0f * kAboveFace});
    const FacePen onPicture(lettering, face, {});
    const Inks under = drawing.isOnWhite ? Inks{kInk, kPaper, true} : Inks{};
    const FacePen underPicture(lettering, face, under);
    const bool isTooSmall = pixels * kWords < kLeastPixels;

    WriteTitle(onPicture, node, isTooSmall);
    if (isTooSmall || node.isCollapsed || node.hidesSliders)
        return;

    if (HasTail(node))
    {
        const float left = -node.half.x;
        const float foot = node.half.y - node.faceTall;
        underPicture.FillOutlined({left, -node.half.y, left + kDot, foot - 2.0f * kDot});
    }
    if (node.more > 0)
        onPicture.Write("+ " + std::to_string(node.more) + " more", -node.half.x + kStudyMargin,
                        node.half.y - node.moreTop - 12.0f, kSmallWords);
    for (const Row& row : node.rows)
        DrawRow(row.isOnFace ? onPicture : underPicture, drawing.graph, row, node.half.y - row.top);
}

void DrawStudyPins(Lettering& lettering, const Drawing& drawing, const PlacedLevel& level)
{
    constexpr float kLeastPixels = 0.45f; // a unit's: smaller, and a shape is only a speck
    const SeenLevel seen = SeenIn(drawing, level);
    const Mat4 plane = level.frame * Moved({0.0f, 0.0f, kWirePlane});
    for (const PlacedNode& placed : level.nodes)
    {
        const Node& node = seen.level.nodes[static_cast<std::size_t>(placed.node)];
        const bool isSeen = IsInSight(drawing, node, placed.body) && FaceStrength(placed) > 0.5f &&
                            PixelsPerUnit(drawing, placed.body) >= kLeastPixels;
        if (!isSeen)
            continue;

        for (const Pin& pin : PinsOf(seen.level, placed.node))
        {
            if (!CanWire(placed, pin.isInput))
                continue;

            const Row* row = pin.row >= 0 ? &node.rows[static_cast<std::size_t>(pin.row)] : nullptr;
            const bool isWired = HasWire(seen.level, pin, -1);
            const bool isSetting = row != nullptr && row->id.starts_with("set:");
            const Vec3 at = AtHeight(PlaceOf(seen, pin), seen.toward, kWirePlane);
            const Carries carries = CarriedBy(seen.level, pin);
            const Vec3 place{at.x, at.y, 0.0f};
            const bool isQuiet = isSetting && !isWired && !ShowsSide(seen, placed.node);
            if (isQuiet)
                DrawSpeck(lettering, carries, place, plane);
            else
                DrawPin(lettering, carries, isWired, place, plane,
                        ShowsSide(seen, placed.node) ? 1.45f : 1.25f);
        }
    }
}

} // namespace gv::graphview
