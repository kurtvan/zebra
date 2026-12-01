// A video's frame placed in the canvas (RectToTexture with a FramePlacement): a landscape video on a portrait
// canvas (a vertical phone) is fitted with bars above and below, or fills it by cropping the sides.
#include "gl/GlTestContext.hpp"

#include "io/macos/RectToTexture.hpp"

#include <array>

using namespace gv;
using namespace gv::test;

namespace {

// A 16:9 frame onto a 9:16 canvas, a tenth of 1080 x 1920. Fitted, the picture is 108 x 60.75, centred.
constexpr int kVideoWidth = 32;
constexpr int kVideoHeight = 18;
constexpr int kCanvasWidth = 108;
constexpr int kCanvasHeight = 192;

/// A rectangle texture, as CoreVideo hands frames out: left half red, right half blue.
auto VideoFrame() -> GLuint
{
    std::vector<std::uint8_t> pixels;
    for (int y = 0; y < kVideoHeight; ++y)
        for (int x = 0; x < kVideoWidth; ++x)
            for (const int value : {x < kVideoWidth / 2 ? 255 : 0, 0, x < kVideoWidth / 2 ? 0 : 255, 255})
                pixels.push_back(static_cast<std::uint8_t>(value));
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_RECTANGLE, texture);
    glTexImage2D(GL_TEXTURE_RECTANGLE, 0, GL_RGBA8, kVideoWidth, kVideoHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_RECTANGLE, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_RECTANGLE, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_RECTANGLE, 0);
    return texture;
}

struct Converted
{
    int width{0};
    int height{0};
    std::vector<std::uint8_t> rgba; //!< Bottom-up.

    auto At(int x, int y) const -> std::array<std::uint8_t, 3>
    {
        const auto i = (static_cast<size_t>(y) * width + x) * 4;
        return {rgba[i], rgba[i + 1], rgba[i + 2]};
    }
};

auto Convert(io::VideoFit fit) -> Converted
{
    const GLuint video = VideoFrame();
    io::RectToTexture converter;
    io::FramePlacement placement;
    placement.fit = fit;
    placement.width = kCanvasWidth;
    placement.height = kCanvasHeight;
    const GLuint texture = converter.Convert(video, kVideoWidth, kVideoHeight, false, placement);
    REQUIRE(texture != 0);

    Converted result;
    glBindTexture(GL_TEXTURE_2D, texture);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &result.width);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &result.height);
    result.rgba.resize(static_cast<size_t>(result.width) * result.height * 4);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, result.rgba.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    glDeleteTextures(1, &video);
    return result;
}

constexpr std::array<std::uint8_t, 3> kBlack{0, 0, 0};
constexpr std::array<std::uint8_t, 3> kRed{255, 0, 0};
constexpr std::array<std::uint8_t, 3> kBlue{0, 0, 255};

} // namespace

TEST_CASE("video fit: Fit puts a landscape video on a portrait canvas with bars above and below")
{
    REQUIRE_GL();
    const auto out = Convert(io::VideoFit::Fit);
    REQUIRE(out.width == kCanvasWidth);
    REQUIRE(out.height == kCanvasHeight);

    // The whole width is picture, red then blue; 60.75 rows of it, centred (rows 65.6 to 126.4).
    const int middle = kCanvasHeight / 2;
    CHECK(out.At(1, middle) == kRed);
    CHECK(out.At(kCanvasWidth - 2, middle) == kBlue);
    CHECK(out.At(1, 68) == kRed);
    CHECK(out.At(kCanvasWidth - 2, 124) == kBlue);
    // Bars above and below.
    for (const int y : {0, 30, 63, 128, 160, kCanvasHeight - 1})
    {
        INFO("row " << y);
        CHECK(out.At(1, y) == kBlack);
        CHECK(out.At(kCanvasWidth / 2, y) == kBlack);
        CHECK(out.At(kCanvasWidth - 2, y) == kBlack);
    }
}

TEST_CASE("video fit: Fill covers a portrait canvas, cropping the video's sides")
{
    REQUIRE_GL();
    const auto out = Convert(io::VideoFit::Fill);
    REQUIRE(out.width == kCanvasWidth);
    REQUIRE(out.height == kCanvasHeight);

    // No bars anywhere; only the middle of the video shows, so its split is in the middle of the canvas.
    for (const int y : {0, kCanvasHeight / 2, kCanvasHeight - 1})
    {
        INFO("row " << y);
        CHECK(out.At(0, y) == kRed);
        CHECK(out.At(kCanvasWidth / 2 - 2, y) == kRed);
        CHECK(out.At(kCanvasWidth / 2 + 2, y) == kBlue);
        CHECK(out.At(kCanvasWidth - 1, y) == kBlue);
    }
}
