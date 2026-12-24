// The shaders shipped with the app (assets/shaders/) draw what their descriptions promise, in the
// ISF node's renderer: Place Image puts the picture at a corner, Screen Blend lightens only.

#include "gl/GlTestContext.hpp"
#include "isf/IsfBuffers.hpp"

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <sstream>

using namespace gv;

namespace {

using Values = std::map<std::string, std::vector<float>>;
using Images = std::map<std::string, GLuint>;

auto LoadShipped(const std::string& name) -> isf::IsfShader
{
    std::ifstream file(std::string(GV_BUILTIN_SHADERS_DIR) + "/" + name);
    std::stringstream text;
    text << file.rdbuf();
    auto parsed = isf::ParseIsf(text.str());
    REQUIRE(std::holds_alternative<isf::IsfShader>(parsed));
    return std::get<isf::IsfShader>(std::move(parsed));
}

/// A 4 x 4 picture of one grey level.
auto GreyPicture(std::uint8_t level) -> GLuint
{
    std::vector<std::uint8_t> pixels;
    for (int i = 0; i < 16; ++i)
        pixels.insert(pixels.end(), {level, level, level, 255});
    return test::Texture(4, 4, pixels);
}

/// Draws `name` at width x height and returns the red channel of every pixel, bottom row first.
auto DrawShipped(const std::string& name,
                 const Images& images,
                 const Values& values,
                 int width,
                 int height) -> std::vector<std::uint8_t>
{
    auto shader = LoadShipped(name);
    isf::IsfProgram program(shader);
    REQUIRE(program.Ok());

    const GLuint texture = test::Texture(width, height, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

    isf::IsfBuffers buffers;
    buffers.Render(program, images, values, {}, fbo, width, height);

    std::vector<std::uint8_t> rgba(static_cast<size_t>(width * height * 4));
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);

    std::vector<std::uint8_t> red;
    for (size_t i = 0; i < rgba.size(); i += 4)
        red.push_back(rgba[i]);
    return red;
}

} // namespace

TEST_CASE("Place Image puts the picture at the bottom right, sized and spaced by the frame's width",
          "[gl]")
{
    REQUIRE_GL();
    const GLuint white = GreyPicture(255);

    // A square picture 0.4 of a 100 x 50 frame wide, 4 px in: columns 56-95, rows 4-43.
    const auto red = DrawShipped("Place Image.fs", {{"inputImage", white}}, {}, 100, 50);
    const auto at = [&](int x, int y) { return red[static_cast<size_t>(y * 100 + x)]; };

    CHECK(at(75, 24) == 255);
    CHECK(at(57, 5) == 255);
    CHECK(at(10, 24) == 0); // left of it
    CHECK(at(75, 47) == 0); // above it
    CHECK(at(98, 24) == 0); // in the side margin
    glDeleteTextures(1, &white);
}

TEST_CASE(
    "Screen Blend lightens with the blend's bright parts, leaves black alone, and fades by Amount",
    "[gl]")
{
    REQUIRE_GL();
    const GLuint grey = GreyPicture(128);
    const GLuint black = GreyPicture(0);
    const GLuint white = GreyPicture(255);

    const auto screen = [&](GLuint blend, float amount) {
        const Images images{{"inputImage", grey}, {"blendImage", blend}};
        return int(DrawShipped("Screen Blend.fs", images, {{"amount", {amount}}}, 8, 8)[27]);
    };

    CHECK(std::abs(screen(black, 1.f) - 128) <= 1);
    CHECK(screen(white, 1.f) == 255);
    CHECK(std::abs(screen(white, 0.f) - 128) <= 1);
    CHECK(std::abs(screen(grey, 1.f) - 192) <= 2); // 1 - 0.5 * 0.5
    for (const GLuint picture : {grey, black, white})
        glDeleteTextures(1, &picture);
}
