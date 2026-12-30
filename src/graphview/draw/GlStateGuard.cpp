// The state, listed, and how each piece is read and set. See GlStateGuard.hpp.

#include "graphview/draw/GlStateGuard.hpp"

#include <cstddef>
#include <cstdint>
#include <iterator>

namespace gv::graphview {

namespace {

/// Doubles hold every kind of state exactly: names, masks, colours.
using Values = std::array<GLdouble, 4>;

/// What one call sets: its values' names (or one name for all of them), and a new context's.
struct Piece {
    std::array<GLenum, 4> names{};
    Values fresh{};
    void (*set)(const Values& to){nullptr};
};

auto Whole(GLdouble value) -> GLuint
{
    return static_cast<GLuint>(static_cast<std::int64_t>(value));
}

auto Signed(GLdouble value) -> GLint
{
    return static_cast<GLint>(value);
}

auto Fraction(GLdouble value) -> GLfloat
{
    return static_cast<GLfloat>(value);
}

auto IsSet(GLdouble value) -> GLboolean
{
    return value != 0.0 ? GL_TRUE : GL_FALSE;
}

template<GLenum Which>
void Switch(const Values& to)
{
    if (to[0] != 0.0)
        glEnable(Which);
    else
        glDisable(Which);
}

template<GLenum Which>
void Unpack(const Values& to)
{
    glPixelStorei(Which, Signed(to[0]));
}

template<GLenum Target>
void Buffer(const Values& to)
{
    glBindBuffer(Target, Whole(to[0]));
}

template<GLenum Target>
void Framebuffer(const Values& to)
{
    glBindFramebuffer(Target, Whole(to[0]));
}

template<GLenum Side>
void StencilTest(const Values& to)
{
    glStencilFuncSeparate(Side, Whole(to[0]), Signed(to[1]), Whole(to[2]));
}

template<GLenum Side>
void StencilWrites(const Values& to)
{
    glStencilOpSeparate(Side, Whole(to[0]), Whole(to[1]), Whole(to[2]));
    glStencilMaskSeparate(Side, Whole(to[3]));
}

constexpr GLdouble kAllBits = 4294967295.0;

const Piece kPieces[] = {
    {{GL_BLEND}, {}, Switch<GL_BLEND>},
    {{GL_CULL_FACE}, {}, Switch<GL_CULL_FACE>},
    {{GL_DEPTH_TEST}, {}, Switch<GL_DEPTH_TEST>},
    {{GL_POLYGON_OFFSET_FILL}, {}, Switch<GL_POLYGON_OFFSET_FILL>},
    {{GL_SCISSOR_TEST}, {}, Switch<GL_SCISSOR_TEST>},
    {{GL_STENCIL_TEST}, {}, Switch<GL_STENCIL_TEST>},

    {{GL_UNPACK_ALIGNMENT}, {4}, Unpack<GL_UNPACK_ALIGNMENT>},
    {{GL_UNPACK_ROW_LENGTH}, {}, Unpack<GL_UNPACK_ROW_LENGTH>},
    {{GL_UNPACK_SKIP_ROWS}, {}, Unpack<GL_UNPACK_SKIP_ROWS>},
    {{GL_UNPACK_SKIP_PIXELS}, {}, Unpack<GL_UNPACK_SKIP_PIXELS>},

    {{GL_ARRAY_BUFFER_BINDING}, {}, Buffer<GL_ARRAY_BUFFER>},
    {{GL_TEXTURE_BUFFER}, {}, Buffer<GL_TEXTURE_BUFFER>},
    {{GL_PIXEL_UNPACK_BUFFER_BINDING}, {}, Buffer<GL_PIXEL_UNPACK_BUFFER>},
    {{GL_DRAW_FRAMEBUFFER_BINDING}, {}, Framebuffer<GL_DRAW_FRAMEBUFFER>},
    {{GL_READ_FRAMEBUFFER_BINDING}, {}, Framebuffer<GL_READ_FRAMEBUFFER>},
    {{GL_RENDERBUFFER_BINDING},
     {},
     [](const Values& to) { glBindRenderbuffer(GL_RENDERBUFFER, Whole(to[0])); }},
    {{GL_CURRENT_PROGRAM}, {}, [](const Values& to) { glUseProgram(Whole(to[0])); }},
    {{GL_VERTEX_ARRAY_BINDING}, {}, [](const Values& to) { glBindVertexArray(Whole(to[0])); }},

    {{GL_COLOR_CLEAR_VALUE},
     {},
     [](const Values& to) {
         glClearColor(Fraction(to[0]), Fraction(to[1]), Fraction(to[2]), Fraction(to[3]));
     }},
    {{GL_DEPTH_CLEAR_VALUE}, {1.0}, [](const Values& to) { glClearDepth(to[0]); }},
    {{GL_STENCIL_CLEAR_VALUE}, {}, [](const Values& to) { glClearStencil(Signed(to[0])); }},

    {{GL_VIEWPORT},
     {},
     [](const Values& to) {
         glViewport(Signed(to[0]), Signed(to[1]), Signed(to[2]), Signed(to[3]));
     }},
    {{GL_POLYGON_MODE},
     {GL_FILL},
     [](const Values& to) { glPolygonMode(GL_FRONT_AND_BACK, Whole(to[0])); }},
    {{GL_POLYGON_OFFSET_FACTOR, GL_POLYGON_OFFSET_UNITS},
     {},
     [](const Values& to) { glPolygonOffset(Fraction(to[0]), Fraction(to[1])); }},

    {{GL_COLOR_WRITEMASK},
     {1, 1, 1, 1},
     [](const Values& to) { glColorMask(IsSet(to[0]), IsSet(to[1]), IsSet(to[2]), IsSet(to[3])); }},
    {{GL_DEPTH_WRITEMASK}, {1}, [](const Values& to) { glDepthMask(IsSet(to[0])); }},
    {{GL_DEPTH_FUNC}, {GL_LESS}, [](const Values& to) { glDepthFunc(Whole(to[0])); }},
    {{GL_BLEND_SRC_RGB, GL_BLEND_DST_RGB, GL_BLEND_SRC_ALPHA, GL_BLEND_DST_ALPHA},
     {GL_ONE, GL_ZERO, GL_ONE, GL_ZERO},
     [](const Values& to) {
         glBlendFuncSeparate(Whole(to[0]), Whole(to[1]), Whole(to[2]), Whole(to[3]));
     }},
    {{GL_BLEND_EQUATION_RGB, GL_BLEND_EQUATION_ALPHA},
     {GL_FUNC_ADD, GL_FUNC_ADD},
     [](const Values& to) { glBlendEquationSeparate(Whole(to[0]), Whole(to[1])); }},

    {{GL_STENCIL_FUNC, GL_STENCIL_REF, GL_STENCIL_VALUE_MASK},
     {GL_ALWAYS, 0, kAllBits},
     StencilTest<GL_FRONT>},
    {{GL_STENCIL_BACK_FUNC, GL_STENCIL_BACK_REF, GL_STENCIL_BACK_VALUE_MASK},
     {GL_ALWAYS, 0, kAllBits},
     StencilTest<GL_BACK>},
    {{GL_STENCIL_FAIL, GL_STENCIL_PASS_DEPTH_FAIL, GL_STENCIL_PASS_DEPTH_PASS,
      GL_STENCIL_WRITEMASK},
     {GL_KEEP, GL_KEEP, GL_KEEP, kAllBits},
     StencilWrites<GL_FRONT>},
    {{GL_STENCIL_BACK_FAIL, GL_STENCIL_BACK_PASS_DEPTH_FAIL, GL_STENCIL_BACK_PASS_DEPTH_PASS,
      GL_STENCIL_BACK_WRITEMASK},
     {GL_KEEP, GL_KEEP, GL_KEEP, kAllBits},
     StencilWrites<GL_BACK>},
};

auto Read(const Piece& piece) -> Values
{
    Values values{};
    for (std::size_t i = 0; i < piece.names.size() && piece.names[i] != 0; ++i)
        glGetDoublev(piece.names[i], &values[i]);
    return values;
}

} // namespace

GlStateGuard::GlStateGuard()
{
    GLint active = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    m_active = static_cast<GLenum>(active);
    for (std::size_t i = 0; i < m_units.size(); ++i)
    {
        glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i));
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &m_units[i].texture);
        glGetIntegerv(GL_TEXTURE_BINDING_BUFFER, &m_units[i].buffer);
        glGetIntegerv(GL_SAMPLER_BINDING, &m_units[i].sampler);
    }
    Bind({});

    m_found.reserve(std::size(kPieces));
    for (const Piece& piece : kPieces)
    {
        m_found.push_back(Read(piece));
        piece.set(piece.fresh);
    }
}

GlStateGuard::~GlStateGuard()
{
    Bind(m_units);
    glActiveTexture(m_active);
    for (std::size_t i = 0; i < m_found.size(); ++i)
        kPieces[i].set(m_found[i]);
}

void GlStateGuard::Bind(const TextureUnits& units)
{
    for (std::size_t i = 0; i < units.size(); ++i)
    {
        glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i));
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(units[i].texture));
        glBindTexture(GL_TEXTURE_BUFFER, static_cast<GLuint>(units[i].buffer));
        glBindSampler(static_cast<GLuint>(i), static_cast<GLuint>(units[i].sampler));
    }
    glActiveTexture(GL_TEXTURE0);
}

} // namespace gv::graphview
