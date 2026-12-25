// How finished frames reach the output window (engine/FinishedFrames.hpp): the newest one is
// taken, a frame being shown is never drawn over, and neither side waits for the other.

#include "GlTestContext.hpp"

#include "engine/FinishedFrames.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <vector>

using gv::engine::FinishedFrame;
using gv::engine::FinishedFrames;
using namespace std::chrono_literals;

namespace {

constexpr auto kPatience = 1s; //!< Plenty for the GPU to finish a small copy.

/// A `size` x `size` picture whose red is `red`, for engine tick `red`.
auto Picture(std::uint8_t red, int size = 4) -> FinishedFrame
{
    std::vector<std::uint8_t> pixels;
    for (int i = 0; i < size * size; ++i)
        pixels.insert(pixels.end(), {red, 0, 0, 255});

    return {gv::test::Texture(size, size, pixels), size, size, red};
}

/// Publishes the picture, then deletes the original: only the copy may be shown.
void Publish(FinishedFrames& frames, const FinishedFrame& picture)
{
    frames.Publish(picture);
    glDeleteTextures(1, &picture.texture);
}

auto RedOf(const FinishedFrame& frame) -> int
{
    std::vector<std::uint8_t> pixels(static_cast<size_t>(frame.width * frame.height) * 4);
    glBindTexture(GL_TEXTURE_2D, frame.texture);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return pixels.back() == 255 ? pixels[pixels.size() - 4] : -1;
}

} // namespace

TEST_CASE("the output takes the newest finished frame, once")
{
    REQUIRE_GL();
    FinishedFrames frames;

    CHECK_FALSE(frames.Take(0ms));

    Publish(frames, Picture(10));
    Publish(frames, Picture(20));
    const auto taken = frames.Take(kPatience);

    REQUIRE(taken);
    CHECK(taken->tick == 20);
    CHECK(RedOf(*taken) == 20);
    CHECK_FALSE(frames.Take(1ms)); // nothing newer: it goes on showing what it has

    frames.DeleteTextures();
}

TEST_CASE("a frame being shown stays untouched however many newer ones are finished")
{
    REQUIRE_GL();
    FinishedFrames frames;
    Publish(frames, Picture(10));
    const auto shown = frames.Take(kPatience);
    REQUIRE(shown);
    frames.FenceTaken();

    for (std::uint8_t red = 20; red < 30; ++red)
        Publish(frames, Picture(red));

    CHECK(RedOf(*shown) == 10);

    const auto next = frames.Take(kPatience);
    REQUIRE(next);
    CHECK(RedOf(*next) == 29);

    frames.DeleteTextures();
}

TEST_CASE("frames of another size, as after a canvas change, are handed over whole")
{
    REQUIRE_GL();
    FinishedFrames frames;

    for (const int size : {4, 16, 8})
    {
        Publish(frames, Picture(static_cast<std::uint8_t>(size), size));
        const auto taken = frames.Take(kPatience);

        REQUIRE(taken);
        CHECK(taken->width == size);
        CHECK(RedOf(*taken) == size);
    }

    frames.DeleteTextures();
}
