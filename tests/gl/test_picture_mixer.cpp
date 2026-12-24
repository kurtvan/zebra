// Mixing two pictures into one (engine/PictureMixer).

#include "gl/GlTestContext.hpp"

#include "engine/PictureMixer.hpp"

#include <array>

using namespace gv;

TEST_CASE("the picture mixer takes that much of each picture", "[gl]")
{
    REQUIRE_GL();
    const GLuint from = test::Texture(1, 1, {200, 0, 100, 255});
    const GLuint to = test::Texture(1, 1, {0, 100, 100, 255});
    const GLuint target = test::Texture(4, 4, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);

    const auto mixed = [&](float amount) {
        engine::PictureMixer mixer;
        mixer.Mix(from, to, amount, fbo, 4, 4);
        std::array<std::uint8_t, 4> pixel{};
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glReadPixels(3, 3, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return pixel;
    };

    CHECK(mixed(0.f) == std::array<std::uint8_t, 4>{200, 0, 100, 255});
    CHECK(mixed(0.25f) == std::array<std::uint8_t, 4>{150, 25, 100, 255});
    CHECK(mixed(1.f) == std::array<std::uint8_t, 4>{0, 100, 100, 255});

    glDeleteFramebuffers(1, &fbo);

    for (const GLuint texture : {from, to, target})
        glDeleteTextures(1, &texture);
}
