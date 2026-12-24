// Mixing two pictures into one (engine/PictureMixer).

#include "gl/GlTestContext.hpp"

#include "engine/PictureMixer.hpp"

#include <array>

using namespace gv;

namespace {

using Pixel = std::array<std::uint8_t, 4>;

/// One pixel of `from` and `to`, each of one colour, mixed.
auto Mixed(const Pixel& from, const Pixel& to, float amount, bool seeThrough = false) -> Pixel
{
    const GLuint fromTexture = test::Texture(1, 1, {from.begin(), from.end()});
    const GLuint toTexture = test::Texture(1, 1, {to.begin(), to.end()});
    const GLuint target = test::Texture(4, 4, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);

    engine::PictureMixer mixer;
    mixer.Mix(fromTexture, toTexture, amount, fbo, 4, 4, seeThrough);

    Pixel pixel{};
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels(3, 3, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);

    for (const GLuint texture : {fromTexture, toTexture, target})
        glDeleteTextures(1, &texture);

    return pixel;
}

} // namespace

TEST_CASE("the picture mixer takes that much of each picture", "[gl]")
{
    REQUIRE_GL();
    constexpr Pixel kFrom{200, 0, 100, 255};
    constexpr Pixel kTo{0, 100, 100, 255};

    CHECK(Mixed(kFrom, kTo, 0.f) == kFrom);
    CHECK(Mixed(kFrom, kTo, 0.25f) == Pixel{150, 25, 100, 255});
    CHECK(Mixed(kFrom, kTo, 1.f) == kTo);
}

TEST_CASE("the picture mixer keeps a picture's colour as it fades over a transparent one", "[gl]")
{
    REQUIRE_GL();
    constexpr Pixel kRed{255, 0, 0, 255};
    constexpr Pixel kNothing{0, 0, 0, 0};
    const Pixel mixed = Mixed(kRed, kNothing, 0.6f, true);

    CHECK(mixed == Pixel{255, 0, 0, 102}); // red, not dark red
}
