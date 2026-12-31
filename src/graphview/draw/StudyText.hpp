#pragma once

// Draws what lies on a node in the look study (StudyLook.hpp): its title, sliders and values
// straight on its picture, each with an edge of ink, and a pin's shape by what it carries.

#include "graphview/draw/Drawing.hpp"
#include "graphview/draw/Lettering.hpp"

namespace gv::graphview {

/// Words with an edge round them, so they can be read on anything.
void WriteOutlined(Lettering& lettering,
                   std::string_view text,
                   Vec3 at,
                   const Mat4& on,
                   float size,
                   bool isInk = false);

/// All that's on a node's front, and hangs under it.
void WriteStudyFace(Lettering& lettering,
                    const Drawing& drawing,
                    const Node& node,
                    const PlacedNode& placed);

/// A level's pins, facing the viewer however their nodes are turned.
void DrawStudyPins(Lettering& lettering, const Drawing& drawing, const PlacedLevel& level);

} // namespace gv::graphview
