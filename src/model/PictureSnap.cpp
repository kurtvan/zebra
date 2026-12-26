// The lines and the nearest one of PictureSnap.hpp.

#include "model/PictureSnap.hpp"

#include <algorithm>
#include <cmath>

namespace gv::model {

auto BoxAround(const PicturePlacement& placement, float frameHeight) -> FrameBox
{
    const auto corners = CornersOf(placement, frameHeight);
    const auto [left, right] = std::ranges::minmax(corners, {}, &FramePoint::x);
    const auto [bottom, top] = std::ranges::minmax(corners, {}, &FramePoint::y);
    return {left.x, bottom.y, right.x, top.y};
}

auto LinesToSnapTo(std::span<const PicturePlacement> others, float frameHeight, FramePoint reach)
    -> SnapLines
{
    SnapLines lines{{-0.5f, 0.0f, 0.5f}, {-0.5f, 0.0f, 0.5f}, reach};

    for (const PicturePlacement& other : others)
    {
        const FrameBox box = BoxAround(other, frameHeight);
        lines.across.insert(lines.across.end(), {box.left, box.Middle().x, box.right});
        lines.up.insert(lines.up.end(), {box.bottom, box.Middle().y, box.top});
    }

    return lines;
}

auto FindSnap(std::initializer_list<float> places, std::span<const float> lines, float reach)
    -> std::optional<Snap>
{
    std::optional<Snap> nearest;

    for (const float place : places)
    {
        for (const float line : lines)
        {
            const float by = line - place;
            const bool isNearest = !nearest || std::abs(by) < std::abs(nearest->by);

            if (std::abs(by) < reach && isNearest)
                nearest = Snap{by, line};
        }
    }

    return nearest;
}

} // namespace gv::model
