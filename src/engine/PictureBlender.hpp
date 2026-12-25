// Draws a Blend node: its two pictures made into one, in a single pass, whatever its mode.
#pragma once

#include "engine/StepPictures.hpp"
#include "model/Graph.hpp"

#include <OpenGL/gl3.h>

namespace gv::engine {

/// See-through pictures: B covers A by its own alpha times the amount, so where B is cut away
/// (a gate, a colour key) A shows as it is. The mode mixes B's colour with A's only as far as A is
/// solid; where A is see-through too, B shows in its own colours. The result is as solid as the two
/// layers together: alpha = b + a * (1 - b). Crossfade has no layers: colours and alpha both go from
/// all A to all B, so at 1 B's holes are holes. Alpha is straight (not premultiplied) in and out.
///
/// One shader has every mode, so changing the mode or the amount never recompiles. A
/// switcher's fade between videos or other pictures is a Crossfade; between presets it isn't drawn
/// here (PictureMixer), as those are two lanes' finished frames, whose alpha means nothing.
///
/// Created, used and destroyed on one lane's thread with its context current.
class PictureBlender
{
public:
    PictureBlender();
    ~PictureBlender();

    PictureBlender(const PictureBlender&) = delete;
    auto operator=(const PictureBlender&) -> PictureBlender& = delete;

    /// One of the two pictures: a bottom-up texture. The default, no texture, is transparent black.
    struct Picture {
        GLuint texture{0};
        PictureAlpha alpha{PictureAlpha::SeeThrough};
    };

    /// Draws `a` and `b` blended by `settings` into all of `fbo` (`width` x `height`), replacing its
    /// contents. Leaves blending off and framebuffer 0 bound.
    void Draw(Picture a,
              Picture b,
              const model::BlendParams& settings,
              GLuint fbo,
              int width,
              int height);

private:
    GLuint m_vao{0};
    GLuint m_program{0};
    GLint m_readsALocation{-1};
    GLint m_readsBLocation{-1};
    GLint m_modeLocation{-1};
    GLint m_amountLocation{-1};
};

} // namespace gv::engine
