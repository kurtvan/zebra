#pragma once

// Colours more than one of GraphEditor's files use (GraphEditor.hpp says which file does what).
// Only those files include this.

#include <imgui.h>

namespace gv::app {

/// The editor's own link and drag lines are this colour: GraphEditor draws the wires itself.
inline const ImVec4 kInvisible{};

/// `color` with its alpha multiplied by `alpha`.
inline auto FadeColor(ImVec4 color, float alpha) -> ImVec4
{
    color.w *= alpha;
    return color;
}

} // namespace gv::app
