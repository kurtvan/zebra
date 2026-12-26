// The lines a dragged picture jumps to when it comes near: the frame's, and those of the other
// pictures. Pure maths, for PictureDrag.
#pragma once

#include "model/PicturePlacement.hpp"

#include <initializer_list>
#include <optional>
#include <span>
#include <vector>

namespace gv::model {

/// The lines a drag jumps to.
struct SnapLines {
    std::vector<float> across; //!< Upright lines, by FramePoint::x.
    std::vector<float> up;     //!< Level lines, by FramePoint::y.
    FramePoint reach;          //!< How near is near. 0: nothing snaps.
};

/// The lines a drag has jumped to, to show.
struct SnappedTo {
    std::optional<float> across;
    std::optional<float> up;

    auto operator==(const SnappedTo&) const -> bool = default;
};

/// The box round a turned picture, as fractions of the frame from its middle.
struct FrameBox {
    float left{0.0f};
    float bottom{0.0f};
    float right{0.0f};
    float top{0.0f};

    [[nodiscard]] auto Middle() const -> FramePoint
    {
        return {(left + right) / 2.0f, (bottom + top) / 2.0f};
    }
};

auto BoxAround(const PicturePlacement& placement, float frameHeight) -> FrameBox;

/// The frame's edges and middle, and those of the box round each of `others`.
auto LinesToSnapTo(std::span<const PicturePlacement> others, float frameHeight, FramePoint reach)
    -> SnapLines;

/// How far to move for the nearest of some places to land on a line.
struct Snap {
    float by{0.0f};
    float line{0.0f};
};

/// The smallest move that puts one of `places` on one of `lines`, if it's under `reach`.
auto FindSnap(std::initializer_list<float> places, std::span<const float> lines, float reach)
    -> std::optional<Snap>;

} // namespace gv::model
