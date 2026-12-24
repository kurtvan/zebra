// The Blend node's modes, one line each: the one list its dropdown, its show files and the shader
// that draws it (engine/PictureBlender) all read.
#pragma once

#include "model/Graph.hpp"

#include <span>

namespace gv::model {

/// One way to combine the pictures A and B.
struct BlendModeDef {
    const char* jsonName{""}; //!< "onTop": in show files.
    const char* label{""};    //!< "On top": in the dropdown.
    /// GLSL: the colour B makes over A, from `a` and `b` (vec3, 0..1; the result is clamped). Null
    /// for Crossfade, which has no "over": it fades one whole picture into the other.
    const char* colour{nullptr};
};

/// Every mode, by BlendMode.
auto BlendModes() -> std::span<const BlendModeDef>;

} // namespace gv::model
