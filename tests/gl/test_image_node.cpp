// An Image node on the viewport, drawn by a lane: its file's pixels the right way up, fitted to
// the canvas, and transparent black (black on screen) for a file that isn't there.

#include "gl/TestLane.hpp"

#include "model/Graph.hpp"

#include <array>
#include <string>

using namespace gv;
using model::NodeType;

namespace {

using Pixel = std::array<std::uint8_t, 4>;

/// A scene with an Image of `file` (Stretch, unless `fit` says) on the viewport: its lane plan.
auto ImagePlan(const std::filesystem::path& file, model::VideoFit fit = model::VideoFit::Stretch)
    -> engine::LanePlan
{
    model::Graph graph;
    model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
    const std::string image = model::AddNode(graph, NodeType::Image, 0.f, 0.f);
    model::ParamsOf<model::ImageParams>(*graph.Find(image)) = {file, fit};
    REQUIRE(model::Connect(graph, image, "viewport", 0));
    return engine::LanePlanOf(engine::CompileProgram(graph), "scene");
}

auto PixelAt(int x, int y) -> Pixel
{
    Pixel pixel{};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    return pixel;
}

/// The frame's pixels a quarter of the way in from each corner, an eighth above the middle on the
/// left, and at the top edge's middle, once its fence is signalled (taken here).
struct Spots {
    Pixel bottomLeft, bottomRight, topLeft, topRight, upperLeft, topMiddle;
};

auto ReadSpots(const engine::PublishedFrame& frame) -> Spots
{
    glWaitSync(frame.fence, 0, GL_TIMEOUT_IGNORED);
    glDeleteSync(frame.fence);
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, frame.texture, 0);
    constexpr int kNear = test::kLaneSize / 4;
    constexpr int kFar = test::kLaneSize - kNear;
    const Spots spots{PixelAt(kNear, kNear),
                      PixelAt(kFar, kNear),
                      PixelAt(kNear, kFar),
                      PixelAt(kFar, kFar),
                      PixelAt(kNear, test::kLaneSize * 5 / 8),
                      PixelAt(test::kLaneSize / 2, test::kLaneSize - 2)};
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    return spots;
}

/// The live frame once the image has had time to decode (on its own thread) and upload.
auto SpotsOnceDecoded(test::TestLane& lane) -> Spots
{
    Spots spots = ReadSpots(lane.LastFrame(1));

    for (int tries = 0; tries < 50 && spots.upperLeft[0] == 0; ++tries)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        spots = ReadSpots(lane.LastFrame(1));
    }

    return spots;
}

auto Is(const Pixel& pixel, int red, int green, int blue) -> bool
{
    auto near = [](int got, int want) { return std::abs(got - want) < 8; };
    return near(pixel[0], red) && near(pixel[1], green) && near(pixel[2], blue);
}

const std::filesystem::path kImages = std::filesystem::path(GV_TEST_FIXTURES_DIR) / "images";

} // namespace

TEST_CASE("image node: on the viewport, the lane draws its file's pixels the right way up",
          "[gl][image]")
{
    REQUIRE_GL();
    test::TestLane lane;
    REQUIRE(lane.Prepare(1, "", ImagePlan(kImages / "quadrants.png")).ok);

    const Spots spots = SpotsOnceDecoded(lane);
    CHECK(Is(spots.topLeft, 255, 0, 0));
    CHECK(Is(spots.topRight, 0, 255, 0));
    CHECK(Is(spots.bottomLeft, 0, 0, 255));
    CHECK(Is(spots.bottomRight, 255, 255, 255));
}

TEST_CASE("image node: Fit leaves bars above and below a wide picture", "[gl][image]")
{
    REQUIRE_GL();
    test::TestLane lane;
    REQUIRE(lane.Prepare(1, "", ImagePlan(kImages / "quadrants.png", model::VideoFit::Fit)).ok);

    // The 2:1 picture fills the square's middle half: the top edge is a bar, just above the middle
    // is the picture's top half.
    const Spots spots = SpotsOnceDecoded(lane);
    CHECK(Is(spots.topMiddle, 0, 0, 0));
    CHECK(Is(spots.upperLeft, 255, 0, 0));
}

TEST_CASE("image node: a file that isn't there draws black", "[gl][image]")
{
    REQUIRE_GL();
    test::TestLane lane;
    REQUIRE(lane.Prepare(1, "", ImagePlan(kImages / "not-there.png")).ok);

    std::this_thread::sleep_for(std::chrono::milliseconds(50)); // its decode fails meanwhile
    const Spots spots = ReadSpots(lane.LastFrame(1));
    CHECK(Is(spots.topLeft, 0, 0, 0));
    CHECK(Is(spots.bottomRight, 0, 0, 0));
}
