#pragma once

// The blocks that sliders and pins are made of. Solids.hpp says what a block is.

#include "graphview/Face.hpp"
#include "graphview/draw/Solids.hpp"

#include <array>
#include <cstddef>
#include <optional>

namespace gv::graphview {

/// The few blocks one slider or pin is made of. They're made for each one in every frame, so
/// nothing's allocated.
class Parts
{
public:
    static constexpr std::size_t kMost = 6;

    /// Any past `kMost` are left out.
    void Add(const Solid& part)
    {
        if (m_count < kMost)
            m_parts[m_count++] = part;
    }
    auto begin() const -> const Solid*
    {
        return m_parts.data();
    }
    auto end() const -> const Solid*
    {
        return m_parts.data() + m_count;
    }

private:
    std::array<Solid, kMost> m_parts{};
    std::size_t m_count{0};
};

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

/// What blocks' sizes go by, so they're whole pixels.
struct PixelSizes {
    float perUnit{1.0f};
    float line{1.0f}; //!< The width of outlines.
};

auto SliderBlocks(const Mat4& body, const SliderLook& look, const PixelSizes& pixels) -> Parts;

/// What a checkbox is drawn from.
struct TickLook {
    Rect box{};        //!< On the node's face.
    float above{0.0f}; //!< The face's own height.
    bool isOn{false};
    Vec3 empty{}, full{};
};

auto TickBlocks(const Mat4& body, const TickLook& look, const PixelSizes& pixels) -> Parts;

/// What a pin is drawn from.
struct PinLook {
    Vec3 at{};
    std::optional<Vec3> colour{}; //!< None: it's empty.
    float grown{1.0f};            //!< Above 1: it stands out, to drop a wire on.
};

auto PinBlocks(const Mat4& body, const PinLook& look, const PixelSizes& pixels) -> Parts;

} // namespace gv::graphview
