// The example shaders in examples/isf: each loads, compiles and draws in the ISF node's renderer
// (src/isf/IsfBuffers.hpp), and the endless terrain's travel loops and carries on as it promises.

#include "gl/GlTestContext.hpp"
#include "isf/IsfBuffers.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace gv;

namespace {

using Pixels = std::vector<std::uint8_t>;
using Values = std::map<std::string, std::vector<float>>;

auto LoadExample(const std::string& name) -> isf::IsfShader
{
    std::ifstream file(std::string(GV_EXAMPLES_DIR) + "/isf/" + name);
    REQUIRE(file.good());
    std::stringstream text;
    text << file.rdbuf();
    auto parsed = isf::ParseIsf(text.str());
    REQUIRE(std::holds_alternative<isf::IsfShader>(parsed));
    auto shader = std::get<isf::IsfShader>(std::move(parsed));
    REQUIRE(isf::UnsupportedFeature(shader).empty());
    return shader;
}

/// An output texture of any size and its framebuffer.
struct Target
{
    Target(int w, int h) : width(w), height(h)
    {
        texture = test::Texture(width, height, {});
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    ~Target()
    {
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &texture);
    }
    Target(const Target&) = delete;
    auto operator=(const Target&) -> Target& = delete;

    [[nodiscard]] auto Read() const -> Pixels
    {
        Pixels bytes(static_cast<size_t>(width * height * 4));
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return bytes;
    }
    int width;
    int height;
    GLuint texture{0};
    GLuint fbo{0};
};

/// The mean difference per colour channel, 0..255.
auto MeanDifference(const Pixels& a, const Pixels& b) -> double
{
    double total = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        if (i % 4 != 3)
            total += std::abs(int(a[i]) - int(b[i]));
    return total / double(a.size() / 4 * 3);
}

/// Draws the terrain frame by frame, each frame moving `dt` seconds on, as an ISF node would.
struct Journey
{
    explicit Journey(int w, int h) : out(w, h)
    {
        REQUIRE(program.Ok());
    }
    auto Frame(float dt, int divisor = 1) -> void
    {
        isf::IsfClock clock;
        clock.timeDelta = dt;
        clock.time = time += dt;
        buffers.Render(program, {}, values, clock, out.fbo, out.width, out.height, divisor);
    }
    auto Frames(int count, float dt) -> Pixels
    {
        for (int i = 0; i < count; ++i)
            Frame(dt);
        return out.Read();
    }
    /// How much one more frame, `dt` seconds on, changes the picture.
    auto Step(float dt) -> double
    {
        const Pixels before = out.Read();
        return MeanDifference(before, Frames(1, dt));
    }
    isf::IsfShader shader{LoadExample("endless-terrain.fs")};
    isf::IsfProgram program{shader};
    isf::IsfBuffers buffers;
    Values values;
    Target out;
    float time{0.f};
};

// Speed 0.4 travels 1 unit a second; with dt = 0.25 each frame moves exactly a quarter unit.
constexpr float kDt = 0.25f;

} // namespace

TEST_CASE("the endless terrain example loads, compiles and draws a landscape: ground below, sky above, and no blank frame", "[gl]")
{
    REQUIRE_GL();
    Journey journey(96, 54);
    const Pixels frame = journey.Frames(4, kDt);
    // The sky (top row) and the ground (bottom row) differ, and the picture isn't one flat colour.
    const auto row = [&](int y) {
        double sum = 0.0;
        for (int x = 0; x < 96; ++x)
            for (int c = 0; c < 3; ++c)
                sum += frame[static_cast<size_t>((y * 96 + x) * 4 + c)];
        return sum / (96.0 * 3.0);
    };
    INFO("bottom " << row(0) << ", top " << row(53));
    CHECK(std::abs(row(0) - row(53)) > 10.0);
    int lo = 255;
    int hi = 0;
    int transparent = 0;
    for (size_t i = 0; i < frame.size(); ++i)
    {
        if (i % 4 == 3)
            transparent += frame[i] == 255 ? 0 : 1;
        else
        {
            lo = std::min<int>(lo, frame[i]);
            hi = std::max<int>(hi, frame[i]);
        }
    }
    CHECK(transparent == 0);
    CHECK(hi - lo > 60);
    CHECK(journey.buffers.BufferSize("travel") == std::pair{1, 1});
}

TEST_CASE("with a loop length, the terrain shows the same frame one loop further on, a different one half a loop on, and wraps without a jump", "[gl]")
{
    REQUIRE_GL();
    Journey journey(96, 54);
    journey.values["loopLength"] = {8.f}; // 8 units of travel at Speed 0.4
    const Pixels start = journey.Frames(6, kDt);
    const Pixels half = journey.Frames(16, kDt);  // 4 units on
    const Pixels whole = journey.Frames(16, kDt); // 8 units on: back where it started
    CHECK(MeanDifference(start, whole) < 0.5);
    CHECK(MeanDifference(start, half) > 5.0);

    // A small step across the wrap changes the picture about as much as one inside the loop.
    journey.Frames(25, kDt);                   // 7.75
    journey.Frames(1, 0.1f);                   // 7.85
    const double inside = journey.Step(0.05f); // 7.85 -> 7.9
    journey.Frames(1, 0.08f);                  // 7.98
    const double across = journey.Step(0.05f); // 7.98 -> 8.03, which is 0.03
    INFO("inside " << inside << ", across " << across);
    CHECK(across < 3.0 * inside + 1.0);
}

TEST_CASE("without a loop the terrain never repeats, and flies smoothly on across the precision tiles", "[gl]")
{
    REQUIRE_GL();
    Journey journey(96, 54);
    const Pixels start = journey.Frames(6, kDt);
    const Pixels later = journey.Frames(32, kDt); // 8 units on: new country
    CHECK(MeanDifference(start, later) > 5.0);

    // One small step inside a tile and one across into the next change the picture about as much.
    journey.Frames(217, kDt);          // 63.75 units in, just short of the next tile at 64
    journey.Frames(1, 0.1f);           // 63.85
    const double inside = journey.Step(0.05f); // 63.85 -> 63.9
    journey.Frames(1, 0.08f);          // 63.98
    const double across = journey.Step(0.05f); // 63.98 -> 64.03: into the next tile
    INFO("inside " << inside << ", across " << across);
    CHECK(across < 3.0 * inside + 1.0);
}

TEST_CASE("endless terrain frame times at 1920 x 1080, Full, half and quarter", "[.perf]")
{
    REQUIRE_GL();
    Journey journey(1920, 1080);
    for (const int divisor : {1, 2, 4})
    {
        journey.Frame(0.016f, divisor); // warm up
        glFinish();
        constexpr int kFrames = 30;
        const auto begin = std::chrono::steady_clock::now();
        for (int i = 0; i < kFrames; ++i)
            journey.Frame(1.f / 60.f, divisor);
        glFinish();
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count() / kFrames;
        std::cout << "divisor " << divisor << ": " << ms << " ms a frame (" << 1000.0 / ms << " fps)\n";
    }
}
