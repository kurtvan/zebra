// MilkDrop presets render at the frame time we give them (projectm_set_frame_time), not the wall clock.

#include "gl/TestLane.hpp"

#include "engine/PresetClock.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdlib>
#include <vector>

namespace {

using gv::test::kPresets;

constexpr int kSize = 64;
constexpr int kSampleRate = 44100;

/// Renders `clock.milk` stepped: `frames` frames `1 / fps` apart, each fed exactly its slice of a 220 Hz
/// stereo sine. Returns the last frame's pixels (RGBA, kSize square).
auto RenderStepped(int fps, int frames) -> std::vector<std::uint8_t>
{
    GLuint texture = gv::test::Texture(kSize, kSize, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

    projectm_handle instance = projectm_create();
    REQUIRE(instance != nullptr);
    projectm_set_window_size(instance, kSize, kSize);
    projectm_set_preset_locked(instance, true);
    projectm_load_preset_file(instance, (kPresets + "clock.milk").c_str(), false);

    const int samplesPerFrame = kSampleRate / fps;
    std::vector<float> pcm(static_cast<size_t>(samplesPerFrame) * 2);
    for (int frame = 0; frame < frames; ++frame)
    {
        for (int i = 0; i < samplesPerFrame; ++i)
        {
            const double t = static_cast<double>(frame * samplesPerFrame + i) / kSampleRate;
            const auto value = static_cast<float>(0.5 * std::sin(2.0 * M_PI * 220.0 * t));
            pcm[static_cast<size_t>(i) * 2] = value;
            pcm[static_cast<size_t>(i) * 2 + 1] = value;
        }
        projectm_pcm_add_float(instance, pcm.data(), static_cast<unsigned int>(samplesPerFrame), PROJECTM_STEREO);
        glViewport(0, 0, kSize, kSize);
        gv::engine::RenderPresetFrame(instance, fbo, static_cast<double>(frame + 1) / fps);
    }
    CHECK(projectm_get_last_frame_time(instance) == static_cast<double>(frames) / fps);

    std::vector<std::uint8_t> pixels(static_cast<size_t>(kSize) * kSize * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, kSize, kSize, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    projectm_destroy(instance);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);
    return pixels;
}

auto Red(const std::vector<std::uint8_t>& pixels, int x, int y) -> int
{
    return pixels[(static_cast<size_t>(y) * kSize + static_cast<size_t>(x)) * 4];
}

} // namespace

TEST_CASE("A preset stepped at 30 fps reaches the same time as at 60 fps", "[gl][preset-time]")
{
    REQUIRE_GL();
    SDL_GL_MakeCurrent(gv::test::Context().window, gv::test::Context().context);

    // One second either way, rendered much faster than real time: red is frac(time / 4) = 0.25.
    const auto thirty = RenderStepped(30, 30);
    const auto sixty = RenderStepped(60, 60);
    for (int y : {8, kSize / 2, kSize - 8})
    {
        for (int x : {8, kSize / 2, kSize - 8})
        {
            CHECK(std::abs(Red(thirty, x, y) - 64) <= 1);
            CHECK(Red(thirty, x, y) == Red(sixty, x, y));
        }
    }
}

TEST_CASE("The same preset, audio and frame times give the same pixels", "[gl][preset-time]")
{
    REQUIRE_GL();
    SDL_GL_MakeCurrent(gv::test::Context().window, gv::test::Context().context);

    const auto first = RenderStepped(30, 30);
    const auto second = RenderStepped(30, 30);
    CHECK(first == second);

    // The wave and its trails are drawn, so the match covers more than a flat colour.
    int green = 0;
    for (size_t i = 1; i < first.size(); i += 4)
        green = std::max<int>(green, first[i]);
    CHECK(green > 0);
}

TEST_CASE("A live lane renders presets at the wall clock through the frame time", "[gl][preset-time]")
{
    REQUIRE_GL();
    gv::test::TestLane test;
    test.Prepare(1, kPresets + "clock.milk", {});

    // Red moves a quarter of full red a second: 400 ms between frames shows as about 25 levels.
    const auto before = test.CentreOf(1);
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    const auto after = test.CentreOf(1);
    const int moved = (after[0] - before[0] + 256) % 256;
    CHECK(moved >= 18);
    CHECK(moved <= 40);
}
