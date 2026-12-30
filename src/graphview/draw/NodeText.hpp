#pragma once

// What's written on nodes: titles, rows and values on their faces, and names on tags beside turned
// ones.

#include "graphview/draw/Drawing.hpp"
#include "graphview/draw/Lettering.hpp"

namespace gv::graphview {

/// Writes it over the shapes, hidden by any in front of it.
void DrawNodeText(Lettering& lettering, const Drawing& drawing);

} // namespace gv::graphview
