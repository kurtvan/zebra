// A portrait canvas (a vertical phone, 1080 x 1920): the lane renders at that size, and presets, generators,
// ISF filters and effects all cover the whole tall frame, not a squashed or cropped part of it.
#include "gl/TestLane.hpp"

#include "model/nodes/IsfShaderNode.hpp"

#include <array>
#include <map>
#include <vector>

using namespace gv;
using namespace gv::engine;
using namespace gv::test;

namespace {

constexpr int kWidth = 1080;
constexpr int kHeight = 1920;

using Pixel = std::array<std::uint8_t, 4>;

/// A frame's size and the pixels at a few spots, once its fence is signalled (taken here).
struct Readback
{
    int width{0};
    int height{0};
    Pixel bottomLeft{};
    Pixel bottomRight{};
    Pixel topLeft{};
    Pixel topRight{};
    Pixel centre{};
};

auto Read(const PublishedFrame& frame) -> Readback
{
    glWaitSync(frame.fence, 0, GL_TIMEOUT_IGNORED);
    glDeleteSync(frame.fence);
    Readback result;
    glBindTexture(GL_TEXTURE_2D, frame.texture);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &result.width);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &result.height);
    glBindTexture(GL_TEXTURE_2D, 0);
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, frame.texture, 0);
    constexpr int kInset = 8;
    auto at = [](int x, int y, Pixel& pixel) { glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data()); };
    at(kInset, kInset, result.bottomLeft);
    at(kWidth - kInset, kInset, result.bottomRight);
    at(kInset, kHeight - kInset, result.topLeft);
    at(kWidth - kInset, kHeight - kInset, result.topRight);
    at(kWidth / 2, kHeight / 2, result.centre);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    return result;
}

auto Isf(const std::string& id, const std::string& fixture, std::map<std::string, std::vector<float>> values = {}) -> VideoStep
{
    const std::string path = std::string(GV_TEST_FIXTURES_DIR) + "/isf/" + fixture;
    VideoStep step;
    step.isf = IsfStep{id, path, model::IsfFileAt(path).shader, std::move(values), 1};
    REQUIRE(step.isf->shader != nullptr);
    return step;
}

} // namespace

TEST_CASE("portrait canvas: a preset fills the whole 1080 x 1920 frame")
{
    REQUIRE_GL();
    TestLane lane(kWidth, kHeight);
    REQUIRE(lane.Prepare(1, kPresets + "red.milk", {}).ok);
    const auto frame = Read(lane.LastFrame(1));
    CHECK(frame.width == kWidth);
    CHECK(frame.height == kHeight);
    for (const auto& pixel : {frame.bottomLeft, frame.bottomRight, frame.topLeft, frame.topRight, frame.centre})
    {
        CHECK(pixel[0] > 200);
        CHECK(pixel[1] < 40);
    }
}

TEST_CASE("portrait canvas: a generator, an ISF filter and an effect span the frame edge to edge")
{
    REQUIRE_GL();
    TestLane lane(kWidth, kHeight);

    // The gradient (x in red, y in green), inverted, then an effect that leaves it as it is, drawn on top of a
    // black preset. Each corner of the tall frame gets its own corner of the gradient.
    VideoBranch branch;
    branch.layer = model::PresetLayer::OnTop;
    branch.steps.push_back(Isf("generator", "gradient.fs"));
    branch.steps.push_back(Isf("invert", "invert.fs", {{"amount", {1.0f}}}));
    branch.steps.push_back({{{model::NodeType::Contrast, 1.0f, 0.0f, false}}});
    LanePlan plan;
    plan.branches.push_back(branch);
    REQUIRE(lane.Prepare(1, kPresets + "feedback.milk", plan).ok);

    const auto frame = Read(lane.LastFrame(1));
    CHECK(frame.width == kWidth);
    CHECK(frame.height == kHeight);
    auto bright = [](std::uint8_t value) { return value > 215; };
    auto dark = [](std::uint8_t value) { return value < 40; };
    CHECK((bright(frame.bottomLeft[0]) && bright(frame.bottomLeft[1])));
    CHECK((dark(frame.bottomRight[0]) && bright(frame.bottomRight[1])));
    CHECK((bright(frame.topLeft[0]) && dark(frame.topLeft[1])));
    CHECK((dark(frame.topRight[0]) && dark(frame.topRight[1])));
    for (int channel : {0, 1})
    {
        CHECK(frame.centre[channel] > 110);
        CHECK(frame.centre[channel] < 150);
    }
}
