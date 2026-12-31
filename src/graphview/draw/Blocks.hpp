#pragma once

// The blocks that pins are made of. Solids.hpp says what a block is.

#include "graphview/Face.hpp"
#include "graphview/draw/Solids.hpp"

#include <array>
#include <cstddef>
#include <optional>

namespace gv::graphview {

/// The few blocks one pin is made of. They're made for each one in every frame, so nothing's
/// allocated.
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

/// What blocks' sizes go by, so they're whole pixels.
struct PixelSizes {
    float perUnit{1.0f};
    float line{1.0f}; //!< The width of outlines.
};

/// What a pin is drawn from.
struct PinLook {
    Vec3 at{};
    std::optional<Vec3> colour{}; //!< None: it's empty.
    float grown{1.0f};            //!< Above 1: it stands out, to drop a wire on.
};

auto PinBlocks(const Mat4& body, const PinLook& look, const PixelSizes& pixels) -> Parts;

} // namespace gv::graphview
