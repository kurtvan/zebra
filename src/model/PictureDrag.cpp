// The maths of PictureDrag.hpp. Each part changes its settings first, then the picture is moved so
// the point that should stay put (the opposite corner, say) is where it was. That works for any
// fit, turn and pivot.

#include "model/PictureDrag.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace gv::model {

namespace {

constexpr float kMostScale = 4.0f; //!< The Scale, Width and Height sliders' top.
constexpr float kSmallestSide =
    0.01f; //!< A corner stops here, in frame widths: it can be grabbed again.
constexpr float kSmallestShare = 0.01f; //!< An edge leaves this much of the picture.
constexpr float kTurnStep = 15.0f;      //!< Degrees, for an even turn.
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
    Dragging(PlacePictureParams& settings, const PictureDrag& drag, float frameHeight)
        : m_settings(settings)
        , m_drag(drag)
        , m_frameHeight(frameHeight)
        , m_start(PlacePicture(settings, frameHeight))
        , m_moved(InWidths(drag.to, frameHeight) - InWidths(drag.from, frameHeight))
    {
    }

    void MovePicture()
    {
        const FramePoint moved = OnFrame(m_moved, m_frameHeight);
        const bool mostlyAcross = std::abs(m_moved.x) >= std::abs(m_moved.y);
        const bool goesAcross = !m_drag.even || mostlyAcross;
        const bool goesUp = !m_drag.even || !mostlyAcross;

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
        const Arrow after = m_drag.even ? EvenlySized(before) : before + m_moved;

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
        const float outwardBy = Dot(m_moved, outward);

        if (std::abs(outwardBy) < kNothing)
            return; // a click, or a drag along the edge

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
        m_settings.angle = std::remainder(EvenAngle(angle), 360.0f);
    }

    void MovePivot()
    {
        const Arrow scale{m_settings.scale * m_settings.width,
                          m_settings.scale * m_settings.height};
        const Arrow moved = TurnedBy(m_moved, -m_start.turn);

        m_settings.pivotX = std::clamp(m_settings.pivotX + moved.x / scale.x, -0.5f, 0.5f);
        m_settings.pivotY =
            std::clamp(m_settings.pivotY + moved.y / scale.y / m_frameHeight, -0.5f, 0.5f);
        PutBack({}, MiddleOf(m_start));
    }

private:
    /// From the fixed point to the corner, along the line it's on, so the picture keeps its shape.
    [[nodiscard]] auto EvenlySized(Arrow before) const -> Arrow
    {
        const float length = Dot(before, before);

        if (length < kNothing * kNothing)
            return before;

        const float growth = Dot(before + m_moved, before) / length;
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

    [[nodiscard]] auto EvenAngle(float angle) const -> float
    {
        return m_drag.even ? std::round(angle / kTurnStep) * kTurnStep : angle;
    }

    PlacePictureParams& m_settings;
    const PictureDrag& m_drag;
    const float m_frameHeight;
    const PicturePlacement m_start;
    const Arrow m_moved;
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

void DragPicture(PlacePictureParams& settings, const PictureDrag& drag, float frameHeight)
{
    const PlacePictureParams start = settings;
    const PicturePlacement placed = PlacePicture(start, frameHeight);
    const bool nothingShows = placed.width < kNothing || placed.height < kNothing;

    if (nothingShows)
        return;

    Dragging dragging(settings, drag, frameHeight);
    DragPartOfPicture(dragging, drag.part);
    TidySettings(start, settings);
}

auto IsOnPicture(const PicturePlacement& placement, FramePoint point, float frameHeight) -> bool
{
    if (placement.width <= 0.0f || placement.height <= 0.0f)
        return false;

    const Arrow share = ShareAt(placement, InWidths(point, frameHeight));
    return std::abs(share.x) <= 0.5f && std::abs(share.y) <= 0.5f;
}

} // namespace gv::model
