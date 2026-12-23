#pragma once

// Still images for Image nodes: decoding a file (stb_image) into RGBA pixels no bigger than a
// cap, and where the picture lands on the canvas for each fit. Pure: no GL. ImageTextures
// uploads what this decodes.

#include "model/Graph.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace gv::engine {

/// The longest side an image is kept at: a bigger photo is shrunk to it when decoded, so a
/// 24-megapixel picture costs 64 MB of GPU memory at most.
constexpr int kMaxImageSide = 4096;

/// An image's pixels, or why there are none.
struct DecodedImage {
    int width{0};
    int height{0};
    std::vector<std::uint8_t> pixels; //!< RGBA, 8 bits each, straight alpha, top row first.
    std::string error;                //!< Not empty: the file couldn't be read, in plain words.

    auto Ok() const -> bool
    {
        return error.empty() && width > 0 && height > 0;
    }
};

/// Reads a JPEG, PNG, BMP, TGA or GIF (its first frame) at `path`, shrunk to fit `maxSide` on
/// its longest side if it's bigger, keeping its shape.
auto DecodeImage(const std::filesystem::path& path, int maxSide = kMaxImageSide) -> DecodedImage;

/// `image` shrunk to `width` x `height` (each no bigger than the image's), each pixel the average
/// of the pixels it covers.
auto ShrinkImage(const DecodedImage& image, int width, int height) -> DecodedImage;

/// Where an image is read from for each point of the canvas: imageUv = canvasUv * scale + offset,
/// both 0..1 bottom-left first. Points mapping outside 0..1 are outside the picture (Fit's bars).
struct ImagePlacement {
    float scaleX{1.0f};
    float scaleY{1.0f};
    float offsetX{0.0f};
    float offsetY{0.0f};

    auto operator==(const ImagePlacement&) const -> bool = default;
};

/// How a `imageWidth` x `imageHeight` picture meets a `canvasWidth` x `canvasHeight` canvas with
/// `fit`: Fill crops the edges that stick out, Fit leaves bars, Stretch fills it as it is.
auto PlaceImage(model::VideoFit fit,
                int imageWidth,
                int imageHeight,
                int canvasWidth,
                int canvasHeight) -> ImagePlacement;

} // namespace gv::engine
