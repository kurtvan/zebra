#pragma once

// The blocks that sliders and pins are made of, round or square. Solids.hpp says what a block is.

#include "Face.hpp"
#include "Solids.hpp"

#include <optional>
#include <vector>

namespace gv::prototype {

/// A stretch of a groove, from left to right.
struct Stretch {
    float from{0.0f}, to{0.0f};
};

/// What a slider is drawn from. Places are across the node's face.
struct SliderLook {
    Rect groove{};
    float above{0.0f}; //!< The face's own height.
    float knob{0.0f};
    float fillsFrom{0.0f};          //!< The groove is filled from here to the knob.
    std::optional<Stretch> reach{}; //!< How far its wire can move it.
    std::optional<float> now{};     //!< Where its wire has it: a small open mark on the groove.
    float tall{1.0f};               //!< Of its knob, in shares of a usual one.
    Vec3 empty{}, between{}, full{};
};

/// What square blocks' sizes go by, so they're whole pixels.
struct PixelSizes {
    float perUnit{1.0f};
    float line{1.0f};     //!< The width of outlines.
    bool areSquare{true}; //!< Off: round blocks, that don't need them.
    bool areBig{false};   //!< Big pixels draw blocks' outlines themselves.
};

auto SliderBlocks(const Mat4& body, const SliderLook& look, const PixelSizes& pixels)
    -> std::vector<Solid>;

/// What a pin is drawn from.
struct PinLook {
    Vec3 at{};
    std::optional<Vec3> colour{}; //!< None: it's empty.
    float grown{1.0f};            //!< Above 1: it stands out, to drop a wire on.
};

auto PinBlocks(const Mat4& body, const PinLook& look, const PixelSizes& pixels)
    -> std::vector<Solid>;

} // namespace gv::prototype
