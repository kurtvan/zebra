#pragma once

// Draws a Draw field node's field as a picture on a lane (a FieldStep of engine/RenderPlan): the field's shader
// function (field/FieldCompiler) inside a fragment shader that maps each pixel to a point and its number to a
// colour. Used by VideoChain::RunSteps; compiled by the lane in its jobs, never while it renders a tick.

#include "engine/RenderPlan.hpp"

#include <OpenGL/gl3.h>

#include <map>
#include <memory>
#include <string>

namespace gv::engine {

/// One field function (FieldStep::function, defining `gvField`) linked into a shader that draws a window onto
/// the field, centred on its offset, spanning -1..1 bottom to top at scale 1 and as wide as the canvas's shape
/// (so circles stay round), through its colour ramp. GLSL ES 3.00 but for its first line (WebGL 2). Created, used and destroyed on one GL thread.
class FieldShader
{
public:
    explicit FieldShader(const std::string& function);
    ~FieldShader();
    FieldShader(const FieldShader&) = delete;
    auto operator=(const FieldShader&) -> FieldShader& = delete;

    auto Ok() const -> bool
    {
        return m_program != 0;
    }
    auto Error() const -> const std::string&
    {
        return m_error;
    }
    /// Draws `step` into the bound framebuffer's viewport; the window's shape is `width` x `height`.
    void Draw(const FieldStep& step, int width, int height) const;

private:
    void FindUniforms();

    GLuint m_program{0};
    std::string m_error;
    GLint m_window{-1}, m_centre{-1}, m_range{-1}, m_stopCount{-1}, m_stops{-1}, m_field{-1};
};

/// The field shaders a lane has, by FieldStep::function: a patch wired the same way shares one.
using FieldShaders = std::map<std::string, std::shared_ptr<FieldShader>>;

/// The shader for `function` in `shaders`, compiled and added if it's not there yet (whether it linked or not).
auto FieldShaderFor(FieldShaders& shaders, const std::string& function) -> std::shared_ptr<FieldShader>;

/// One Draw field node's drawing on a lane: the shader it draws with and, below full resolution, its smaller
/// picture. Kept with the scene's buffers (IsfNodeBuffers::fields).
class FieldPicture
{
public:
    FieldPicture() = default;
    ~FieldPicture();
    FieldPicture(const FieldPicture&) = delete;
    auto operator=(const FieldPicture&) -> FieldPicture& = delete;

    /// Draws with `shader` from now on if it linked; if it didn't, keeps the last one that did.
    void Use(std::shared_ptr<FieldShader> shader);
    /// True once it has a shader that linked: it draws the field, not black.
    auto Ready() const -> bool
    {
        return m_shader != nullptr;
    }
    /// Draws `step` into all of `fbo` (width x height), at the size its divisor gives, scaled up. Black with no
    /// working shader yet. Leaves framebuffer 0 bound.
    void Draw(const FieldStep& step, GLuint fbo, int width, int height);

private:
    /// The smaller picture at `width` x `height`, made or resized if needed.
    void SizeSmallPicture(int width, int height);

    std::shared_ptr<FieldShader> m_shader;
    GLuint m_vao{0};
    GLuint m_texture{0}, m_fbo{0};
    int m_width{0}, m_height{0};
};

} // namespace gv::engine
