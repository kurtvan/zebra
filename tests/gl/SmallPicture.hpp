#pragma once

// Small pictures made in a test, drawn by one of the engine's passes and read back, pixel by pixel.

#include "engine/TargetStack.hpp"
#include "gl/TestLane.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace gv::test {

using Rgba = std::array<std::uint8_t, 4>;

inline constexpr Rgba kClear{0, 0, 0, 0};
inline constexpr Rgba kRed{255, 0, 0, 255};
inline constexpr Rgba kGreen{0, 255, 0, 255};
inline constexpr Rgba kBlue{0, 0, 255, 255};
inline constexpr Rgba kWhite{255, 255, 255, 255};

/// A picture, bottom row first.
struct Picture {
    int width{0};
    int height{0};
    std::vector<Rgba> pixels;

    auto Pixel(int x, int y) const -> Rgba
    {
        return pixels.at(static_cast<size_t>(y * width + x));
    }

    /// The pixel at `x`, `y`, 0..1 from the bottom left.
    auto At(float x, float y) const -> Rgba
    {
        return Pixel(static_cast<int>(x * static_cast<float>(width)),
                     static_cast<int>(y * static_cast<float>(height)));
    }

    auto operator==(const Picture&) const -> bool = default;
};

inline auto MakePicture(int width, int height, const std::function<Rgba(int, int)>& colourAt)
    -> Picture
{
    Picture picture{width, height, {}};

    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
            picture.pixels.push_back(colourAt(x, y));
    }

    return picture;
}

/// Its quarters: red bottom left, green bottom right, blue top left, white top right.
inline auto Quarters(int width = 160, int height = 90) -> Picture
{
    return MakePicture(width, height, [=](int x, int y) {
        const bool right = x >= width / 2;
        const bool top = y >= height / 2;

        if (top)
            return right ? kWhite : kBlue;

        return right ? kGreen : kRed;
    });
}

/// What `draw` makes of `picture`, given its texture and a framebuffer of the same size.
inline auto DrawnFrom(const Picture& picture,
                      const std::function<void(GLuint texture, GLuint fbo)>& draw) -> Picture
{
    std::vector<std::uint8_t> bytes;

    for (const Rgba& pixel : picture.pixels)
        bytes.insert(bytes.end(), pixel.begin(), pixel.end());

    engine::TargetStack targets;
    const engine::RenderTarget target = targets.Take(picture.width, picture.height);
    const GLuint texture = Texture(picture.width, picture.height, bytes);
    draw(texture, target.fbo);
    glDeleteTextures(1, &texture);

    Picture drawn = picture;
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    glReadPixels(0, 0, picture.width, picture.height, GL_RGBA, GL_UNSIGNED_BYTE,
                 drawn.pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return drawn;
}

} // namespace gv::test
