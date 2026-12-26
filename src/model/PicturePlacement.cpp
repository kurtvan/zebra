// The maths of PicturePlacement.hpp, one step at a time in the order the settings apply.

#include "model/PicturePlacement.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gv::model {

namespace {

/// Shrinks the side of the shown part from `low` to `high` to `length`, keeping its middle.
void ShortenTo(float length, float& low, float& high)
{
    const float middle = (low + high) / 2.0f;
    low = middle - length / 2.0f;
    high = middle + length / 2.0f;
}

/// The part left after the crop. Cropped past the opposite side, nothing is.
void Crop(PicturePlacement& placement, const PlacePictureParams& settings)
{
    placement.left = settings.cropLeft;
    placement.right = std::max(settings.cropLeft, 1.0f - settings.cropRight);
    placement.bottom = settings.cropBottom;
    placement.top = std::max(settings.cropBottom, 1.0f - settings.cropTop);
}

/// Sizes what's left of the picture to the frame, in the frame's middle, or leaves it where it is.
void Fit(PicturePlacement& placement, PlaceFit fit, float frameHeight)
{
    const float shownWidth = placement.right - placement.left;
    const float shownHeight = placement.top - placement.bottom;
    const bool nothingShows = shownWidth <= 0.0f || shownHeight <= 0.0f;

    if (nothingShows)
    {
        placement.width = placement.height = 0.0f;
        return;
    }

    placement.width = 1.0f;
    placement.height = frameHeight;

    switch (fit)
    {
        case PlaceFit::Off:
            placement.width = shownWidth;
            placement.height = shownHeight * frameHeight;
            placement.middleX = (placement.left + placement.right) / 2.0f - 0.5f;
            placement.middleY = ((placement.bottom + placement.top) / 2.0f - 0.5f) * frameHeight;
            break;
        case PlaceFit::Fill:
            // The picture has the frame's shape, so equal shares of its sides do too.
            ShortenTo(std::min(shownWidth, shownHeight), placement.left, placement.right);
            ShortenTo(std::min(shownWidth, shownHeight), placement.bottom, placement.top);
            break;
        case PlaceFit::Fit:
            placement.width *= shownWidth / std::max(shownWidth, shownHeight);
            placement.height *= shownHeight / std::max(shownWidth, shownHeight);
            break;
        case PlaceFit::Stretch:
            break;
    }
}

/// How far a side `length` long moves for `align` to put it against the frame's side
/// `frameLength` long; `middle` is where its middle is now.
auto AlignmentShift(PlaceAlign align, float middle, float length, float frameLength) -> float
{
    const float room = (frameLength - length) / 2.0f;

    switch (align)
    {
        case PlaceAlign::Low:
            return -room - middle;
        case PlaceAlign::Middle:
            return -middle;
        case PlaceAlign::High:
            return room - middle;
        case PlaceAlign::Free:
            break;
    }

    return 0.0f;
}

} // namespace

auto PlacePicture(const PlacePictureParams& settings, float frameHeight) -> PicturePlacement
{
    PicturePlacement placement;
    Crop(placement, settings);
    Fit(placement, settings.fit, frameHeight);

    const float scaleX = settings.scale * settings.width;
    const float scaleY = settings.scale * settings.height;
    const float pivotX = settings.pivotX;
    const float pivotY = settings.pivotY * frameHeight;

    placement.width *= scaleX;
    placement.height *= scaleY;

    // The middle from the pivot, which the scale and the turn leave where it is.
    const float armX = (placement.middleX - pivotX) * scaleX;
    const float armY = (placement.middleY - pivotY) * scaleY;

    // Aligned as it is before the turn, so a spinning picture doesn't bob against the edge.
    const float alignX = AlignmentShift(settings.alignX, pivotX + armX, placement.width, 1.0f);
    const float alignY =
        AlignmentShift(settings.alignY, pivotY + armY, placement.height, frameHeight);

    placement.turn = settings.angle * std::numbers::pi_v<float> / 180.0f;
    const float cosine = std::cos(placement.turn);
    const float sine = std::sin(placement.turn);

    placement.pivotX = pivotX + alignX + settings.moveX;
    placement.pivotY = pivotY + alignY + settings.moveY * frameHeight;
    placement.middleX = placement.pivotX + armX * cosine - armY * sine;
    placement.middleY = placement.pivotY + armX * sine + armY * cosine;
    return placement;
}

auto CornersOf(const PicturePlacement& placement, float frameHeight) -> std::array<FramePoint, 4>
{
    constexpr std::array<FramePoint, 4> kCorners{
        {{-0.5f, -0.5f}, {0.5f, -0.5f}, {0.5f, 0.5f}, {-0.5f, 0.5f}}};
    const float cosine = std::cos(placement.turn);
    const float sine = std::sin(placement.turn);
    std::array<FramePoint, 4> corners;

    for (size_t i = 0; i < corners.size(); ++i)
    {
        const float x = kCorners[i].x * placement.width;
        const float y = kCorners[i].y * placement.height;
        corners[i] = {placement.middleX + x * cosine - y * sine,
                      (placement.middleY + x * sine + y * cosine) / frameHeight};
    }

    return corners;
}

} // namespace gv::model
