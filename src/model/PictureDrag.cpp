// The maths of PictureDrag.hpp. Each part changes its settings first, then the picture is moved so
// the point that should stay put (the opposite corner, say) is where it was. That works for any
// fit, turn and pivot.

#include "model/PictureDrag.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <utility>

namespace gv::model {

namespace {

constexpr float kMostScale = 4.0f; //!< The Scale, Width and Height sliders' top.
constexpr float kSmallestSide =
    0.01f; //!< A corner stops here, in frame widths: it can be grabbed again.
constexpr float kSmallestShare = 0.01f; //!< An edge leaves this much of the picture.
constexpr float kTurnStep = 15.0f;      //!< Degrees, for an even turn.
constexpr float kLevelReach = 3.0f;     //!< Degrees from level or upright at which a turn snaps.
constexpr float kNothing = 1e-5f;       //!< Shorter than this can't be measured from.

/// An arrow on the frame in frame widths both ways, so it can be turned.
struct Arrow {
    float x{0.0f};
    float y{0.0f};
};

auto operator+(Arrow a, Arrow b) -> Arrow
{
    return {a.x + b.x, a.y + b.y};
}

auto operator-(Arrow a, Arrow b) -> Arrow
{
    return {a.x - b.x, a.y - b.y};
}

auto Dot(Arrow a, Arrow b) -> float
{
    return a.x * b.x + a.y * b.y;
}

auto TurnedBy(Arrow arrow, float radians) -> Arrow
{
    const float cosine = std::cos(radians);
    const float sine = std::sin(radians);
    return {arrow.x * cosine - arrow.y * sine, arrow.x * sine + arrow.y * cosine};
}

auto InWidths(FramePoint point, float frameHeight) -> Arrow
{
    return {point.x, point.y * frameHeight};
}

auto OnFrame(Arrow arrow, float frameHeight) -> FramePoint
{
    return {arrow.x, arrow.y / frameHeight};
}

auto MiddleOf(const PicturePlacement& placement) -> Arrow
{
    return {placement.middleX, placement.middleY};
}

auto PivotOf(const PicturePlacement& placement) -> Arrow
{
    return {placement.pivotX, placement.pivotY};
}

/// Where the point at `share` of the rectangle is: 0 its middle, 0.5 its right or top side.
auto PointAt(const PicturePlacement& placement, Arrow share) -> Arrow
{
    const Arrow fromMiddle{share.x * placement.width, share.y * placement.height};
    return MiddleOf(placement) + TurnedBy(fromMiddle, placement.turn);
}

/// PointAt backwards.
auto ShareAt(const PicturePlacement& placement, Arrow point) -> Arrow
{
    const Arrow fromMiddle = TurnedBy(point - MiddleOf(placement), -placement.turn);
    return {fromMiddle.x / placement.width, fromMiddle.y / placement.height};
}

/// The corner, side or middle that `part` is, as PointAt takes it.
auto ShareOf(DragPart part) -> Arrow
{
    switch (part)
    {
        case DragPart::BottomLeft:
            return {-0.5f, -0.5f};
        case DragPart::BottomRight:
            return {0.5f, -0.5f};
        case DragPart::TopRight:
            return {0.5f, 0.5f};
        case DragPart::TopLeft:
            return {-0.5f, 0.5f};
        case DragPart::Left:
            return {-0.5f, 0.0f};
        case DragPart::Right:
            return {0.5f, 0.0f};
        case DragPart::Bottom:
            return {0.0f, -0.5f};
        case DragPart::Top:
            return {0.0f, 0.5f};
        case DragPart::Inside:
        case DragPart::Turn:
        case DragPart::Pivot:
            break;
    }

    return {};
}

/// One drag being worked out: the settings, changed step by step.
class Dragging
{
public:
    Dragging(PlacePictureParams& settings,
             const PictureDrag& drag,
             const SnapLines& lines,
             float frameHeight)
        : m_settings(settings)
        , m_drag(drag)
        , m_lines(lines)
        , m_frameHeight(frameHeight)
        , m_start(PlacePicture(settings, frameHeight))
        , m_moved(InWidths(drag.to, frameHeight) - InWidths(drag.from, frameHeight))
    {
    }

    void MovePicture()
    {
        FramePoint moved = OnFrame(m_moved, m_frameHeight);
        const bool mostlyAcross = std::abs(m_moved.x) >= std::abs(m_moved.y);
        const bool goesAcross = !m_drag.even || mostlyAcross;
        const bool goesUp = !m_drag.even || !mostlyAcross;
        const FrameBox box = BoxAround(m_start, m_frameHeight);

        if (goesAcross)
            moved.x +=
                SnapAcross({box.left + moved.x, box.Middle().x + moved.x, box.right + moved.x});
        if (goesUp)
            moved.y += SnapUp({box.bottom + moved.y, box.Middle().y + moved.y, box.top + moved.y});

        m_settings.moveX += goesAcross ? moved.x : 0.0f;
        m_settings.moveY += goesUp ? moved.y : 0.0f;
    }

    void SizeFromCorner()
    {
        const Arrow corner = ShareOf(m_drag.part);
        const Arrow opposite{-corner.x, -corner.y};
        const Arrow fixed = m_drag.aroundPivot ? ShareAt(m_start, PivotOf(m_start)) : opposite;
        const Arrow fixedAt = PointAt(m_start, fixed);

        const Arrow before = PointAt(m_start, corner) - fixedAt;
        const Arrow after =
            m_drag.even ? EvenlySized(fixedAt, before) : FreelySized(fixedAt, before);

        const Arrow wasLong = TurnedBy(before, -m_start.turn);
        const Arrow isLong = TurnedBy(after, -m_start.turn);
        float across = GrowthOf(isLong.x, wasLong.x, m_start.width);
        float up = GrowthOf(isLong.y, wasLong.y, m_start.height);

        if (m_drag.even)
            across = up = EvenGrowth(across, up, wasLong);

        SetSize(m_settings.scale * m_settings.width * across,
                m_settings.scale * m_settings.height * up, m_drag.even);
        PutBack(fixed, fixedAt);
    }

    void CropEdge()
    {
        const Arrow edge = ShareOf(m_drag.part);
        const Arrow opposite{-edge.x, -edge.y};
        const Arrow oppositeAt = PointAt(m_start, opposite);
        const Arrow outward = TurnedBy({edge.x * 2.0f, edge.y * 2.0f}, m_start.turn);
        const float pulled = Dot(m_moved, outward);

        if (std::abs(pulled) < kNothing)
            return; // along the edge

        const float outwardBy = SnapEdge(PointAt(m_start, edge), outward, pulled);
        TurnFitOff();

        const float acrossShare = (m_start.right - m_start.left) / m_start.width;
        const float upShare = (m_start.top - m_start.bottom) / m_start.height;
        const float shown =
            edge.x != 0.0f ? m_start.right - m_start.left : m_start.top - m_start.bottom;
        float& crop = CropOf(m_drag.part);
        const float room = crop + shown - std::min(kSmallestShare, shown);

        crop -= outwardBy * (edge.x != 0.0f ? acrossShare : upShare);
        crop = std::clamp(crop, 0.0f, room);
        PutBack(opposite, oppositeAt);
    }

    void TurnAroundPivot()
    {
        const Arrow pivot = PivotOf(m_start);
        const Arrow before = InWidths(m_drag.from, m_frameHeight) - pivot;
        const Arrow after = InWidths(m_drag.to, m_frameHeight) - pivot;
        const bool tooNear =
            std::hypot(before.x, before.y) < kNothing || std::hypot(after.x, after.y) < kNothing;

        if (tooNear)
            return;

        const float turned = std::atan2(after.y, after.x) - std::atan2(before.y, before.x);
        const float angle = m_settings.angle + turned * 180.0f / std::numbers::pi_v<float>;
        m_settings.angle = std::remainder(SnapAngle(angle), 360.0f);
    }

    void MovePivot()
    {
        const Arrow scale{m_settings.scale * m_settings.width,
                          m_settings.scale * m_settings.height};
        const Arrow start = PivotOf(m_start);
        const Arrow to = SnapOntoPicture(start + m_moved);
        const Arrow moved = TurnedBy(to - start, -m_start.turn);

        m_settings.pivotX = std::clamp(m_settings.pivotX + moved.x / scale.x, -0.5f, 0.5f);
        m_settings.pivotY =
            std::clamp(m_settings.pivotY + moved.y / scale.y / m_frameHeight, -0.5f, 0.5f);
        PutBack({}, MiddleOf(m_start));
    }

    /// The lines the drag ended on: not one it was kept from by the end of a slider.
    [[nodiscard]] auto LinesReached() const -> SnappedTo
    {
        const PicturePlacement now = PlacePicture(m_settings, m_frameHeight);
        const FrameBox box = BoxAround(now, m_frameHeight);
        const FramePoint part = OnFrame(PointAt(now, ShareOf(m_drag.part)), m_frameHeight);
        const auto touches = [](float line, std::initializer_list<float> places) {
            return std::ranges::any_of(places,
                                       [&](float place) { return std::abs(place - line) < 1e-3f; });
        };

        SnappedTo reached = m_snapped;

        if (reached.across &&
            !touches(*reached.across, {box.left, part.x, box.right, box.Middle().x}))
            reached.across.reset();
        if (reached.up && !touches(*reached.up, {box.bottom, part.y, box.top, box.Middle().y}))
            reached.up.reset();

        return reached;
    }

private:
    auto SnapAcross(std::initializer_list<float> places) -> float
    {
        const auto snap = FindSnap(places, m_lines.across, m_lines.reach.x);

        if (!snap)
            return 0.0f;

        m_snapped.across = snap->line;
        return snap->by;
    }

    auto SnapUp(std::initializer_list<float> places) -> float
    {
        const auto snap = FindSnap(places, m_lines.up, m_lines.reach.y);

        if (!snap)
            return 0.0f;

        m_snapped.up = snap->line;
        return snap->by;
    }

    /// From the fixed point to the corner, which goes where the pointer takes it.
    auto FreelySized(Arrow fixedAt, Arrow before) -> Arrow
    {
        FramePoint corner = OnFrame(fixedAt + before + m_moved, m_frameHeight);
        corner.x += SnapAcross({corner.x});
        corner.y += SnapUp({corner.y});
        return InWidths(corner, m_frameHeight) - fixedAt;
    }

    /// The same, along the line the corner is on, so the picture keeps its shape.
    auto EvenlySized(Arrow fixedAt, Arrow before) -> Arrow
    {
        const float length = Dot(before, before);

        if (length < kNothing * kNothing)
            return before;

        float growth = Dot(before + m_moved, before) / length;
        const Arrow corner = fixedAt + Arrow{before.x * growth, before.y * growth};
        const FramePoint cornerAt = OnFrame(corner, m_frameHeight);
        const auto across = FindSnap({cornerAt.x}, m_lines.across, m_lines.reach.x);
        const auto up = FindSnap({cornerAt.y}, m_lines.up, m_lines.reach.y);

        const bool canGoAcross = across && std::abs(before.x) > kNothing;
        const bool canGoUp = up && std::abs(before.y) > kNothing;
        const float byAcross = canGoAcross ? across->by / before.x : 0.0f;
        const float byUp = canGoUp ? up->by * m_frameHeight / before.y : 0.0f;
        const bool acrossIsNearer = !canGoUp || std::abs(byAcross) <= std::abs(byUp);

        // One line at most: the shape says where the other way ends up.
        if (canGoAcross && acrossIsNearer)
        {
            growth += byAcross;
            m_snapped.across = across->line;
        }
        else if (canGoUp)
        {
            growth += byUp;
            m_snapped.up = up->line;
        }

        return {before.x * growth, before.y * growth};
    }

    /// How many times its size a side `side` long becomes. Never turned inside out.
    static auto GrowthOf(float isLong, float wasLong, float side) -> float
    {
        if (std::abs(wasLong) < kNothing)
            return 1.0f;

        return std::max(isLong / wasLong, std::min(kSmallestSide / side, 1.0f));
    }

    /// One growth for both sides, so the smallest size a side can have doesn't change the shape. A
    /// side the corner isn't away from the fixed point along, as `wasLong` says, has no say in it.
    static auto EvenGrowth(float across, float up, Arrow wasLong) -> float
    {
        if (std::abs(wasLong.x) < kNothing)
            return up;
        if (std::abs(wasLong.y) < kNothing)
            return across;

        return std::max(across, up);
    }

    /// Makes the picture `across` and `up` times the frame: with Scale if it keeps its shape, else
    /// with Width and Height. One that's at its slider's end gets the rest from the others.
    void SetSize(float across, float up, bool keepsShape)
    {
        const float largest = std::max(across, up);
        const float scale = largest / std::max(m_settings.width, m_settings.height);

        if (keepsShape && scale <= kMostScale)
        {
            m_settings.scale = scale;
            return;
        }

        const float enough = std::max(m_settings.scale, largest / kMostScale);
        m_settings.scale = keepsShape ? kMostScale : std::min(enough, kMostScale);
        m_settings.width = std::min(across / m_settings.scale, kMostScale);
        m_settings.height = std::min(up / m_settings.scale, kMostScale);
    }

    /// Moves the picture so the point at `share` of it is at `at`.
    void PutBack(Arrow share, Arrow at)
    {
        const Arrow now = PointAt(PlacePicture(m_settings, m_frameHeight), share);
        const FramePoint back = OnFrame(at - now, m_frameHeight);
        m_settings.moveX += back.x;
        m_settings.moveY += back.y;
    }

    /// Fit sizes the picture from its crop, so an edge wouldn't follow the pointer: the same
    /// picture without it.
    void TurnFitOff()
    {
        if (m_settings.fit == PlaceFit::Off)
            return;

        const bool keepsShape = m_settings.fit != PlaceFit::Stretch;
        m_settings.fit = PlaceFit::Off;
        m_settings.cropLeft = m_start.left;
        m_settings.cropRight = 1.0f - m_start.right;
        m_settings.cropBottom = m_start.bottom;
        m_settings.cropTop = 1.0f - m_start.top;
        SetSize(m_start.width / (m_start.right - m_start.left),
                m_start.height / (m_start.top - m_start.bottom) / m_frameHeight, keepsShape);
    }

    auto CropOf(DragPart edge) -> float&
    {
        switch (edge)
        {
            case DragPart::Left:
                return m_settings.cropLeft;
            case DragPart::Right:
                return m_settings.cropRight;
            case DragPart::Bottom:
                return m_settings.cropBottom;
            default:
                return m_settings.cropTop;
        }
    }

    /// `outwardBy`, changed so the edge at `at` lands on a line. Only an edge along the frame's own
    /// can be on one.
    auto SnapEdge(Arrow at, Arrow outward, float outwardBy) -> float
    {
        const Arrow moved = at + Arrow{outward.x * outwardBy, outward.y * outwardBy};
        const FramePoint edge = OnFrame(moved, m_frameHeight);

        if (std::abs(outward.y) < kNothing)
            return outwardBy + SnapAcross({edge.x}) * outward.x;
        if (std::abs(outward.x) < kNothing)
            return outwardBy + SnapUp({edge.y}) * m_frameHeight * outward.y;

        return outwardBy;
    }

    [[nodiscard]] auto SnapAngle(float angle) const -> float
    {
        if (m_drag.even)
            return std::round(angle / kTurnStep) * kTurnStep;

        const float level = std::round(angle / 90.0f) * 90.0f;
        const bool snaps = m_lines.reach.x > 0.0f && std::abs(angle - level) < kLevelReach;
        return snaps ? level : angle;
    }

    /// `point`, on the picture's middle, side or corner if it's near one.
    [[nodiscard]] auto SnapOntoPicture(Arrow point) const -> Arrow
    {
        constexpr float places[] = {-0.5f, 0.0f, 0.5f};
        Arrow share = ShareAt(m_start, point);
        const auto across = FindSnap({share.x}, places, m_lines.reach.x / m_start.width);
        const auto up = FindSnap({share.y}, places, m_lines.reach.x / m_start.height);

        share.x += across ? across->by : 0.0f;
        share.y += up ? up->by : 0.0f;
        return PointAt(m_start, share);
    }

    PlacePictureParams& m_settings;
    const PictureDrag& m_drag;
    const SnapLines& m_lines;
    const float m_frameHeight;
    const PicturePlacement m_start;
    const Arrow m_moved;
    SnappedTo m_snapped;
};

/// The settings a drag can change, and their sliders' ends.
struct DraggedSetting {
    float PlacePictureParams::* value;
    float low;
    float high;
};

constexpr DraggedSetting kDraggedSettings[] = {
    {&PlacePictureParams::moveX, -1.0f, 1.0f},       {&PlacePictureParams::moveY, -1.0f, 1.0f},
    {&PlacePictureParams::scale, 0.0f, kMostScale},  {&PlacePictureParams::width, 0.0f, kMostScale},
    {&PlacePictureParams::height, 0.0f, kMostScale}, {&PlacePictureParams::angle, -180.0f, 180.0f},
    {&PlacePictureParams::pivotX, -0.5f, 0.5f},      {&PlacePictureParams::pivotY, -0.5f, 0.5f},
    {&PlacePictureParams::cropLeft, 0.0f, 1.0f},     {&PlacePictureParams::cropRight, 0.0f, 1.0f},
    {&PlacePictureParams::cropTop, 0.0f, 1.0f},      {&PlacePictureParams::cropBottom, 0.0f, 1.0f},
};

/// Keeps every setting in its slider's range, and one that only moved by the maths' own rounding
/// where it was.
void TidySettings(const PlacePictureParams& start, PlacePictureParams& settings)
{
    constexpr float kSteps = 1e5f;

    for (const auto& [value, low, high] : kDraggedSettings)
    {
        const bool unchanged = std::abs(settings.*value - start.*value) < 2e-6f;
        // + 0 makes a -0 a 0, which a slider would show as -0.000.
        const float rounded = std::round(settings.*value * kSteps) / kSteps + 0.0f;
        settings.*value = unchanged ? start.*value : std::clamp(rounded, low, high);
    }
}

void DragPartOfPicture(Dragging& dragging, DragPart part)
{
    switch (part)
    {
        case DragPart::Inside:
            return dragging.MovePicture();
        case DragPart::BottomLeft:
        case DragPart::BottomRight:
        case DragPart::TopRight:
        case DragPart::TopLeft:
            return dragging.SizeFromCorner();
        case DragPart::Left:
        case DragPart::Right:
        case DragPart::Bottom:
        case DragPart::Top:
            return dragging.CropEdge();
        case DragPart::Turn:
            return dragging.TurnAroundPivot();
        case DragPart::Pivot:
            return dragging.MovePivot();
    }
}

} // namespace

auto DragPicture(PlacePictureParams& settings,
                 const PictureDrag& drag,
                 const SnapLines& lines,
                 float frameHeight) -> SnappedTo
{
    const PlacePictureParams start = settings;
    const PicturePlacement placed = PlacePicture(start, frameHeight);
    const bool nothingShows = placed.width < kNothing || placed.height < kNothing;
    const bool isClick = drag.from == drag.to; // it doesn't snap either

    if (nothingShows || isClick)
        return {};

    Dragging dragging(settings, drag, lines, frameHeight);
    DragPartOfPicture(dragging, drag.part);
    TidySettings(start, settings);
    return dragging.LinesReached();
}

auto IsOnPicture(const PicturePlacement& placement, FramePoint point, float frameHeight) -> bool
{
    if (placement.width <= 0.0f || placement.height <= 0.0f)
        return false;

    const Arrow share = ShareAt(placement, InWidths(point, frameHeight));
    return std::abs(share.x) <= 0.5f && std::abs(share.y) <= 0.5f;
}

} // namespace gv::model
