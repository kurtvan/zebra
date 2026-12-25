// What a Place picture node draws (engine/PicturePlacer): each setting on a small picture, what's
// see-through, its edges and small sizes, and its place under a Blend on a lane.

#include "engine/PicturePlacer.hpp"
#include "engine/TargetStack.hpp"
#include "gl/TestLane.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <vector>

using namespace gv;
using engine::PictureAlpha;
using model::NodeType;
using model::PlaceAlign;
using model::PlacePictureParams;

namespace {

using Rgba = std::array<std::uint8_t, 4>;

constexpr Rgba kClear{0, 0, 0, 0};
constexpr Rgba kRed{255, 0, 0, 255};
constexpr Rgba kGreen{0, 255, 0, 255};
constexpr Rgba kBlue{0, 0, 255, 255};
constexpr Rgba kWhite{255, 255, 255, 255};

/// A picture, bottom row first.
struct Picture {
    int width{0};
    int height{0};
    std::vector<Rgba> pixels;

    /// The pixel at `x`, `y`, 0..1 from the bottom left.
    auto At(float x, float y) const -> Rgba
    {
        const int column = static_cast<int>(x * static_cast<float>(width));
        const int row = static_cast<int>(y * static_cast<float>(height));
        return pixels.at(static_cast<size_t>(row * width + column));
    }

    auto operator==(const Picture&) const -> bool = default;
};

auto MakePicture(int width, int height, const std::function<Rgba(int, int)>& colourAt) -> Picture
{
    Picture picture{width, height, {}};

    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
            picture.pixels.push_back(colourAt(x, y));
    }

    return picture;
}

/// Its quarters: red bottom left, green bottom right, blue top left, white top right.
auto Quarters(int width = 160, int height = 90) -> Picture
{
    return MakePicture(width, height, [=](int x, int y) {
        const bool right = x >= width / 2;
        const bool top = y >= height / 2;

        if (top)
            return right ? kWhite : kBlue;

        return right ? kGreen : kRed;
    });
}

/// `picture` placed by `settings` on a frame of its own size.
auto Place(const Picture& picture,
           const PlacePictureParams& settings,
           PictureAlpha alpha = PictureAlpha::SeeThrough) -> Picture
{
    std::vector<std::uint8_t> bytes;

    for (const Rgba& pixel : picture.pixels)
        bytes.insert(bytes.end(), pixel.begin(), pixel.end());

    engine::PicturePlacer placer;
    engine::TargetStack targets;
    const engine::RenderTarget target = targets.Take(picture.width, picture.height);
    const GLuint texture = test::Texture(picture.width, picture.height, bytes);
    placer.Draw(texture, alpha, settings, target.fbo, picture.width, picture.height);
    glDeleteTextures(1, &texture);

    Picture drawn = picture;
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    glReadPixels(0, 0, picture.width, picture.height, GL_RGBA, GL_UNSIGNED_BYTE,
                 drawn.pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return drawn;
}

/// A colour times its alpha, and the alpha: 0..255.
using Solid = std::array<int, 4>;

/// The average of the `side` x `side` pixels of `picture` from `left`, `bottom`.
auto AverageOf(const Picture& picture, int left, int bottom, int side) -> Solid
{
    Solid sum{};

    for (int i = 0; i < side * side; ++i)
    {
        const int at = (bottom + i / side) * picture.width + left + i % side;
        const Rgba& pixel = picture.pixels.at(static_cast<size_t>(at));

        for (size_t channel = 0; channel < 3; ++channel)
            sum[channel] += pixel[channel] * pixel[3] / 255;

        sum[3] += pixel[3];
    }

    for (int& channel : sum)
        channel /= side * side;

    return sum;
}

} // namespace

TEST_CASE("place picture: the defaults copy the picture exactly", "[gl][place]")
{
    REQUIRE_GL();
    std::srand(1);
    const auto noise = MakePicture(37, 23, [](int, int) {
        const auto any = [] { return static_cast<std::uint8_t>(std::rand() % 256); };
        return Rgba{any(), any(), any(), any()};
    });
    CHECK(Place(noise, {}) == noise);

    // A video's own alpha means nothing.
    Picture solid = noise;
    for (Rgba& pixel : solid.pixels)
        pixel[3] = 255;
    CHECK(Place(noise, {}, PictureAlpha::Opaque) == solid);
}

TEST_CASE("place picture: moved and scaled, see-through all round it", "[gl][place]")
{
    REQUIRE_GL();
    const Picture moved = Place(Quarters(), {.moveX = 0.5f, .moveY = 0.5f});
    CHECK(moved.At(0.6f, 0.6f) == kRed);
    CHECK(moved.At(0.45f, 0.6f) == kClear);
    CHECK(moved.At(0.6f, 0.45f) == kClear);

    const Picture corner =
        Place(Quarters(), {.alignX = PlaceAlign::High, .alignY = PlaceAlign::Low, .scale = 0.25f});
    CHECK(corner.At(0.8f, 0.05f) == kRed);
    CHECK(corner.At(0.95f, 0.05f) == kGreen);
    CHECK(corner.At(0.8f, 0.2f) == kBlue);
    CHECK(corner.At(0.95f, 0.2f) == kWhite);
    CHECK(corner.At(0.7f, 0.05f) == kClear);
    CHECK(corner.At(0.95f, 0.3f) == kClear);

    const Picture tall = Place(Quarters(), {.width = 0.5f});
    CHECK(tall.At(0.2f, 0.02f) == kClear);
    CHECK(tall.At(0.3f, 0.02f) == kRed);
}

TEST_CASE("place picture: turned anticlockwise, keeping its shape on a wide frame", "[gl][place]")
{
    REQUIRE_GL();
    const Picture turned = Place(Quarters(), {.scale = 0.5f, .angle = 90.0f});
    // 80 x 45 pixels became 45 x 80: its bottom is on the right, its left end at the bottom.
    CHECK(turned.At(0.6f, 0.1f) == kRed);
    CHECK(turned.At(0.6f, 0.9f) == kGreen);
    CHECK(turned.At(0.4f, 0.1f) == kBlue);
    CHECK(turned.At(0.4f, 0.9f) == kWhite);
    CHECK(turned.At(0.34f, 0.5f) == kClear);
    CHECK(turned.At(0.66f, 0.5f) == kClear);
}

TEST_CASE("place picture: cropped on each side, with none of what was cut in its edges",
          "[gl][place]")
{
    REQUIRE_GL();
    // Only the green quarter, scaled up so its edges are between its pixels.
    const Picture green = Place(Quarters(), {.scale = 1.5f, .cropLeft = 0.5f, .cropTop = 0.5f});

    for (const Rgba& pixel : green.pixels)
        CHECK((pixel == kGreen || pixel == kClear));

    CHECK(green.At(0.55f, 0.45f) == kGreen);
    CHECK(green.At(0.45f, 0.45f) == kClear);
    CHECK(green.At(0.55f, 0.55f) == kClear);

    const Picture fitted =
        Place(Quarters(), {.fit = model::PlaceFit::Fill, .cropLeft = 0.5f, .cropTop = 0.5f});
    CHECK(fitted.At(0.01f, 0.99f) == kGreen);

    const Picture gone = Place(Quarters(), {.cropLeft = 0.6f, .cropRight = 0.6f});
    CHECK(gone.At(0.5f, 0.5f) == kClear);
}

TEST_CASE("place picture: the same layout at two output sizes", "[gl][place]")
{
    REQUIRE_GL();
    const PlacePictureParams layout{.alignX = PlaceAlign::Low,
                                    .moveX = 0.1f,
                                    .moveY = 0.15f,
                                    .scale = 0.4f,
                                    .angle = 20.0f};
    const Picture small = Place(Quarters(160, 90), layout);
    const Picture big = Place(Quarters(640, 360), layout);
    int mostApart = 0;

    for (int y = 0; y < small.height; ++y)
    {
        for (int x = 0; x < small.width; ++x)
        {
            const Solid one = AverageOf(small, x, y, 1);
            const Solid other = AverageOf(big, x * 4, y * 4, 4);

            for (size_t channel = 0; channel < 4; ++channel)
                mostApart = std::max(mostApart, std::abs(one[channel] - other[channel]));
        }
    }

    CHECK(small.At(0.3f, 0.6f) != kClear);
    CHECK(mostApart < 40); // only its soft edges differ, and not by much
}

TEST_CASE("place picture: a cut-out stays see-through, and its edges keep their colour",
          "[gl][place]")
{
    REQUIRE_GL();
    // White in the middle of clear black, as a Text or a PNG has it.
    const auto cutOut = MakePicture(160, 90, [](int x, int y) {
        return x >= 40 && x < 120 && y >= 20 && y < 70 ? kWhite : kClear;
    });
    const Picture placed = Place(cutOut, {.moveX = 0.003f, .scale = 0.7f, .angle = 15.0f});
    CHECK(placed.At(0.5f, 0.5f) == kWhite);
    CHECK(placed.At(0.2f, 0.5f) == kClear);
    int soft = 0;

    for (const Rgba& pixel : placed.pixels)
    {
        if (pixel[3] == 0)
            continue;

        soft += pixel[3] < 255 ? 1 : 0;
        CHECK(pixel[0] >= 254); // no dark rim
    }

    CHECK(soft > 50);
}

TEST_CASE("place picture: scaled down, thin lines keep their brightness wherever it is",
          "[gl][place]")
{
    REQUIRE_GL();
    const auto lines =
        MakePicture(640, 360, [](int x, int) { return x % 8 == 0 ? kWhite : Rgba{0, 0, 0, 255}; });

    for (const float x : {0.0f, 0.0004f, 0.0008f, 0.0011f})
    {
        // Eight of its pixels in each: one is white.
        const Picture small = Place(lines, {.moveX = x, .scale = 0.125f});

        for (const float across : {0.46f, 0.5f, 0.54f})
        {
            const int brightness = small.At(across, 0.5f)[0];
            CHECK(std::abs(brightness - 32) <= 4);
        }
    }
}

namespace {

auto AddPresetTo(model::Graph& graph, const char* fixture) -> std::string
{
    const std::string id = model::AddNode(graph, NodeType::MilkdropPreset, 0.f, 0.f);
    model::ParamsOf<model::MilkdropPresetParams>(*graph.Find(id)).path = test::kPresets + fixture;
    return id;
}

/// A preset on a Blend's A and another placed on its B, On top.
struct LayersPatch {
    LayersPatch(const char* under, const char* over)
    {
        model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
        const std::string below = AddPresetTo(graph, under);
        above = AddPresetTo(graph, over);
        place = model::AddNode(graph, NodeType::PlacePicture, 0.f, 0.f);
        const std::string blend = model::AddNode(graph, NodeType::Blend, 0.f, 0.f);
        graph.Find(blend)->params = model::BlendParams{model::BlendMode::OnTop, 1.0f};

        REQUIRE(model::Connect(graph, below, blend, 0));
        REQUIRE(model::Connect(graph, above, place, 0));
        REQUIRE(model::Connect(graph, place, blend, 1));
        REQUIRE(model::Connect(graph, blend, "viewport", 0));
    }

    /// How red the centre of a lane's frame is.
    auto RedAtCentre(const PlacePictureParams& settings) -> int
    {
        graph.Find(place)->params = settings;
        const engine::RenderProgram program = engine::CompileProgram(graph);
        const std::string top = program.Top() != nullptr ? program.Top()->presetPath.string() : "";
        test::TestLane lane;
        REQUIRE(lane.Prepare(1, top, engine::LanePlanOf(program, "scene")).ok);
        return lane.CentreOf(1)[0];
    }

    model::Graph graph;
    std::string above;
    std::string place;
};

} // namespace

TEST_CASE("place picture: over another picture on a lane, which shows round it", "[gl][place]")
{
    REQUIRE_GL();
    LayersPatch patch("feedback.milk", "red.milk"); // red over black
    CHECK(patch.RedAtCentre({.scale = 0.5f}) > 200);
    CHECK(patch.RedAtCentre({.moveX = 0.4f, .scale = 0.5f}) < 40);
}

TEST_CASE("place picture: what a gate cut away before it stays see-through", "[gl][place]")
{
    REQUIRE_GL();
    LayersPatch patch("red.milk", "feedback.milk"); // black over red
    CHECK(patch.RedAtCentre({.scale = 0.5f}) < 40);

    const std::string gate = model::AddNode(patch.graph, NodeType::LumaGate, 0.f, 0.f);
    patch.graph.Find(gate)->params = model::LumaGateParams{.threshold = 0.5f};
    REQUIRE(model::Connect(patch.graph, patch.above, gate, 0));
    REQUIRE(model::Connect(patch.graph, gate, patch.place, 0));
    CHECK(patch.RedAtCentre({.scale = 0.5f}) > 200);
}

TEST_CASE("place picture: with effects either side of it, into a preset's On top", "[gl][place]")
{
    REQUIRE_GL();
    LayersPatch patch("feedback.milk", "red.milk");
    model::Graph& graph = patch.graph;
    const std::string below = AddPresetTo(graph, "feedback.milk");
    const std::string before = model::AddNode(graph, NodeType::Contrast, 0.f, 0.f);
    const std::string after = model::AddNode(graph, NodeType::Contrast, 0.f, 0.f);
    const int onTop = static_cast<int>(model::PresetLayer::OnTop);

    REQUIRE(model::Connect(graph, patch.above, before, 0));
    REQUIRE(model::Connect(graph, before, patch.place, 0));
    REQUIRE(model::Connect(graph, patch.place, after, 0));
    REQUIRE(model::Connect(graph, after, below, onTop));
    REQUIRE(model::Connect(graph, below, "viewport", 0));

    CHECK(patch.RedAtCentre({.scale = 0.5f}) > 200);
    CHECK(patch.RedAtCentre({.moveX = 0.4f, .scale = 0.5f}) < 40);
}
