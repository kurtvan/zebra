#pragma once

// The blocks that pins are made of. Solids.hpp says what a block is.

#include "graphview/Face.hpp"
#include "graphview/draw/Solids.hpp"

#include <optional>
#include <vector>

namespace gv::graphview {

/// What blocks' sizes go by, so they're whole pixels.
struct PixelSizes {
    float perUnit{1.0f};
    float line{1.0f}; //!< The width of outlines.
};

/// What a pin is drawn from.
struct PinLook {
    Vec3 at{};
    Carries carries{Carries::Picture}; //!< What gives it its shape.
    std::optional<Vec3> colour{}; //!< None: it's empty.
    float grown{1.0f};            //!< Above 1: it stands out, to drop a wire on.
    /// Radians: turns it back when its node is turned so far that a side shows most, so its shape
    /// faces the viewer.
    float turnedBack{0.0f};
};

/// Adds the strips one pin is made of to `blocks`. They're one thing: any outline goes round all.
void AddPin(std::vector<Solid>& blocks,
            const Mat4& body,
            const PinLook& look,
            const PixelSizes& pixels);

} // namespace gv::graphview
