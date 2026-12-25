// Draws a Place picture node: its input as a rectangle on the frame, see-through all round it, in one
// pass. Where the rectangle goes: model/PicturePlacement.
#pragma once

#include "engine/StepPictures.hpp"
#include "model/Graph.hpp"

#include <OpenGL/gl3.h>

namespace gv::engine {

/// Its edges are soft by a pixel, whatever the turn. Each pixel averages what it covers of the
/// picture, so a scaled-down one doesn't shimmer as it moves. Alpha is straight in and out; colours
/// are averaged by how solid they are, so a cut-out's edges don't darken.
///
/// Settings are uniforms: moving one never recompiles.
///
/// Created, used and destroyed on one lane's thread with its context current.
class PicturePlacer
{
public:
    PicturePlacer();
    ~PicturePlacer();

    PicturePlacer(const PicturePlacer&) = delete;
    auto operator=(const PicturePlacer&) -> PicturePlacer& = delete;

    /// Draws `picture` (a bottom-up texture that fills the frame) placed by `settings` into all of
    /// `fbo` (`width` x `height`), replacing its contents. The default settings copy it exactly.
    /// Leaves blending off and framebuffer 0 bound.
    void Draw(GLuint picture,
              PictureAlpha alpha,
              const model::PlacePictureParams& settings,
              GLuint fbo,
              int width,
              int height);

private:
    /// Sets the uniforms that say where the picture goes on a `width` x `height` frame.
    void PlaceOnFrame(const model::PlacePictureParams& settings, int width, int height);

    GLuint m_vao{0};
    GLuint m_program{0};
    GLint m_opaqueLocation{-1};
    GLint m_asItIsLocation{-1};
    GLint m_partLocation{-1};
    GLint m_middleLocation{-1};
    GLint m_sizeLocation{-1};
    GLint m_turnLocation{-1};
};

} // namespace gv::engine
