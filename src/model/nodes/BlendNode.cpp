// The Blend node's modes, one line each (see BlendNode.hpp).

#include "model/nodes/BlendNode.hpp"

#include <iterator>

namespace gv::model {

namespace {

constexpr BlendModeDef kModes[] = {
    // by BlendMode
    {"crossfade", "Crossfade", nullptr},
    {"onTop", "On top", "b"},
    {"add", "Add", "a + b"},
    {"screen", "Screen", "a + b - a * b"},
    {"multiply", "Multiply", "a * b"},
    {"difference", "Difference", "abs(a - b)"},
    {"subtract", "Subtract", "a - b"},
    {"lighten", "Lighten", "max(a, b)"},
    {"darken", "Darken", "min(a, b)"},
    {"overlay", "Overlay", "mix(2.0 * a * b, 1.0 - 2.0 * (1.0 - a) * (1.0 - b), step(0.5, a))"},
};

constexpr size_t kModeCount = std::size(kModes);
static_assert(kModeCount == static_cast<size_t>(BlendMode::Overlay) + 1);

} // namespace

auto BlendModes() -> std::span<const BlendModeDef>
{
    return kModes;
}

} // namespace gv::model
