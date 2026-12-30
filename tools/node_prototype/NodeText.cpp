// Words on faces and sides. See NodeText.hpp.

#include "NodeText.hpp"

#include "Trail.hpp"

#include <array>
#include <cstdio>
#include <string>

namespace gv::prototype {

namespace {

constexpr float kTitleSize = 20.0f;
constexpr float kRowSize = 14.0f;
constexpr float kSideSize = 12.5f;    // turned by hand, when a side is only a strip
constexpr float kSideMargin = 20.0f;  // clear of the pins
constexpr float kSmallestText = 3.5f; // pixels: any smaller is only a smudge

auto ValueText(const Setting& setting) -> std::string
{
    std::array<char, 24> text{};
    std::snprintf(text.data(), text.size(), "%.*f", setting.decimals,
                  static_cast<double>(setting.now));
    return text.data();
}

/// The plane of a node's left side (or right), its text reading from the front backwards or the
/// other way.
auto SidePlane(float side, float halfWidth) -> Mat4
{
    Mat4 plane;
    plane.at = {0, 0, -side, 0, 0, 1, 0, 0, side, 0, 0, 0, side * (halfWidth + kAboveFace),
                0, 0, 1};
    return plane;
}

auto OwnOutputName(const Node& node) -> std::string
{
    return node.IsGroup() ? "Picture" : "Out";
}

void WriteFace(Lettering& lettering,
               const Drawing& drawing,
               const Node& node,
               const PlacedNode& placed,
               bool isPicked)
{
    const Vec3 ink = isPicked ? kPaper : kInk;
    const float strength = FaceStrength(placed);
    Vec3 title = TitleAt(node);
    title.z += kAboveFace;
    lettering.Write(node.title, title, placed.body,
                    {.size = kTitleSize, .colour = ink, .strength = strength, .weight = 0.055f});

    if (PixelsPerUnit(drawing, placed.body) * kRowSize < kSmallestText)
        return;

    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        const float line = RowTop(node, row) - 17.0f;
        const TextStyle style{.size = kRowSize, .colour = ink, .strength = strength};
        lettering.Write(shown.name, {title.x, line, title.z}, placed.body, style);
        if (shown.setting < 0)
            continue;

        const std::string value =
            ValueText(drawing.graph.settings[static_cast<std::size_t>(shown.setting)]);
        const float right = GrooveOf(node, row).right + 6.0f;
        const float left = right - WidthOf(value, kRowSize);
        lettering.Write(value, {left, line, title.z}, placed.body, style);
    }
}

/// A whole side, seen straight on: the node's name, and each pin's name beside it.
void WriteShownSide(Lettering& lettering, const Node& node, const PlacedNode& placed, bool isPicked)
{
    const bool isInputs = node.side == Side::Inputs;
    const float edge = node.half.z - kSideMargin;
    const Mat4 plane = placed.body * SidePlane(isInputs ? -1.0f : 1.0f, node.half.x);
    const Vec3 ink = isPicked ? kPaper : kInk;
    lettering.Write(node.title, {-edge, TitleAt(node).y, 0.0f}, plane,
                    {.size = kTitleSize, .colour = ink, .weight = 0.055f});

    const auto write = [&](const std::string& name, float height) {
        const float left = isInputs ? -edge : edge - WidthOf(name, kRowSize);
        lettering.Write(name, {left, height - 4.5f, 0.0f}, plane,
                        {.size = kRowSize, .colour = ink});
    };
    if (node.output && !isInputs)
        write(OwnOutputName(node), OutputPin(node, -1).y);
    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        if (isInputs ? shown.input.has_value() : shown.output.has_value())
            write(shown.name, isInputs ? InputPin(node, row).y : OutputPin(node, row).y);
    }
}

/// Only the node's name.
void WriteBack(Lettering& lettering, const Node& node, const PlacedNode& placed, bool isPicked)
{
    const Mat4 plane = placed.body * Turned(3.14159265f);
    const Vec3 title = TitleAt(node);
    lettering.Write(node.title, {title.x, title.y, title.z + kAboveFace}, plane,
                    {.size = kTitleSize, .colour = isPicked ? kPaper : kInk, .weight = 0.055f});
}

/// One pin's name on the side it's on, above it. In big pixels it's on a strip of paper, clear of
/// the shade.
void WriteSide(Lettering& lettering,
               const Style& style,
               const std::string& name,
               const Mat4& plane,
               float height,
               float strength)
{
    if (strength <= 0.01f)
        return;

    const float half = WidthOf(name, kSideSize) * 0.5f;
    const float line = height + 12.5f;
    if (style.isPixelled)
        lettering.Fill(-half - 3.0f, line - 4.0f, half + 3.0f, line + 10.0f, plane, kPaper,
                       strength);
    lettering.Write(name, {-half, line, 0.0f}, plane,
                    {.size = kSideSize, .strength = strength, .weight = 0.03f});
}

/// The names of the inputs on the left side and the outputs on the right, seen once it's turned.
void WriteSides(Lettering& lettering,
                const Style& style,
                const Node& node,
                const PlacedNode& placed)
{
    const float leftShows = SmoothStep(0.25f, 0.6f, node.turn);
    const float rightShows = SmoothStep(0.25f, 0.6f, -node.turn);
    const Mat4 left = placed.body * SidePlane(-1.0f, node.half.x);
    const Mat4 right = placed.body * SidePlane(1.0f, node.half.x);

    if (node.output)
        WriteSide(lettering, style, OwnOutputName(node), right, OutputPin(node, -1).y, rightShows);
    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        if (shown.input)
            WriteSide(lettering, style, shown.name, left, InputPin(node, row).y, leftShows);
        if (shown.output)
            WriteSide(lettering, style, shown.name, right, OutputPin(node, row).y, rightShows);
    }
}

} // namespace

void DrawNodeText(Lettering& lettering, const Drawing& drawing)
{
    for (const PlacedLevel& level : drawing.placed)
    {
        const Level& shown = LevelOf(drawing, level);
        for (const PlacedNode& placed : level.nodes)
        {
            const Node& node = shown.nodes[static_cast<std::size_t>(placed.node)];
            const float pixels = PixelsPerUnit(drawing, placed.body);
            if (!IsInSight(drawing, node, placed.body) || pixels * kTitleSize < kSmallestText)
                continue;

            const bool isPicked = drawing.picked == Picked{level.level, placed.node};
            if (node.side == Side::Back)
                WriteBack(lettering, node, placed, isPicked);
            else if (node.side != Side::Front)
                WriteShownSide(lettering, node, placed, isPicked);
            else
            {
                WriteFace(lettering, drawing, node, placed, isPicked);
                WriteSides(lettering, drawing.style, node, placed);
            }
        }
    }

    // Lifted off the face by enough to clear the steps that big pixels leave in it when it's
    // turned.
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(drawing.style.isPixelled ? -12.0f : 0.0f, 0.0f);
    lettering.Draw(drawing.view.Lens() * drawing.view.Eye());
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

} // namespace gv::prototype
