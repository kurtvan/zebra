#pragma once

// What's behind the 3D graph: plain white, or a picture (in Zebra, the live one) lying on some
// ground. The app says which; draw/GraphPainter.hpp draws it. Pure.

#include "graphview/Face.hpp"
#include "graphview/ScreenPictures.hpp"

namespace gv::graphview {

struct Backdrop {
    unsigned int picture{0}; //!< An OpenGL texture, the bottom row first. 0: only the ground.
    Rect place{0.0f, 0.0f, 1.0f, 1.0f}; //!< The picture's, in shares of the window, upwards.
    Shade ground{1.0f, 1.0f, 1.0f, 1.0f};
    Shade over{0.0f, 0.0f, 0.0f, 0.0f}; //!< Laid over all of it, to dim it.

    /// If not, ink alone may not show on it.
    auto IsPlainWhite() const -> bool
    {
        return picture == 0 && ground == Shade{1.0f, 1.0f, 1.0f, 1.0f} && over[3] == 0.0f;
    }
};

} // namespace gv::graphview
