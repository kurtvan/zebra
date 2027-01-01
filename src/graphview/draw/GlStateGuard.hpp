#pragma once

// Keeps the graph's drawing from disturbing what else is drawn in the same OpenGL context, and the
// other way round. Dear ImGui's own drawing does the same.

#include <OpenGL/gl3.h>

#include <array>
#include <cstddef>

namespace gv::graphview {

/// While it lives, the state is as in a new context, and the drawing's to change. Then it's put
/// back as it was. It knows the state that drawing the graph changes, or would go wrong with.
class GlStateGuard
{
public:
    GlStateGuard();
    ~GlStateGuard();
    GlStateGuard(const GlStateGuard&) = delete;
    auto operator=(const GlStateGuard&) -> GlStateGuard& = delete;

private:
    /// One of the places shaders read textures from.
    struct TextureUnit {
        GLint texture{0}, buffer{0}, sampler{0};
    };

    static constexpr std::size_t kPieceCount = 33;   //!< As many as the source file lists.
    using TextureUnits = std::array<TextureUnit, 4>; //!< As many as the drawing uses.

    static void BindTextures(const TextureUnits& units);

    TextureUnits m_units{};
    GLenum m_active{GL_TEXTURE0};                               //!< The unit in hand.
    std::array<std::array<GLdouble, 4>, kPieceCount> m_found{}; //!< The rest of it.
};

} // namespace gv::graphview
