#pragma once

// What's written on nodes: titles, rows and values on their faces, and names on tags beside turned
// ones.

#include "Drawing.hpp"
#include "Lettering.hpp"

namespace gv::prototype {

/// Writes it over the shapes, hidden by any in front of it.
void DrawNodeText(Lettering& lettering, const Drawing& drawing);

} // namespace gv::prototype
