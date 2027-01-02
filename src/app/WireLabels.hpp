#pragma once

// The labels on selected wires in the 3D graph: what each says, how big it is, and where it goes.
// Graph3DWireLabels draws them. Pure.

#include "graphview/Face.hpp"
#include "graphview/Hands.hpp"

#include <optional>
#include <string>
#include <vector>

namespace gv::app {

/// "Number", "from LFO: Value", "to Blur: Radius": the kind it carries, and the blocks' own names
/// for its ends.
auto DescribeWire(const graphview::Level& level, const graphview::Wire& wire)
    -> std::vector<std::string>;

// A label's measures, in points.
inline constexpr float kLabelLetter = 7.f; //!< Every letter is this wide, at kPixelLetters.
inline constexpr float kLabelLine = 15.f;
inline constexpr float kLabelPadding = 6.f;

struct LabelSize {
    float wide{0.f}, tall{0.f};
};

/// For these lines of words.
auto SizeOf(const std::vector<std::string>& lines) -> LabelSize;

/// One to place: its wire's pieces, in points from the pane's bottom left, and its size.
struct LabelToPlace {
    std::vector<graphview::Piece> way{};
    LabelSize size{};
};

struct LabelSurroundings {
    std::vector<graphview::Rect> nodes{}; //!< With their name tags.
    std::vector<graphview::Rect> signs{}; //!< The trail, and the button that turns every node.
    float paneWidth{0.f}, paneHeight{0.f};
};

/// A place for each of `labels`, or nullopt: that one isn't shown. Each is beside its wire, as near
/// the middle of what's seen of that as there's room, and all in the pane. They're all shown only
/// if none covers a node or another label. Or else there's one, for the last whose wire can be
/// seen, where it covers least.
auto PlaceLabels(const std::vector<LabelToPlace>& labels, const LabelSurroundings& among)
    -> std::vector<std::optional<graphview::Rect>>;

} // namespace gv::app
