// Library shader tiles: an ISF file drawn small, as the thumbnail service does, then read back.

#include "gl/GlTestContext.hpp"
#include "thumbnails/ShaderPreview.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>

using gv::thumbnails::ShaderPreview;

namespace {

constexpr int kWidth = 160;
constexpr int kHeight = 90;

auto Fixture(const std::string& name) -> std::filesystem::path
{
    return std::filesystem::path(GV_TEST_FIXTURES_DIR) / "isf" / name;
}

/// Renders `preview` once into a fresh texture and reads it back as RGBA8.
auto Draw(ShaderPreview& preview) -> std::vector<std::uint8_t>
{
    const GLuint texture = gv::test::Texture(kWidth, kHeight, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);
    CHECK(preview.Render(fbo, 0.5) >= 0.0);
    std::vector<std::uint8_t> pixels(static_cast<size_t>(kWidth) * kHeight * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, kWidth, kHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);
    return pixels;
}

auto Lit(const std::vector<std::uint8_t>& pixels) -> int
{
    int lit = 0;
    for (size_t i = 0; i < pixels.size(); i += 4)
        lit += pixels[i] + pixels[i + 1] + pixels[i + 2] > 30 ? 1 : 0;
    return lit;
}

} // namespace

TEST_CASE("ShaderPreview: a generator tile renders a picture, opaque")
{
    REQUIRE_GL();
    ShaderPreview preview(Fixture("gradient.fs"), kWidth, kHeight);
    REQUIRE(preview.Ok());
    const auto pixels = Draw(preview);
    CHECK(Lit(pixels) > kWidth * kHeight / 2);
    CHECK(pixels[3] == 255);
}

TEST_CASE("ShaderPreview: a filter tile renders over the built-in test picture")
{
    REQUIRE_GL();
    ShaderPreview preview(Fixture("invert.fs"), kWidth, kHeight);
    REQUIRE(preview.Ok());
    const auto pixels = Draw(preview);
    const auto picture = gv::thumbnails::TestPicture(kWidth, kHeight);
    CHECK(Lit(pixels) > kWidth * kHeight / 4);
    // Its amount defaults to 0, so the test picture comes through as it is.
    for (const size_t i : {size_t{0}, pixels.size() / 2, pixels.size() - 4})
        CHECK(std::abs(pixels[i] - picture[i]) <= 2);
}

TEST_CASE("ShaderPreview: a shader that doesn't compile says why instead of drawing")
{
    REQUIRE_GL();
    const auto file = std::filesystem::temp_directory_path() / "gv_broken_preview.fs";
    std::ofstream(file) << "/*{ \"ISFVSN\": \"2\" }*/\nvoid main() { gl_FragColor = vec4(oops); }\n";
    ShaderPreview preview(file, kWidth, kHeight);
    CHECK_FALSE(preview.Ok());
    CHECK_FALSE(preview.Error().empty());
    std::filesystem::remove(file);

    ShaderPreview missing(Fixture("nope.fs"), kWidth, kHeight);
    CHECK_FALSE(missing.Ok());
    CHECK(missing.Error() == "The file can't be opened.");
}
