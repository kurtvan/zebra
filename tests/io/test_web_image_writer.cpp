// Pictures in a web export (io/WebImageWriter.hpp, model/WebImage.hpp): the size rule, a big
// opaque picture shrunk to a JPEG, a see-through one kept as PNG, a tiny one kept as it was.

#include "io/WebImageWriter.hpp"

#include <catch2/catch_test_macros.hpp>

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#include <unistd.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

using namespace gv::model;

namespace {

const std::filesystem::path kFixtures = GV_TEST_FIXTURES_DIR;

/// A fresh folder of this process's own in the temp folder, removed when the test ends. (Tests run
/// side by side, and several builds do too.)
struct ScratchFolder {
    explicit ScratchFolder(const char* name)
        : path(std::filesystem::temp_directory_path() /
               (std::string(name) + "-" + std::to_string(getpid())))
    {
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
    }
    ~ScratchFolder()
    {
        std::filesystem::remove_all(path);
    }
    std::filesystem::path path;
};

/// A pseudo-random byte per pixel.
auto Grain(int x, int y) -> std::uint8_t
{
    std::uint32_t hash =
        static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u;
    hash = (hash ^ (hash >> 13)) * 1274126177u;
    return static_cast<std::uint8_t>(hash >> 24);
}

/// A `width` x `height` PNG of gradients with grain, like a photo (which PNG stores poorly),
/// see-through on its left half if `seeThrough`.
void WriteTestPng(const std::filesystem::path& file, int width, int height, bool seeThrough)
{
    std::vector<std::uint8_t> rgba(static_cast<size_t>(width) * height * 4);
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            auto* pixel = &rgba[(static_cast<size_t>(y) * width + x) * 4];
            pixel[0] = static_cast<std::uint8_t>(x * 255 / width);
            pixel[1] = static_cast<std::uint8_t>(y * 255 / height);
            pixel[2] = Grain(x, y);
            pixel[3] = seeThrough && x < width / 2 ? 128 : 255;
        }
    }
    stbi_write_png(file.c_str(), width, height, 4, rgba.data(), width * 4);
}

} // namespace

TEST_CASE("A web picture's longest side shrinks to 1920 px, keeping its shape, never enlarged")
{
    CHECK(FitWebImageSize({4000, 3000}) == ImageSize{1920, 1440});
    CHECK(FitWebImageSize({3000, 4000}) == ImageSize{1440, 1920});
    CHECK(FitWebImageSize({1920, 1080}) == ImageSize{1920, 1080});
    CHECK(FitWebImageSize({800, 600}) == ImageSize{800, 600});
    CHECK(FitWebImageSize({100000, 10}) == ImageSize{1920, 1});

    CHECK(IsStillImage("media/images/Photo.JPG"));
    CHECK(IsStillImage("a.heic"));
    CHECK(!IsStillImage("a.gif"));
    CHECK(!IsStillImage("a.mp4"));
}

TEST_CASE("A big opaque picture becomes a smaller JPEG, a see-through one stays PNG")
{
    ScratchFolder folder("gv-web-image-writer");
    const auto opaque = folder.path / "opaque.png";
    const auto seeThrough = folder.path / "see-through.png";
    WriteTestPng(opaque, 2400, 1600, false);
    WriteTestPng(seeThrough, 2400, 1600, true);
    const auto out = folder.path / "out";

    const auto photo = gv::io::WriteWebImage(opaque, out, "media/images/opaque.png");
    REQUIRE(photo.failure.empty());
    CHECK(photo.to == "media/images/opaque.jpg");
    CHECK(std::filesystem::file_size(out / photo.to) < std::filesystem::file_size(opaque));
    CHECK(!std::filesystem::exists(out / "media/images/opaque.png"));

    const auto overlay = gv::io::WriteWebImage(seeThrough, out, "media/images/see-through.png");
    REQUIRE(overlay.failure.empty());
    CHECK(overlay.to == "media/images/see-through.png");
}

TEST_CASE("A picture already smaller than its shrunk copy is copied as it was")
{
    ScratchFolder folder("gv-web-image-tiny");
    const auto tiny = kFixtures / "images/quadrants.png";

    const auto written = gv::io::WriteWebImage(tiny, folder.path, "media/images/quadrants.png");

    REQUIRE(written.failure.empty());
    CHECK(written.to == "media/images/quadrants.png");
    CHECK(std::filesystem::file_size(folder.path / written.to) == std::filesystem::file_size(tiny));
}

TEST_CASE("A picture browsers can't show that can't be converted fails, not copied as it is")
{
    ScratchFolder folder("gv-web-image-broken");
    const auto broken = folder.path / "broken.heic";
    std::ofstream(broken) << "not a picture";

    const auto written = gv::io::WriteWebImage(broken, folder.path / "out", "media/images/b.heic");

    CHECK(written.failure.find("Could not convert") == 0);
    CHECK(!std::filesystem::exists(folder.path / "out/media/images/b.heic"));
}
