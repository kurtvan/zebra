#pragma once

// Draws a Draw field or Raymarch node's field as a picture on a lane (a FieldStep of engine/RenderPlan): its shader
// function (field/FieldCompiler) in a fragment shader that maps each pixel's point to a colour, or as a landscape
// (engine/FieldTerrain). Used by VideoChain::RunSteps; compiled by the lane in its jobs, never while it renders a tick.

#include "engine/FieldTerrain.hpp"
#include "engine/RenderPlan.hpp"
#include "scene3d/Flight.hpp"

#include <OpenGL/gl3.h>

#include <map>
#include <memory>
#include <optional>
#include <string>

namespace gv::engine {

/// One FieldStep::function, a field (`gvField`) or for `terrain` a march (TerrainGlsl), linked into a shader. It
/// draws a window onto the field, centred on its offset, spanning -1..1 bottom to top at scale 1 and as wide as the canvas's shape
/// (so circles stay round), through its colour ramp; or, for `terrain`, as a landscape (engine/FieldTerrain).
/// GLSL ES 3.00 but for its first line (WebGL 2). Created, used and destroyed on one GL thread.
class FieldShader
{
public:
    explicit FieldShader(const std::string& function, bool terrain = false);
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
    /// Draws `step` into the bound framebuffer's viewport, `width` x `height`; a terrain's camera has `flown`
    /// (scene3d::Flight::Offset) from where it starts.
    void Draw(const FieldStep& step, int width, int height,
              const scene3d::WorldPoint& flown = {}) const;

private:
    void FindUniforms();
    /// Draws a Draw field's window onto the field, on the program in use.
    void DrawColouredField(const FieldStep& step, int width, int height) const;
    /// Sets the field's settings' numbers on the program in use.
    void SetFieldUniforms(const FieldStep& step) const;

    GLuint m_program{0};
    std::optional<TerrainUniforms> m_terrain; //!< Set: it draws a terrain.
    std::string m_error;
    GLint m_window{-1}, m_centre{-1}, m_range{-1}, m_stopCount{-1}, m_stops{-1}, m_field{-1};
};

/// The field shaders a lane has, by FieldStep::function and kind: a patch wired the same way shares one.
using FieldShaders = std::map<std::string, std::shared_ptr<FieldShader>>;

/// The shader `step` draws with in `shaders`, compiled and added if it's not there yet (whether it linked or not).
auto FieldShaderFor(FieldShaders& shaders, const FieldStep& step) -> std::shared_ptr<FieldShader>;

/// One Draw field or Raymarch node's drawing on a lane: the shader it draws with, below full resolution its
/// smaller picture, and where a Raymarch's camera has flown to. Kept with the scene's buffers (IsfNodeBuffers::fields).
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
    /// Flies a Raymarch's camera `timeDelta` seconds further at `step`'s speed, once per host `frame` (-1: every
    /// call is a frame), as a Camera does.
    void Fly(const FieldStep& step, float timeDelta, long long frame);
    /// Back to where its camera starts, as when its scene goes live.
    void Reset()
    {
        m_flight.Reset();
    }
    /// Draws `step` into all of `fbo` (width x height), at the size its divisor gives, scaled up. Black with no
    /// working shader yet. Leaves framebuffer 0 bound.
    void Draw(const FieldStep& step, GLuint fbo, int width, int height);

private:
    /// The smaller picture at `width` x `height`, made or resized if needed.
    void SizeSmallPicture(int width, int height);
    /// Draws `step` into the bound viewport for a picture shaped `width` x `height`; nothing with no shader yet.
    void DrawWithShader(const FieldStep& step, int width, int height);

    std::shared_ptr<FieldShader> m_shader;
    GLuint m_vao{0};
    GLuint m_texture{0}, m_fbo{0};
    int m_width{0}, m_height{0};
    scene3d::Flight m_flight;
    long long m_lastFrame{-1};
};

} // namespace gv::engine
