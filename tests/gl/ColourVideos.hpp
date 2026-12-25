// Videos of one colour each, and a render of a whole engine showing them: tests check what a scene
// mixes from several videos by the colours of its frames.
#pragma once

#include "engine/VideoRender.hpp"
#include "model/Graph.hpp"

#include <OpenGL/gl3.h>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace gv::test {

constexpr int kRenderWidth = 64;
constexpr int kRenderHeight = 36;
constexpr int kRenderFps = 30;

/// A pixel, 0 to 255 each.
struct Colour {
    int red{0};
    int green{0};
    int blue{0};
};

/// "Videos" of one colour each, named by it: "red", "green" and "blue". Any other has no frame.
class ColourVideos : public engine::VideoProvider
{
public:
    ColourVideos()
    {
        MakeTexture("red", {255, 0, 0, 255});
        MakeTexture("green", {0, 255, 0, 255});
        MakeTexture("blue", {0, 0, 255, 255});
    }

    ~ColourVideos() override
    {
        for (const auto& [name, texture] : m_textures)
            glDeleteTextures(1, &texture);
    }

    void BeginFrame(const engine::VideoNeeds& needs) override
    {
        mostOnScreen = std::max(mostOnScreen, needs.onScreen.size());
        lastOnScreen = needs.onScreen.size();
        mostUpcoming = std::max(mostUpcoming, needs.upcoming.size());
        mostNearby = std::max(mostNearby, needs.nearby.size());

        for (const model::VideoSource& source : needs.switchedTo)
            switchedTo.push_back(source.path);
    }

    auto FrameFor(const model::VideoSource& source) -> engine::VideoFrame override
    {
        const auto texture = m_textures.find(source.path);
        return {.texture = texture != m_textures.end() ? texture->second : 0};
    }

    size_t mostOnScreen{0};
    size_t lastOnScreen{0};
    size_t mostUpcoming{0};
    size_t mostNearby{0};
    std::vector<std::string> switchedTo; //!< In order.

private:
    void MakeTexture(const std::string& name, const std::array<std::uint8_t, 4>& colour)
    {
        GLuint& texture = m_textures[name];
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, colour.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        glFlush(); // the lanes' contexts read it
    }

    std::map<std::string, GLuint> m_textures;
};

/// A Video node of one of ColourVideos.
inline auto VideoNode(const std::string& path) -> model::Node
{
    model::VideoSourceParams params;
    params.source.path = path;
    return {.type = model::NodeType::VideoSource, .params = params};
}

/// A rendered frame.
struct RenderedFrame {
    std::vector<std::uint8_t> bgra;

    /// The pixel at this share of the width and height, from the top left.
    [[nodiscard]] auto At(double x, double y) const -> Colour
    {
        const auto column = static_cast<size_t>(x * kRenderWidth);
        const auto row = static_cast<size_t>(y * kRenderHeight);
        const size_t at = (row * kRenderWidth + column) * 4;
        return {bgra[at + 2], bgra[at + 1], bgra[at]};
    }
};

/// Every frame of `seconds` of `performance`, with `videos` (may be null).
inline auto RenderFrames(model::Performance performance,
                         engine::VideoProvider* videos,
                         double seconds) -> std::vector<RenderedFrame>
{
    std::vector<RenderedFrame> frames;
    const engine::RenderSettings settings{
        kRenderWidth, kRenderHeight, kRenderFps, seconds, 48000, 0, 1};
    const auto silence = [](const std::filesystem::path&) { return std::span<const float>(); };
    const auto keepFrame = [&](std::span<const std::uint8_t> bgra, long long) {
        frames.push_back({{bgra.begin(), bgra.end()}});
        return true;
    };
    const auto noSound = [](std::span<const float>, int64_t, bool) { return true; };

    engine::VideoRender render(settings, std::move(performance), silence, keepFrame, noSound);
    REQUIRE(render.Start(videos));

    while (render.RenderNextFrame()) {}

    CHECK(render.Error().empty());
    return frames;
}

} // namespace gv::test
