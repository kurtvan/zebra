// Decoding still images with stb_image, shrinking big ones, and placing them on the canvas.

#include "engine/ImageFile.hpp"

#include <algorithm>
#include <cmath>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_ONLY_TGA
#define STBI_ONLY_GIF
#define STBI_NO_STDIO_WARNINGS
#include <stb_image.h>

namespace gv::engine {

namespace {

constexpr int kChannels = 4;

/// The average of `image`'s pixels in columns x0..x1 and rows y0..y1 (ends excluded), into `out`.
void AverageBlock(const DecodedImage& image, int x0, int x1, int y0, int y1, std::uint8_t* out)
{
    unsigned sums[kChannels] = {};

    for (int y = y0; y < y1; ++y)
    {
        const std::uint8_t* row =
            image.pixels.data() + static_cast<size_t>(y) * image.width * kChannels;

        for (int x = x0; x < x1; ++x)
        {
            for (int c = 0; c < kChannels; ++c)
                sums[c] += row[x * kChannels + c];
        }
    }

    const unsigned count = static_cast<unsigned>((x1 - x0) * (y1 - y0));

    for (int c = 0; c < kChannels; ++c)
        out[c] = static_cast<std::uint8_t>((sums[c] + count / 2) / count);
}

/// The first and last-plus-one source index output index `i` of `size` covers, of `source`.
auto Span(int i, int size, int source) -> std::pair<int, int>
{
    const int first = static_cast<int>(static_cast<long long>(i) * source / size);
    const int end = static_cast<int>(static_cast<long long>(i + 1) * source / size);
    return {first, std::max(end, first + 1)};
}

} // namespace

auto DecodeImage(const std::filesystem::path& path, int maxSide) -> DecodedImage
{
    DecodedImage image;
    int channels = 0;
    stbi_uc* data = stbi_load(path.c_str(), &image.width, &image.height, &channels, kChannels);

    if (data == nullptr)
    {
        const bool exists = std::filesystem::exists(path);
        image.error = exists ? "can't read this image: " + std::string(stbi_failure_reason())
                             : "file not found";
        image.width = image.height = 0;
        return image;
    }

    const size_t bytes = static_cast<size_t>(image.width) * image.height * kChannels;
    image.pixels.assign(data, data + bytes);
    stbi_image_free(data);

    const int longest = std::max(image.width, image.height);

    if (longest <= maxSide)
        return image;

    const double scale = static_cast<double>(maxSide) / longest;
    const int width = std::max(1, static_cast<int>(std::lround(image.width * scale)));
    const int height = std::max(1, static_cast<int>(std::lround(image.height * scale)));
    return ShrinkImage(image, width, height);
}

auto ShrinkImage(const DecodedImage& image, int width, int height) -> DecodedImage
{
    DecodedImage shrunk;
    shrunk.width = width;
    shrunk.height = height;
    shrunk.pixels.resize(static_cast<size_t>(width) * height * kChannels);

    for (int y = 0; y < height; ++y)
    {
        const auto [y0, y1] = Span(y, height, image.height);

        for (int x = 0; x < width; ++x)
        {
            const auto [x0, x1] = Span(x, width, image.width);
            std::uint8_t* out =
                shrunk.pixels.data() + (static_cast<size_t>(y) * width + x) * kChannels;
            AverageBlock(image, x0, x1, y0, y1, out);
        }
    }

    return shrunk;
}

auto PlaceImage(model::VideoFit fit,
                int imageWidth,
                int imageHeight,
                int canvasWidth,
                int canvasHeight) -> ImagePlacement
{
    const bool sized = imageWidth > 0 && imageHeight > 0 && canvasWidth > 0 && canvasHeight > 0;

    if (!sized || fit == model::VideoFit::Stretch)
        return {};

    // The canvas's shape over the image's: under 1, the image is wider than the canvas.
    const float ratio = (static_cast<float>(canvasWidth) / static_cast<float>(canvasHeight)) /
                        (static_cast<float>(imageWidth) / static_cast<float>(imageHeight));
    const bool imageWider = ratio < 1.0f;
    const bool cropsSides = (fit == model::VideoFit::Fill) == imageWider;

    ImagePlacement placement;

    if (cropsSides)
        placement.scaleX = ratio; // Fill crops a wide image's sides; Fit bars a tall one's
    else
        placement.scaleY =
            1.0f / ratio; // Fill crops a tall image's top and bottom; Fit bars a wide one's

    placement.offsetX = (1.0f - placement.scaleX) * 0.5f;
    placement.offsetY = (1.0f - placement.scaleY) * 0.5f;
    return placement;
}

} // namespace gv::engine
