// Mixes two pictures into one: how a switcher's fade is drawn. Where they're drawn differs (two
// presets on two lanes, or two pictures on one), the mixing doesn't.
#pragma once

#include <OpenGL/gl3.h>

namespace gv::engine {

/// Created, used and destroyed on one thread with its context current.
class PictureMixer
{
public:
    PictureMixer();
    ~PictureMixer();

    PictureMixer(const PictureMixer&) = delete;
    auto operator=(const PictureMixer&) -> PictureMixer& = delete;

    /// Draws `from` and `to`, bottom-up textures, into all of `fbo` (`width` x `height`): `amount` of
    /// `to` (0 to 1) and the rest `from`. Leaves framebuffer 0 bound. `seeThrough`: their alpha is how
    /// opaque they are (not multiplied into the colour), so a see-through part doesn't tint the mix.
    void Mix(GLuint from,
             GLuint to,
             float amount,
             GLuint fbo,
             int width,
             int height,
             bool seeThrough = false);

private:
    GLuint m_vao{0};
    GLuint m_program{0};
    GLint m_amountLocation{-1};
    GLint m_seeThroughLocation{-1};
};

} // namespace gv::engine
