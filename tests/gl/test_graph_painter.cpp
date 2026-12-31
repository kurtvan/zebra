// The 3D node graph drawn into a picture (graphview/draw/GraphPainter.hpp), as Zebra will while a
// show plays: a broken shader ends nothing, OpenGL's state is left alone, and all it made is freed.

#include "DemoGraph.hpp"
#include "gl/GlCheckup.hpp"
#include "gl/GlTestContext.hpp"
#include "graphview/Hands.hpp"
#include "graphview/draw/GraphPainter.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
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
    frame.behind = behind;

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
    frame.behind = behind;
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
