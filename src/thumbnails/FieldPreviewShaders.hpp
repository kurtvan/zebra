#pragma once

// Draws field previews (FieldPreview.hpp) in greyscale on the preview renderer's GL thread. Each
// compiled field function is kept by its text, so nodes wired the same way share one shader and
// moving a slider never recompiles.

#include "thumbnails/FieldPreview.hpp"

#include <OpenGL/gl3.h>

#include <map>
#include <string>

namespace gv::thumbnails {

/// The shaders field previews draw with. Created, used and destroyed on one thread with its context
/// current.
class FieldPreviewShaders
{
public:
    FieldPreviewShaders() = default;
    ~FieldPreviewShaders();
    FieldPreviewShaders(const FieldPreviewShaders&) = delete;
    auto operator=(const FieldPreviewShaders&) -> FieldPreviewShaders& = delete;

    /// Whether `function` has been compiled already (or failed to).
    [[nodiscard]] auto Has(const std::string& function) const -> bool;
    /// Compiles `function` if it's new. Compiling is slow (tens of ms), so the renderer spaces it.
    void Prepare(const std::string& function, double now);
    /// Draws `job` over all of `fbo`, kPreviewWidth x kPreviewHeight, compiling its shader if it's
    /// new. Returns why it can't be drawn (the compiler's words), or "" once drawn. Leaves
    /// framebuffer 0 bound.
    auto Draw(const FieldPreviewJob& job, GLuint fbo, double now) -> std::string;
    /// Frees the shaders no preview has drawn with for `seconds` (fields edited away from).
    void ForgetUnused(double now, double seconds);
    /// How many shaders it holds.
    [[nodiscard]] auto ShaderCount() const -> size_t
    {
        return m_shaders.size();
    }

private:
    struct Shader {
        GLuint program{0};
        GLint window{-1};
        GLint range{-1};
        GLint field{-1};
        std::string error;
        double usedAt{0.0}; //!< When it last drew, in seconds.
    };

    /// The shader for `function`, compiled the first time it's asked for.
    auto ShaderFor(const std::string& function, double now) -> Shader&;
    void ForgetShaders();

    std::map<std::string, Shader> m_shaders;
    GLuint m_vao{0};
};

} // namespace gv::thumbnails
