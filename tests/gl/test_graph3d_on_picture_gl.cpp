// What lies on a node's picture in the 3D graph (graphview/draw/FacePen.hpp), as drawn: it can be
// read on any picture, and a slider is one white shape with nothing dark in it.

#include "gl/GlTestContext.hpp"
#include "graphview/Face.hpp"
#include "graphview/FaceWords.hpp"
#include "graphview/LayOut.hpp"
#include "graphview/draw/Blocks.hpp"
#include "graphview/draw/GraphPainter.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using namespace gv::graphview;
using gv::test::Texture;

namespace {

constexpr int kWide = 1200;
constexpr int kTall = 800;

/// How light each pixel is, 0..255. The bottom row first.
class Greys
{
public:
    explicit Greys(GLuint picture)
        : m_pixels(static_cast<std::size_t>(kWide) * kTall)
    {
        glBindTexture(GL_TEXTURE_2D, picture);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RED, GL_UNSIGNED_BYTE, m_pixels.data());
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    auto At(int x, int y) const -> int
    {
        return m_pixels[static_cast<std::size_t>(y) * kWide + static_cast<std::size_t>(x)];
    }
    auto IsWhite(int x, int y) const -> bool
    {
        return At(x, y) > 230;
    }

private:
    std::vector<std::uint8_t> m_pixels;
};

/// A picture, `light` in these two greys, in squares as small as a letter's.
auto Chequered(std::uint8_t one, std::uint8_t other) -> GLuint
{
    constexpr int kSide = 64;
    std::vector<std::uint8_t> pixels;
    for (int i = 0; i < kSide * kSide; ++i)
    {
        const bool isOne = (i % kSide / 2 + i / kSide / 2) % 2 == 0;
        const std::uint8_t grey = isOne ? one : other;
        pixels.insert(pixels.end(), {grey, grey, grey, 255});
    }
    return Texture(kSide, kSide, pixels);
}

/// One node that fills the window, straight on.
struct OneNode {
    Graph graph;
    View view{};
    GraphPainter painter{};

    explicit OneNode(BlockRow row)
        : graph(LayOut({{{.blocks = {{.id = "one",
                                      .title = "Hamburg fox",
                                      .rows = {std::move(row)},
                                      .screen = Screen::Picture,
                                      .screenShape = 1.0f,
                                      .picture = "one"}}}}}))
    {
        view.SetShape(static_cast<float>(kWide) / kTall);
        view.Jump(LookAtLevel(graph, view, 0));
    }

    /// Further away, and not in the middle.
    void StepBack(float times)
    {
        const Look look = view.Now();
        const Vec3 aside{37.0f * (times - 1.0f), 23.0f * (times - 1.0f), 0.0f};
        view.Jump({look.at + aside, look.distance * times});
    }

    auto Node() const -> const gv::graphview::Node&
    {
        return graph.levels[0].nodes[0];
    }

    auto Draw(GLuint picture, bool isPicked = false, float ground = 1.0f) -> Greys
    {
        return Greys(Paint(picture, isPicked, ground));
    }

    /// The texture it's in.
    auto Paint(GLuint picture, bool isPicked = false, float ground = 1.0f) -> GLuint
    {
        ScreenPictures pictures;
        pictures.byId["one"] = {.texture = picture, .shape = 1.0f};
        return painter.Draw({.graph = graph,
                             .view = view,
                             .width = kWide,
                             .height = kTall,
                             .picked = {isPicked ? Picked{0, 0} : Picked{}},
                             .pictures = pictures,
                             .behind = {.ground = {ground, ground, ground, 1.0f}}});
    }

    /// A box on its front, in pixels.
    auto Pixels(const Rect& box) const -> Rect
    {
        const Mat4 body = BodyOnLevel(Node());
        const auto place = [&](float x, float y) {
            const Vec3 at = view.InWindow(PointAt(body, {x, y, Node().half.z}));
            return Vec3{(at.x + 1.0f) * 0.5f * kWide, (at.y + 1.0f) * 0.5f * kTall, 0.0f};
        };
        const Vec3 low = place(box.left, box.bottom);
        const Vec3 high = place(box.right, box.top);
        return {std::floor(low.x), std::floor(low.y), std::ceil(high.x), std::ceil(high.y)};
    }
};

/// The most white pixels in a row that there are across or, `isUp`, up this column or row.
auto LongestRun(const Greys& seen, const Rect& within, bool isUp) -> int
{
    const auto left = static_cast<int>(within.left);
    const auto right = static_cast<int>(within.right);
    const auto bottom = static_cast<int>(within.bottom);
    const auto top = static_cast<int>(within.top);
    int longest = 0;
    for (int line = isUp ? left : bottom; line < (isUp ? right : top); ++line)
    {
        int run = 0;
        for (int at = isUp ? bottom : left; at < (isUp ? top : right); ++at)
        {
            const bool isWhite = isUp ? seen.IsWhite(line, at) : seen.IsWhite(at, line);
            run = isWhite ? run + 1 : 0;
            longest = std::max(longest, run);
        }
    }
    return longest;
}

} // namespace

TEST_CASE("3D graph's picture: a slider's thick and thin parts are one white shape")
{
    REQUIRE_GL();
    OneNode desk({.kind = BlockRow::Kind::Slider,
                  .id = "set:a",
                  .setting = BlockSetting{.value = GENERATE(0.0, 0.5, 0.9)}});
    const GLuint dark = Chequered(20, 60);
    const Greys seen = desk.Draw(dark);
    const Rect groove = desk.Pixels(GrooveOf(desk.Node(), 0));
    const float wide = groove.right - groove.left;

    // Along its foot it's white from end to end, across the step.
    CHECK(static_cast<float>(LongestRun(seen, groove, false)) > wide - 4.0f);
    // At its start it's white from foot to top.
    const Rect start{groove.left, groove.bottom, groove.left + 6.0f, groove.top};
    CHECK(static_cast<float>(LongestRun(seen, start, true)) > groove.top - groove.bottom - 3.5f);
    glDeleteTextures(1, &dark);
}

TEST_CASE("3D graph's picture: letters stand out from white, black and busy pictures")
{
    REQUIRE_GL();
    OneNode desk({.kind = BlockRow::Kind::Input,
                  .id = "in:0",
                  .name = "Texture",
                  .pin = BlockPin{"in:0", Carries::Picture}});
    desk.StepBack(GENERATE(1.0f, 1.3f, 1.7f));
    const Rect whole = FaceOf(desk.Node());
    const Rect words =
        desk.Pixels({whole.left + 7.0f, whole.top - 45.0f, whole.right - 30.0f, whole.top - 2.0f});
    const Rect dot = desk.Pixels({0.0f, 0.0f, kDot * 100.0f, 1.0f});
    const auto edge = static_cast<int>(std::lround((dot.right - dot.left) * 0.015f)); // 1.5 dots
    CAPTURE(edge);
    const std::array pictures{Chequered(0, 0), Chequered(255, 255), Chequered(0, 255),
                              Chequered(255, 128)};
    const Greys letters = desk.Draw(pictures[0]); // on black, all that's white is a letter

    for (const GLuint picture : pictures)
    {
        const Greys seen = desk.Draw(picture);
        int white = 0;
        int lost = 0;
        for (auto y = static_cast<int>(words.bottom); y < static_cast<int>(words.top); ++y)
        {
            for (auto x = static_cast<int>(words.left); x < static_cast<int>(words.right); ++x)
            {
                if (!letters.IsWhite(x, y))
                    continue;

                // A dot and a half off, it's another part of a letter or its dark edge.
                white += 1;
                lost += seen.IsWhite(x, y) ? 0 : 1;
                for (const auto& [across, up] :
                     {std::array{edge, 0}, {-edge, 0}, {0, edge}, {0, -edge}})
                {
                    const bool isLetter = letters.At(x + across, y + up) > 60;
                    lost += !isLetter && seen.At(x + across, y + up) > 90 ? 1 : 0;
                }
            }
        }
        CHECK(white > 100);
        CHECK(lost == 0);
    }
    glDeleteTextures(static_cast<GLsizei>(pictures.size()), pictures.data());
}

TEST_CASE("3D graph's picture: a selected node has a second border, on white and on black")
{
    REQUIRE_GL();
    OneNode desk({.kind = BlockRow::Kind::Text, .id = "note"});
    const GLuint grey = Chequered(128, 128);
    const float ground = GENERATE(0.0f, 1.0f);
    CAPTURE(ground);

    // From the ground beside it to its picture, half way down.
    const Rect face = desk.Pixels(FaceOf(desk.Node()));
    const auto countLines = [&](bool isPicked) {
        const Greys seen = desk.Draw(grey, isPicked, ground);
        const auto y = static_cast<int>((face.bottom + face.top) * 0.5f);
        const auto isLine = [&](int x) {
            return ground > 0.5f ? seen.At(x, y) < 60 : seen.At(x, y) > 180;
        };
        int lines = 0;
        for (auto x = static_cast<int>(face.left) - 60; x < static_cast<int>(face.left) + 8; ++x)
            lines += isLine(x) && !isLine(x - 1) ? 1 : 0;
        return lines;
    };
    CHECK(countLines(false) == 1);
    CHECK(countLines(true) == 2);
    glDeleteTextures(1, &grey);
}

TEST_CASE("3D graph's picture: a slider that a press would take has a frame round it")
{
    REQUIRE_GL();
    OneNode desk(
        {.kind = BlockRow::Kind::Slider, .id = "set:a", .setting = BlockSetting{.value = 1.0}});
    const GLuint dark = Chequered(20, 60);
    const Rect groove = desk.Pixels(Grown(GrooveOf(desk.Node(), 0), 4.0f));
    const auto x = static_cast<int>((groove.left + groove.right) * 0.5f);
    const auto countWhite = [&] { // pieces, from under it to over it
        const Greys seen = desk.Draw(dark);
        int pieces = 0;
        for (auto y = static_cast<int>(groove.bottom); y < static_cast<int>(groove.top); ++y)
            pieces += seen.IsWhite(x, y) && !seen.IsWhite(x, y - 1) ? 1 : 0;
        return pieces;
    };
    CHECK(countWhite() == 1);

    desk.graph.levels[0].nodes[0].rows[0].isLit = true;
    CHECK(countWhite() == 3); // with a line under it and one over it
    glDeleteTextures(1, &dark);
}

TEST_CASE("3D graph's picture: a colour's swatch is exactly that colour, from near and far")
{
    REQUIRE_GL();
    using Pixel = std::array<std::uint8_t, 4>;
    constexpr Pixel kColour{51, 153, 230, 255};
    OneNode desk({.kind = BlockRow::Kind::Colour,
                  .id = "fold:Colour",
                  .name = "Colour",
                  .colour = Vec3{0.2f, 0.6f, 230.0f / 255.0f}});
    desk.StepBack(GENERATE(1.0f, 1.7f, 2.2f)); // any further and its words are gone too
    const GLuint behind = Chequered(0, 255);

    glBindTexture(GL_TEXTURE_2D, desk.Paint(behind));
    std::vector<Pixel> pixels(static_cast<std::size_t>(kWide) * kTall);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);

    const Rect swatch = desk.Pixels(Grown(SwatchOf(desk.Node(), 0), -2.5f * kDot)); // in its frame
    REQUIRE(swatch.right - swatch.left > 20.0f);
    REQUIRE(swatch.top - swatch.bottom > 3.0f);
    int others = 0;
    for (auto y = static_cast<std::size_t>(swatch.bottom); y < swatch.top; ++y)
    {
        for (auto x = static_cast<std::size_t>(swatch.left); x < swatch.right; ++x)
            others += pixels[y * kWide + x] == kColour ? 0 : 1;
    }
    CHECK(others == 0);
    glDeleteTextures(1, &behind);
}

TEST_CASE("3D graph's picture: pins of each kind look different, from the front and the side")
{
    REQUIRE_GL();
    constexpr int kPoints = 7; // each way, across a little more than a pin
    constexpr float kQuarter = 3.14159265f * 0.5f;
    constexpr float kRounded = 2.0f; // a pin is this much lower than its place: one big pixel
    const GLuint dark = Chequered(20, 60);
    const bool isInput = GENERATE(true, false);
    const bool isTurned = GENERATE(false, true);
    CAPTURE(isInput, isTurned);

    std::vector<std::string> drawn;
    for (const Carries carries :
         {Carries::Picture, Carries::Number, Carries::Audio, Carries::Object, Carries::Field})
    {
        OneNode desk({.kind = BlockRow::Kind::Input,
                      .id = "in:0",
                      .name = "In",
                      .pin = BlockPin{"in:0", carries}});
        gv::graphview::Node& node = desk.graph.levels[0].nodes[0];
        node.output = carries;
        const Vec3 pin = isInput ? InputPin(node, 0) : OutputPin(node, -1);
        node.turn = isTurned ? (isInput ? kQuarter : -kQuarter) : 0.0f;

        const Greys seen = desk.Draw(dark, false, 0.0f);
        const Vec3 at = desk.view.InWindow(PointAt(BodyOnLevel(node), pin));
        const float reach = 1.15f * kPinHalf * kTall / desk.view.HeightSeen();
        std::vector<int> points;
        for (int i = 0; i < kPoints * kPoints; ++i)
        {
            const auto off = [&](int step) {
                return (static_cast<float>(2 * step + 1) / kPoints - 1.0f) * reach;
            };
            points.push_back(seen.At(
                static_cast<int>((at.x + 1.0f) * 0.5f * kWide + off(i % kPoints)),
                static_cast<int>((at.y + 1.0f) * 0.5f * kTall - kRounded + off(i / kPoints))));
        }

        // An empty one is white. One that gives something has a colour, all of it the middle's.
        const int middle = points[points.size() / 2];
        CHECK((!isInput || middle > 230));
        std::string shape;
        for (const int point : points)
            shape += point == middle ? '#' : '.';
        CHECK(std::ranges::count(shape, '#') >= 9); // enough of it to see
        if (carries == Carries::Object)
        {
            // It points along the flow, to the right.
            const auto countIn = [&](std::size_t column) {
                int count = 0;
                for (std::size_t i = column; i < shape.size(); i += kPoints)
                    count += shape[i] == '#' ? 1 : 0;
                return count;
            };
            CAPTURE(shape);
            CHECK(countIn(1) > countIn(5));
        }
        drawn.push_back(shape);
    }

    for (std::size_t one = 0; one < drawn.size(); ++one)
    {
        for (std::size_t other = 0; other < one; ++other)
        {
            CAPTURE(drawn[one], drawn[other]);
            int odd = 0;
            for (std::size_t i = 0; i < drawn[one].size(); ++i)
                odd += drawn[one][i] != drawn[other][i] ? 1 : 0;
            CHECK(odd >= 4);
        }
    }
    glDeleteTextures(1, &dark);
}

TEST_CASE("3D graph's picture: from up close a pin is its whole size, and a lit one bigger")
{
    const float perUnit = GENERATE(0.6f, 1.0f, 2.0f, 5.0f); // big pixels
    CAPTURE(perUnit);
    const auto reachOf = [&](float grown) {
        std::vector<gv::graphview::Solid> blocks;
        AddPin(blocks, {}, {.colour = Vec3{1.0f, 0.0f, 0.0f}, .grown = grown},
               {.perUnit = perUnit, .line = 1.0f});
        float reach = 0.0f;
        for (const gv::graphview::Solid& block : blocks)
            reach = std::max(reach, block.half.x);
        return reach;
    };

    const float onePixel = 1.0f / perUnit;
    CHECK(reachOf(1.0f) == Catch::Approx(kPinHalf).margin(onePixel));
    CHECK(reachOf(1.6f) == Catch::Approx(1.6f * kPinHalf).margin(onePixel));
    CHECK(reachOf(1.6f) > reachOf(1.0f));
}
