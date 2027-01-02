// Draws a Push picture node: every pixel takes its colour from somewhere else on the picture, as
// far away as its two fields say there. Lanes compile a shader per pair of fields (LaneShaders),
// never while they render a tick.
#pragma once

#include "engine/RenderPlan.hpp"
#include "engine/StepPictures.hpp"

#include <OpenGL/gl3.h>

#include <map>
#include <memory>
#include <string>

namespace gv::engine {

/// GLSL for `vec2 gvPushAt(vec3 p)`: how hard the picture is pushed right and up at field point
/// `p`. A direction with no field is `uNumbers.x` or `.y`, the node's slider. The text depends only
/// on the fields' recipes, so moving a setting never changes it. It needs field::Prelude() before
/// it.
auto PushGlsl(const std::optional<PushField>& sideways, const std::optional<PushField>& up)
    -> std::string;

/// One PushStep::function linked into a shader. Alpha is straight in and out; colours are mixed by
/// how solid they are, so nothing bleeds out of the see-through parts. GLSL ES 3.00 but for its
/// first line (WebGL 2).
///
/// Created, used and destroyed on one lane's thread with its context current.
class PicturePushShader
{
public:
    explicit PicturePushShader(const std::string& function);
    ~PicturePushShader();

    PicturePushShader(const PicturePushShader&) = delete;
    auto operator=(const PicturePushShader&) -> PicturePushShader& = delete;

    auto Ok() const -> bool
    {
        return m_program != 0;
    }

    /// The compiler's words; empty when it linked.
    auto Error() const -> const std::string&
    {
        return m_error;
    }

    /// Draws `picture` (a bottom-up texture that fills the frame) pushed as `push` says into all of
    /// `fbo` (`width` x `height`), replacing its contents. Where nothing pushes, it's copied
    /// exactly. Leaves blending off and framebuffer 0 bound.
    void Draw(GLuint picture,
              PictureAlpha alpha,
              const PushStep& push,
              GLuint fbo,
              int width,
              int height) const;

private:
    void SetUniforms(const PushStep& push, PictureAlpha alpha, int width, int height) const;
    /// Sets `field`'s settings' numbers; nothing for a direction with no field.
    static void SetFieldNumbers(GLint location, const std::optional<PushField>& field);

    GLuint m_vao{0};
    GLuint m_program{0};
    std::string m_error;
    GLint m_opaque{-1}, m_frame{-1}, m_numbers{-1}, m_amount{-1}, m_edges{-1}, m_block{-1};
    GLint m_sideways{-1}, m_up{-1}; //!< The fields' settings.
};

/// The push shaders a lane has, by PushStep::function: nodes with the same fields share one.
using PicturePushShaders = std::map<std::string, std::shared_ptr<PicturePushShader>>;

/// The shader `push` draws with in `shaders`, compiled and added if it's not there yet (whether it
/// linked or not).
auto PicturePushShaderFor(PicturePushShaders& shaders, const PushStep& push)
    -> std::shared_ptr<PicturePushShader>;

} // namespace gv::engine
