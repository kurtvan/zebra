// PicturePlacement backwards: what dragging a picture on the frame does to its settings, so a drag
// and the sliders always say the same. Pure maths, for the editor view (app/PictureEditor); a node
// says in its definition that it can be dragged (NodeDef::onFrame).
#pragma once

#include "model/PicturePlacement.hpp"
#include "model/PictureSnap.hpp"

namespace gv::model {

/// What of a picture is dragged. Sides and corners are the picture's own, before it's turned.
enum class DragPart
{
    Inside,     //!< Moves it.
    BottomLeft, //!< Corners, in CornersOf's order: they size it.
    BottomRight,
    TopRight,
    TopLeft,
    Left, //!< Edges: they crop it.
    Right,
    Bottom,
    Top,
    Turn,  //!< Turns it around its pivot.
    Pivot, //!< Moves the pivot and leaves the picture where it is.
};

/// A drag so far: always from where it started, so nothing adds up on the way.
struct PictureDrag {
    DragPart part{DragPart::Inside};
    FramePoint from; //!< Where the pointer went down.
    FramePoint to;   //!< Where it is now.
    /// A corner keeps the picture's shape, a move goes straight across or up, a turn goes in steps.
    bool even{false};
    bool aroundPivot{false}; //!< A corner sizes it around its pivot, not from the opposite corner.
};

/// Changes `settings`, as they were when `drag` started, to what it makes of them, inside their
/// sliders' ranges. Only what the drag changes changes. Cropping a picture that has a Fit turns the
/// Fit off, with the size it had, so the edge follows the pointer. Returns the lines it's on now,
/// of `lines`.
auto DragPicture(PlacePictureParams& settings,
                 const PictureDrag& drag,
                 const SnapLines& lines,
                 float frameHeight) -> SnappedTo;

/// Whether `point` is on `placement`'s rectangle.
auto IsOnPicture(const PicturePlacement& placement, FramePoint point, float frameHeight) -> bool;

} // namespace gv::model
