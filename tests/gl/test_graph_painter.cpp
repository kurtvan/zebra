// The 3D node graph drawn into a picture (graphview/draw/GraphPainter.hpp), as Zebra will while a
// show plays: a broken shader ends nothing, OpenGL's state is left alone, and all it made is freed.

#include "DemoGraph.hpp"
#include "gl/GlCheckup.hpp"
#include "gl/GlTestContext.hpp"
#include "graphview/Hands.hpp"
#include "graphview/Trail.hpp"
#include "graphview/draw/GraphPainter.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

using namespace gv::graphview;
using gv::test::CountObjects;
using gv::test::ReadAllState;
using gv::test::Texture;

namespace {

struct Size {
    int width{0}, height{0};
};

/// The prototype's demo graph, all of it in view.
struct Scene {
    Graph graph{gv::prototype::MakeLandscapeGraph()};
    View view{};
    ScreenPictures pictures{};

    Scene()
    {
        view.SetShape(1.5f);
        view.Jump(LookAtLevel(graph, view, 0));
    }

    auto Frame(Size size) const -> GraphFrame
    {
        return {.graph = graph,
                .view = view,
                .width = size.width,
                .height = size.height,
                .pictures = pictures};
    }
};

using Colour = std::array<std::uint8_t, 4>;

auto PixelsOf(GLuint texture, Size size) -> std::vector<Colour>
{
    std::vector<Colour> pixels(static_cast<std::size_t>(size.width * size.height));
    glBindTexture(GL_TEXTURE_2D, texture);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return pixels;
}

/// Apart from CHECK, which would print every pixel.
auto AreSame(const std::vector<Colour>& one, const std::vector<Colour>& other) -> bool
{
    return one == other;
}

auto SizeOf(GLuint texture) -> std::array<GLint, 2>
{
    std::array<GLint, 2> size{};
    glBindTexture(GL_TEXTURE_2D, texture);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &size[0]);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &size[1]);
    glBindTexture(GL_TEXTURE_2D, 0);
    return size;
}

/// A picture of one colour.
auto Plain(Colour colour) -> GLuint
{
    constexpr int kSide = 16;
    std::vector<std::uint8_t> pixels;
    for (int i = 0; i < kSide * kSide; ++i)
        pixels.insert(pixels.end(), colour.begin(), colour.end());
    return Texture(kSide, kSide, pixels);
}

} // namespace

TEST_CASE("3D graph: where its shaders don't compile it says why, and draws nothing")
{
    REQUIRE_GL();
    // An OpenGL 2.1 context, which knows none of the shaders' language.
    gv::test::GlContext& ours = gv::test::Context();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GLContext old = SDL_GL_CreateContext(ours.window);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    REQUIRE(old != nullptr);

    {
        const Scene scene;
        GraphPainter painter;
        CHECK(painter.Problem().starts_with("The 3D graph can't draw its blocks: a shader"));
        CHECK(painter.Draw(scene.Frame({60, 40})) == 0);
    }
    SDL_GL_DeleteContext(old);
    SDL_GL_MakeCurrent(ours.window, ours.context);
}

TEST_CASE("3D graph: drawing leaves OpenGL's state as it was, and doesn't mind what it was")
{
    REQUIRE_GL();
    constexpr Size kSize{600, 400};
    Scene scene;
    const GLuint behind = Plain({200, 100, 50, 0});
    scene.pictures.byId[gv::prototype::kLandscapePicture] = {.texture = behind,
                                                             .fadingFrom = behind};
    GraphFrame frame = scene.Frame(kSize);
    frame.behind.picture = behind;

    std::vector<Colour> tidy;
    {
        GraphPainter painter;
        tidy = PixelsOf(painter.Draw(frame), kSize);
    }
    GLuint picture = 0;
    std::unique_ptr<GraphPainter> painter;
    {
        const gv::test::Mess mess;
        while (glGetError() != GL_NO_ERROR)
            ;
        const auto before = ReadAllState();
        painter = std::make_unique<GraphPainter>();
        CHECK(ReadAllState() == before);
        picture = painter->Draw(frame);
        CHECK(ReadAllState() == before);
        CHECK(painter->Draw(scene.Frame({0, 0})) == 0);
        CHECK(ReadAllState() == before);
        CHECK(glGetError() == GL_NO_ERROR);
    }
    CHECK(AreSame(PixelsOf(picture, kSize), tidy));
    glDeleteTextures(1, &behind);
}

TEST_CASE("3D graph: opening and closing it many times leaks nothing")
{
    REQUIRE_GL();
    const Scene scene;
    const int before = CountObjects();
    for (int opening = 0; opening < 20; ++opening)
    {
        GraphPainter painter;
        for (const int width : {600, 90, 500})
            REQUIRE(painter.Draw(scene.Frame({width, 400})) != 0);
    }
    CHECK(CountObjects() == before);
}

TEST_CASE("3D graph: a pane can be any size, and change it")
{
    REQUIRE_GL();
    const Scene scene;
    GraphPainter painter;
    for (const Size none : {Size{0, 0}, Size{0, 50}, Size{50, 0}, Size{-4, 50}})
        CHECK(painter.Draw(scene.Frame(none)) == 0);

    for (const Size size : {Size{600, 400}, Size{1, 1}, Size{2, 301}, Size{603, 401}})
    {
        INFO(size.width << " x " << size.height);
        const GLuint picture = painter.Draw(scene.Frame(size));
        CHECK(SizeOf(picture) == std::array<GLint, 2>{size.width, size.height});

        GraphPainter fresh;
        CHECK(AreSame(PixelsOf(picture, size), PixelsOf(fresh.Draw(scene.Frame(size)), size)));
    }
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("3D graph: it's laid out the same on Retina, only finer")
{
    REQUIRE_GL();
    const Scene scene;
    GraphFrame plain = scene.Frame({600, 400});
    plain.sharpness = 1.0f;
    plain.bigPixel = 2;
    GraphPainter painter;
    const std::vector<Colour> coarse = PixelsOf(painter.Draw(plain), {600, 400});
    const std::vector<Colour> fine = PixelsOf(painter.Draw(scene.Frame({1200, 800})), {1200, 800});

    // Shapes are made of the same big pixels. Only text and previews are finer.
    std::size_t same = 0;
    for (std::size_t i = 0; i < coarse.size(); ++i)
        same += coarse[i] == fine[(i / 600 * 1200 + i % 600) * 2] ? 1 : 0;
    CHECK(same > coarse.size() * 95 / 100);
}

TEST_CASE(
    "3D graph: it lies on the picture behind it, or on plain ground, and is never see-through")
{
    REQUIRE_GL();
    constexpr Size kSize{600, 400};
    const Colour ground{255, 255, 255, 255};
    const Scene scene;
    GraphPainter painter;
    const auto isSolid = [](const Colour& pixel) { return pixel[3] == 255; };

    const std::vector<Colour> plain = PixelsOf(painter.Draw(scene.Frame(kSize)), kSize);
    CHECK(plain.front() == ground);
    CHECK(std::ranges::all_of(plain, isSolid));
    CHECK(std::ranges::count(plain, ground) < 600 * 400); // there's a graph on it

    // See-through itself, which mustn't show.
    const GLuint behind = Plain({200, 100, 50, 0});
    GraphFrame frame = scene.Frame(kSize);
    frame.behind.picture = behind;
    const std::vector<Colour> laid = PixelsOf(painter.Draw(frame), kSize);
    CHECK(laid.front() == Colour{200, 100, 50, 255});
    CHECK(laid.back() == Colour{200, 100, 50, 255});
    CHECK(std::ranges::all_of(laid, isSolid));
    glDeleteTextures(1, &behind);

    const Graph empty;
    const GraphFrame nothing{.graph = empty, .view = scene.view, .width = 600, .height = 400};
    CHECK(std::ranges::count(PixelsOf(painter.Draw(nothing), kSize), ground) == 600 * 400);
}

TEST_CASE("3D graph: panning moves it by whole big pixels, so nothing shimmers")
{
    REQUIRE_GL();
    constexpr Size kSize{600, 400};
    Scene scene;
    const GraphFrame frame = scene.Frame(kSize);
    const float bigPixel = static_cast<float>(frame.bigPixel) / static_cast<float>(kSize.height);
    GraphPainter painter;
    const std::vector<Colour> still = PixelsOf(painter.Draw(frame), kSize);

    scene.view.Pan(bigPixel * 0.3f, 0.0f);
    CHECK(AreSame(PixelsOf(painter.Draw(frame), kSize), still));
    scene.view.Pan(bigPixel * 0.7f, 0.0f);
    CHECK_FALSE(AreSame(PixelsOf(painter.Draw(frame), kSize), still));
}

TEST_CASE("3D graph: the picture behind lies in its place on the ground, dimmed")
{
    REQUIRE_GL();
    constexpr Size kSize{600, 400};
    const Graph nothing{.levels = {Level{}}};
    const View view;
    const GLuint picture = Texture(1, 2, {200, 0, 0, 255, 0, 100, 0, 255}); // red under green
    GraphPainter painter;
    const std::vector<Colour> seen =
        PixelsOf(painter.Draw({.graph = nothing,
                               .view = view,
                               .width = kSize.width,
                               .height = kSize.height,
                               .behind = {.picture = picture,
                                          .place = {0.25f, 0.0f, 0.75f, 1.0f},
                                          .ground = {0.4f, 0.4f, 0.4f, 1.0f},
                                          .over = {0.0f, 0.0f, 0.0f, 0.5f}}}),
                 kSize);
    const auto at = [&](int x, int y) { return seen[static_cast<std::size_t>(y * 600 + x)]; };

    CHECK(at(300, 5) == Colour{100, 0, 0, 255});
    CHECK(at(300, 395) == Colour{0, 50, 0, 255});
    CHECK(at(151, 5) == Colour{100, 0, 0, 255});
    for (const int beside : {0, 148, 451, 599})
        CHECK(at(beside, 5) == Colour{51, 51, 51, 255});
    glDeleteTextures(1, &picture);
}

TEST_CASE("3D graph: on a dark ground, blocks have a light edge, and a picked one a second")
{
    REQUIRE_GL();
    constexpr Size kSize{1200, 800};
    Scene scene;
    GraphPainter painter;
    const auto lightOnGround = [&](Picked picked, Shade ground) {
        GraphFrame frame = scene.Frame(kSize);
        frame.picked = {picked};
        frame.behind.ground = ground;
        const auto pixels = PixelsOf(painter.Draw(frame), kSize);
        const Colour bare = pixels.front();
        int count = 0;
        for (std::size_t i = 1; i < pixels.size(); ++i)
        {
            const bool isBeside = pixels[i - 1] == bare || pixels[i] == bare;
            count += isBeside && std::max(pixels[i - 1][0], pixels[i][0]) > 180 ? 1 : 0;
        }
        return count;
    };
    constexpr Shade kDark{0.1f, 0.1f, 0.12f, 1.0f};
    const int unpicked = lightOnGround({}, kDark);
    CHECK(unpicked > 500);
    CHECK(lightOnGround({0, 0}, kDark) > unpicked + 20); // its border's bigger
}

TEST_CASE("3D graph: over a bright picture, a wire in hand and its pins have an edge of ink")
{
    REQUIRE_GL();
    constexpr Size kSize{1200, 800};
    constexpr int kBand = 1;
    Scene scene;
    Hands hands(scene.graph, scene.view);
    hands.SetWindow(1200.0f, 800.0f);
    hands.PoseWire(kBand, -1, {520.0f, 700.0f}); // where there's nothing but the picture
    hands.SetTakers([](const Pin& pin) { return pin.isInput; });
    GraphPainter painter;
    const auto colouredOnGround = [&](Shade ground) {
        GraphFrame frame = scene.Frame(kSize);
        frame.wireHeld = hands.WireHeld();
        frame.behind.ground = ground;
        const auto pixels = PixelsOf(painter.Draw(frame), kSize);
        const Colour bare = pixels.front();
        const auto isColoured = [](const Colour& pixel) {
            const auto [low, high] = std::minmax({pixel[0], pixel[1], pixel[2]});
            return high - low > 60;
        };
        int count = 0;
        for (std::size_t i = 1; i < pixels.size(); ++i)
        {
            const bool isAfter = pixels[i - 1] == bare && isColoured(pixels[i]);
            const bool isBefore = pixels[i] == bare && isColoured(pixels[i - 1]);
            count += isAfter || isBefore ? 1 : 0;
        }
        return count;
    };
    CHECK(colouredOnGround({0.94f, 0.94f, 0.94f, 1.0f}) == 0);
    CHECK(colouredOnGround({1.0f, 1.0f, 1.0f, 1.0f}) > 50); // on plain white they need none
}

TEST_CASE("3D graph: the arrow between the trail's steps shows on any ground")
{
    REQUIRE_GL();
    constexpr Size kSize{600, 400};
    const Graph graph{.levels = {Level{.name = "Scene"}, Level{.name = "Group", .parent = 0}}};
    const View view;
    GraphPainter painter;
    const Rect first = TrailTo(graph, 1, 400.0f).front().box;
    for (const float ground : {0.0f, 1.0f})
    {
        GraphFrame frame{.graph = graph, .view = view, .width = 600, .height = 400};
        frame.sharpness = 1.0f;
        frame.signs = Signs{.level = 1};
        frame.behind.ground = {ground, ground, ground, 1.0f};
        const std::vector<Colour> seen = PixelsOf(painter.Draw(frame), kSize);
        int contrast = 0;
        for (int y = static_cast<int>(first.bottom) + 1; y < static_cast<int>(first.top); ++y)
        {
            for (int x = static_cast<int>(first.right) + 8; x < first.right + 18.0f; ++x)
            {
                const auto place = static_cast<std::size_t>(y * kSize.width + x);
                contrast = std::max(contrast,
                                    std::abs(seen[place][0] - static_cast<int>(ground * 255.0f)));
            }
        }
        CHECK(contrast > 150);
    }
}

TEST_CASE("3D graph: a node with no picture says why, and one that's gone leaves its place empty")
{
    REQUIRE_GL();
    constexpr Size kSize{600, 400};
    Scene scene;
    GraphPainter painter;
    const auto& nodes = scene.graph.levels.front().nodes;
    const auto node = std::ranges::find_if(nodes, [](const gv::graphview::Node& each) {
        return each.picture == gv::prototype::kLandscapePicture && !each.IsGroup();
    });
    REQUIRE(node != nodes.end());
    scene.view.Jump({node->centre, 500.0f}); // close enough for words
    const auto draw = [&] { return PixelsOf(painter.Draw(scene.Frame(kSize)), kSize); };
    const std::vector<Colour> empty = draw();
    ScreenPicture& shown = scene.pictures.byId[gv::prototype::kLandscapePicture];
    shown.words = "...";
    CHECK_FALSE(AreSame(draw(), empty));

    const GLuint picture = Plain({200, 100, 50, 255});
    shown = {.texture = picture};
    CHECK_FALSE(AreSame(draw(), empty));
    glDeleteTextures(1, &picture);
    CHECK(AreSame(draw(), empty));
    CHECK(glGetError() == GL_NO_ERROR);
}
