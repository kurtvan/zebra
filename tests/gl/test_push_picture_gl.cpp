// What a Push picture node draws (engine/PicturePusher): how far and which way it moves a small
// picture's pixels, its edges, its blocks, what's see-through, and its place on a lane.

#include "engine/PicturePusher.hpp"
#include "gl/FieldPatch.hpp"
#include "gl/SmallPicture.hpp"
#include "gl/TestLane.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdlib>
#include <optional>

using namespace gv;
using engine::PictureAlpha;
using model::NodeType;
using model::PushEdges;
using model::PushPictureParams;
using test::kClear;
using test::kGreen;
using test::kRed;
using test::MakePicture;
using test::Picture;
using test::Rgba;

namespace {

constexpr int kWidth = 160;
constexpr int kHeight = 80;
constexpr float kOnePixel = 1.0f / kHeight; // an Amount

/// A field patch whose fields push a picture.
struct PushPatch : test::Patch {
    /// The field of `node` (empty: none), as a render plan gives it.
    auto FieldOf(const std::string& node) const -> std::optional<engine::PushField>
    {
        if (node.empty())
            return std::nullopt;

        auto program = field::Compile(graph, node);
        REQUIRE(program.error.empty());
        std::vector<float> numbers = field::UniformValues(program, graph, {});
        return engine::PushField{std::move(program), std::move(numbers)};
    }

    auto Draw(const Picture& picture, PictureAlpha alpha = PictureAlpha::SeeThrough) const
        -> Picture
    {
        engine::PushStep step{.settings = settings,
                              .sideways = FieldOf(sideways),
                              .up = FieldOf(up)};
        step.function = engine::PushGlsl(step.sideways, step.up);
        const engine::PicturePushShader shader(step.function);
        INFO(shader.Error());
        REQUIRE(shader.Ok());

        return test::DrawnFrom(picture, [&](GLuint texture, GLuint fbo) {
            shader.Draw(texture, alpha, step, fbo, picture.width, picture.height);
        });
    }

    PushPictureParams settings;
    std::string sideways; //!< The nodes whose fields push it.
    std::string up;
};

/// Pushed by its sliders alone.
auto PushedBy(const Picture& picture, const PushPictureParams& settings) -> Picture
{
    PushPatch patch;
    patch.settings = settings;
    return patch.Draw(picture);
}

/// Every pixel its own colour, all solid: how far right, and how far up.
auto Places() -> Picture
{
    return MakePicture(kWidth, kHeight, [](int x, int y) {
        return Rgba{static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y), 0, 255};
    });
}

/// `Places()` with each pixel taken from where `from` says; see-through from outside it.
auto PlacesFrom(const std::function<std::array<int, 2>(int, int)>& from) -> Picture
{
    const Picture places = Places();

    return MakePicture(kWidth, kHeight, [&](int x, int y) {
        const auto [fromX, fromY] = from(x, y);
        const bool isInside = fromX >= 0 && fromX < kWidth && fromY >= 0 && fromY < kHeight;
        return isInside ? places.Pixel(fromX, fromY) : kClear;
    });
}

} // namespace

TEST_CASE("push picture: an Amount of 0, or no push, leaves the picture exactly as it was",
          "[gl][push-picture]")
{
    REQUIRE_GL();
    std::srand(1);
    const auto noise = MakePicture(37, 23, [](int, int) {
        const auto any = [] { return static_cast<std::uint8_t>(std::rand() % 256); };
        return Rgba{any(), any(), any(), any()};
    });
    CHECK(PushedBy(noise, {.amount = 1.0f}) == noise);
    CHECK(PushedBy(noise, {.sideways = 1.0f, .up = -1.0f, .amount = 0.0f, .block = 8}) == noise);

    PushPatch patch;
    const std::string field = patch.Add(NodeType::Noise);
    patch.sideways = field;
    patch.up = field;
    patch.settings.amount = 0.0f;
    CHECK(patch.Draw(noise) == noise);

    // A video's own alpha means nothing.
    Picture solid = noise;
    for (Rgba& pixel : solid.pixels)
        pixel[3] = 255;
    CHECK(patch.Draw(noise, PictureAlpha::Opaque) == solid);
}

TEST_CASE("push picture: the same push everywhere moves it exactly that far", "[gl][push-picture]")
{
    REQUIRE_GL();
    // Half of 16 pixels to the right, a quarter of them down.
    const PushPictureParams settings{.sideways = 0.5f,
                                     .up = -0.25f,
                                     .amount = 16 * kOnePixel,
                                     .edges = PushEdges::SeeThrough};
    const Picture moved = PlacesFrom([](int x, int y) { return std::array{x - 8, y + 4}; });
    CHECK(PushedBy(Places(), settings) == moved);

    // The same from fields.
    PushPatch patch;
    patch.sideways = patch.Constant(0.5f);
    patch.up = patch.Constant(-0.25f);
    patch.settings.amount = settings.amount;
    patch.settings.edges = settings.edges;
    CHECK(patch.Draw(Places()) == moved);
}

TEST_CASE("push picture: each part goes its own way, as the field is there", "[gl][push-picture]")
{
    REQUIRE_GL();
    PushPatch patch;
    // -1 left of the middle, 1 right of it: it parts in the middle.
    const std::string side = patch.Maths(model::FieldOp::Sign, {patch.Position(model::Axis::X)});
    patch.sideways = side;
    patch.settings.amount = 10 * kOnePixel;

    const Picture parted =
        PlacesFrom([](int x, int y) { return std::array{x < kWidth / 2 ? x + 10 : x - 10, y}; });
    CHECK(patch.Draw(Places()) == parted);
}

TEST_CASE("push picture: what each of its edges shows past the picture", "[gl][push-picture]")
{
    REQUIRE_GL();
    const auto pushed = [](PushEdges edges) {
        return PushedBy(Places(), {.sideways = 1.0f, .amount = 20 * kOnePixel, .edges = edges});
    };
    const auto from = [](const std::function<int(int)>& column) {
        return PlacesFrom([&](int x, int y) { return std::array{column(x - 20), y}; });
    };

    CHECK(pushed(PushEdges::Stretch) == from([](int x) { return std::max(x, 0); }));
    CHECK(pushed(PushEdges::Wrap) == from([](int x) { return x < 0 ? x + kWidth : x; }));
    CHECK(pushed(PushEdges::Mirror) == from([](int x) { return x < 0 ? -1 - x : x; }));
    CHECK(pushed(PushEdges::SeeThrough) == from([](int x) { return x; }));
}

TEST_CASE("push picture: wrapped and mirrored over and over when pushed far", "[gl][push-picture]")
{
    REQUIRE_GL();
    // Two hundred pixels up, twice and a half the picture's height.
    PushPatch patch;
    patch.up = patch.Constant(2.5f);
    patch.settings.amount = 1.0f;

    patch.settings.edges = PushEdges::Wrap;
    CHECK(patch.Draw(Places()) ==
          PlacesFrom([](int x, int y) { return std::array{x, (y + 40) % kHeight}; }));

    patch.settings.edges = PushEdges::Mirror;
    CHECK(patch.Draw(Places()) == PlacesFrom([](int x, int y) {
              const int inBoth = (y - 200 + 4 * kHeight) % (2 * kHeight);
              return std::array{x, std::min(inBoth, 2 * kHeight - 1 - inBoth)};
          }));
}

TEST_CASE("push picture: in blocks, each square moves as one", "[gl][push-picture]")
{
    REQUIRE_GL();
    PushPatch patch;
    // Position x is -2..2 across this picture: at this amount, a pixel every 40 pixels.
    patch.sideways = patch.Position(model::Axis::X);
    patch.settings.amount = 8 * kOnePixel;
    const Picture smooth = patch.Draw(Places());

    patch.settings.block = 16;
    const Picture blocks = patch.Draw(Places());
    CHECK(blocks != smooth);

    for (int x = 0; x < kWidth; ++x)
    {
        INFO("column " << x);
        const float middle = static_cast<float>(x / 16 * 16 + 8);
        const float push = (middle - kWidth / 2.0f) / (kHeight / 2.0f) * 8.0f;
        const float expected = std::clamp(static_cast<float>(x) - push, 0.0f, kWidth - 1.0f);
        CHECK(std::abs(static_cast<float>(blocks.Pixel(x, 40)[0]) - expected) <= 0.6f);
    }
}

TEST_CASE("push picture: what's see-through stays so, and doesn't tint what's next to it",
          "[gl][push-picture]")
{
    REQUIRE_GL();
    constexpr Rgba kHalfRed{255, 0, 0, 128};
    constexpr Rgba kClearGreen{0, 255, 0, 0};
    const auto picture = MakePicture(
        kWidth, kHeight, [=](int x, int) { return x < kWidth / 2 ? kHalfRed : kClearGreen; });

    const Picture whole = PushedBy(picture, {.sideways = 1.0f, .amount = 10 * kOnePixel});
    CHECK(whole.Pixel(kWidth / 2 + 9, 40) == kHalfRed);
    CHECK(whole.Pixel(kWidth / 2 + 10, 40)[3] == 0);

    // By half a pixel, one column is between the two.
    const Picture half = PushedBy(picture, {.sideways = 1.0f, .amount = 10.5f * kOnePixel});
    const Rgba between = half.Pixel(kWidth / 2 + 10, 40);
    CHECK(between[0] == 255);
    CHECK(between[1] == 0);
    CHECK(std::abs(between[3] - 64) <= 1);
}

TEST_CASE("push picture: a field that runs off to infinity leaves the picture alone there",
          "[gl][push-picture]")
{
    REQUIRE_GL();
    PushPatch patch;
    const std::string broken = patch.Add(NodeType::Expression);
    model::ParamsOf<model::ExpressionParams>(*patch.graph.Find(broken)).formula =
        "exp(x * 0 + 1000)";
    patch.sideways = broken;
    patch.settings.amount = 1.0f;
    CHECK(patch.Draw(Places()) == Places());
}

TEST_CASE("push picture: on a lane, an LFO on Amount pushes a preset's picture off the frame",
          "[gl][push-picture]")
{
    REQUIRE_GL();
    model::Graph graph;
    model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
    const std::string preset = model::AddNode(graph, NodeType::MilkdropPreset, 0.f, 0.f);
    const std::string push = model::AddNode(graph, NodeType::PushPicture, 0.f, 0.f);
    const std::string lfo = model::AddNode(graph, NodeType::Lfo, 0.f, 0.f);
    const std::string path = test::kPresets + "red.milk";
    model::ParamsOf<model::MilkdropPresetParams>(*graph.Find(preset)).path = path;
    graph.Find(push)->params =
        PushPictureParams{.up = 1.0f, .amount = 0.5f, .edges = PushEdges::SeeThrough};

    const int amount =
        model::ParamInput(*graph.Find(push), model::ParamIndex(*graph.Find(push), "amount"));
    REQUIRE(model::Connect(graph, preset, push, 0));
    REQUIRE(model::Connect(graph, lfo, push, amount));
    REQUIRE(model::Connect(graph, push, "viewport", 0));

    test::TestLane lane;
    const auto plan = engine::LanePlanOf(engine::CompileProgram(graph), "scene");
    REQUIRE(lane.Prepare(1, path, plan).ok);
    CHECK(lane.CentreOf(1, 0.0, {{lfo, 0.0f}})[0] > 200);
    CHECK(lane.CentreOf(1, 0.0, {{lfo, 1.0f}})[0] < 40);
}
