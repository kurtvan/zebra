// Where a Place picture node puts its picture: its settings turned into a rectangle on the frame, and
// that rectangle's corners. Pure maths, for whoever draws it (engine/PicturePlacer) or shows it.
#pragma once

#include "model/Graph.hpp"

#include <array>

namespace gv::model {

/// A place on the frame, as fractions of it from its middle: x to the right, y up, the edges at 0.5
/// and -0.5.
struct FramePoint {
    float x{0.0f};
    float y{0.0f};

    auto operator==(const FramePoint&) const -> bool = default;
};

/// The part of the picture that shows, and the rectangle it's drawn as. Lengths on the frame are in
/// frame widths both ways, so a turned picture keeps its shape on a frame of any shape.
struct PicturePlacement {
    // The part that shows, 0..1 from the picture's bottom left.
    float left{0.0f};
    float bottom{0.0f};
    float right{1.0f};
    float top{1.0f};

    float width{1.0f}; //!< The rectangle, before it's turned; 0 when nothing shows.
    float height{1.0f};
    float middleX{0.0f}; //!< Its middle, from the frame's: right and up.
    float middleY{0.0f};
    float turn{0.0f};   //!< Radians, anticlockwise, about its own middle.
    float pivotX{0.0f}; //!< Where its pivot ended up, from the frame's middle: right and up.
    float pivotY{0.0f};

    auto operator==(const PicturePlacement&) const -> bool = default;
};

/// Where `settings` put a picture as big as the frame, on a frame `frameHeight` widths high
/// (9/16 for a 16:9 one). In order: crop, fit, scale, align, turn, move.
auto PlacePicture(const PlacePictureParams& settings, float frameHeight) -> PicturePlacement;

/// The corners of `placement`'s rectangle, turned: the picture's bottom left, bottom right, top
/// right, top left.
auto CornersOf(const PicturePlacement& placement, float frameHeight) -> std::array<FramePoint, 4>;

} // namespace gv::model
