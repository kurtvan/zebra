// Which pictures of a scene are placed on its output, what's in front of what, and which one a
// click picks. Pure, for the editor view (app/PictureEditor).
#pragma once

#include "model/PicturePlacement.hpp"

#include <functional>
#include <span>
#include <string>
#include <vector>

namespace gv::model {

/// Whether a switcher shows its input now.
using ShowsInput = std::function<bool(const Node& switcher, int input)>;

/// The nodes that can be dragged (NodeDef::onFrame) and whose frame is the output's, from the back
/// to the front: only Blends, effects and switchers are between them and the Viewport. A picture
/// that goes into a preset, a shape or another placed picture isn't here: it ends up somewhere
/// else.
auto PicturesOnOutput(const Graph& graph, const ShowsInput& showsInput) -> std::vector<std::string>;

/// A node's picture and where it is.
struct PictureOnFrame {
    std::string node;
    PicturePlacement placement;
};

/// The node a click at `point` selects: the one in front there, or if that's `selected` already,
/// the next one behind it, and after the last the front one again. Empty: none is there.
auto PickPicture(std::span<const PictureOnFrame> backToFront,
                 FramePoint point,
                 float frameHeight,
                 const std::string& selected) -> std::string;

} // namespace gv::model
