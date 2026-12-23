// Still images for Image nodes (engine/ImageFile): decoding the fixtures, shrinking big ones, a
// missing or unreadable file, and where a picture lands on the canvas for each fit.

#include "engine/ImageFile.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdlib>
#include <fstream>

using namespace gv;
using engine::ImagePlacement;
using model::VideoFit;

namespace {

const std::filesystem::path kImages = std::filesystem::path(GV_TEST_FIXTURES_DIR) / "images";

using Rgba = std::array<int, 4>;

auto PixelAt(const engine::DecodedImage& image, int x, int y) -> Rgba
{
    const size_t at = (static_cast<size_t>(y) * image.width + x) * 4;
    const auto& p = image.pixels;
    return {p[at], p[at + 1], p[at + 2], p[at + 3]};
}

/// Within `tolerance` of `want` in every channel (a JPEG's colours are close, not exact).
auto Near(const Rgba& got, const Rgba& want, int tolerance) -> bool
{
    for (size_t c = 0; c < 4; ++c)
    {
        if (std::abs(got[c] - want[c]) > tolerance)
            return false;
    }
    return true;
}

constexpr Rgba kRed{255, 0, 0, 255};
constexpr Rgba kGreen{0, 255, 0, 255};
constexpr Rgba kBlue{0, 0, 255, 255};
constexpr Rgba kWhite{255, 255, 255, 255};

/// The fixtures' four quadrants, top row first: red, green; blue, white.
void CheckQuadrants(const engine::DecodedImage& image, int tolerance)
{
    const int right = image.width - 1;
    const int bottom = image.height - 1;
    CHECK(Near(PixelAt(image, 0, 0), kRed, tolerance));
    CHECK(Near(PixelAt(image, right, 0), kGreen, tolerance));
    CHECK(Near(PixelAt(image, 0, bottom), kBlue, tolerance));
    CHECK(Near(PixelAt(image, right, bottom), kWhite, tolerance));
}

} // namespace

TEST_CASE("image file: a PNG decodes to its pixels, top row first", "[image]")
{
    const auto image = engine::DecodeImage(kImages / "quadrants.png");
    REQUIRE(image.Ok());
    CHECK(image.width == 8);
    CHECK(image.height == 4);
    CHECK(image.pixels.size() == 8u * 4u * 4u);
    CheckQuadrants(image, 0);
}

TEST_CASE("image file: a JPEG decodes to its pixels, near enough", "[image]")
{
    const auto image = engine::DecodeImage(kImages / "quadrants.jpg");
    REQUIRE(image.Ok());
    CHECK(image.width == 16);
    CHECK(image.height == 16);
    CheckQuadrants(image, 24);
}

TEST_CASE("image file: a picture bigger than the cap shrinks to it, keeping its shape", "[image]")
{
    const auto image = engine::DecodeImage(kImages / "quadrants.png", 4);
    REQUIRE(image.Ok());
    CHECK(image.width == 4);
    CHECK(image.height == 2);
    CheckQuadrants(image, 0);

    // A pixel covering two colours is their average.
    engine::DecodedImage stripes;
    stripes.width = 2;
    stripes.height = 1;
    stripes.pixels = {255, 0, 0, 255, 0, 0, 255, 255};
    const auto shrunk = engine::ShrinkImage(stripes, 1, 1);
    CHECK(PixelAt(shrunk, 0, 0) == Rgba{128, 0, 128, 255});
}

TEST_CASE("image file: a missing or unreadable file says why, with no pixels", "[image]")
{
    const auto missing = engine::DecodeImage(kImages / "not-there.png");
    CHECK_FALSE(missing.Ok());
    CHECK(missing.error == "file not found");
    CHECK(missing.pixels.empty());

    const auto folder = std::filesystem::temp_directory_path() / "gv-image-file-test";
    std::filesystem::create_directories(folder);
    const auto notAnImage = folder / "notes.png";
    std::ofstream(notAnImage) << "not a picture";
    const auto unreadable = engine::DecodeImage(notAnImage);
    CHECK_FALSE(unreadable.Ok());
    CHECK(unreadable.error.starts_with("can't read this image"));
    std::filesystem::remove_all(folder);
}

TEST_CASE("image file: Fill crops, Fit leaves bars, Stretch fills the canvas as it is", "[image]")
{
    // A wide picture (2:1) on a square canvas.
    CHECK(engine::PlaceImage(VideoFit::Fill, 200, 100, 100, 100) ==
          ImagePlacement{0.5f, 1.0f, 0.25f, 0.0f});
    CHECK(engine::PlaceImage(VideoFit::Fit, 200, 100, 100, 100) ==
          ImagePlacement{1.0f, 2.0f, 0.0f, -0.5f});
    // A tall one (1:2).
    CHECK(engine::PlaceImage(VideoFit::Fill, 100, 200, 100, 100) ==
          ImagePlacement{1.0f, 0.5f, 0.0f, 0.25f});
    CHECK(engine::PlaceImage(VideoFit::Fit, 100, 200, 100, 100) ==
          ImagePlacement{2.0f, 1.0f, -0.5f, 0.0f});
    // Stretch, the same shape, or no size yet: as it is.
    CHECK(engine::PlaceImage(VideoFit::Stretch, 200, 100, 100, 100) == ImagePlacement{});
    CHECK(engine::PlaceImage(VideoFit::Fill, 160, 90, 1920, 1080) == ImagePlacement{});
    CHECK(engine::PlaceImage(VideoFit::Fit, 0, 0, 1920, 1080) == ImagePlacement{});
}
