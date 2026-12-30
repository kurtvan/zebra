#pragma once

// For tests of drawing that has to live beside someone else's in one OpenGL context: whether it
// left the state as it was, and whether it freed all it made.

#include <OpenGL/gl3.h>

#include <array>
#include <map>
#include <string>

namespace gv::test {

/// What drawing could change, but for textures.
inline constexpr GLenum kStateNames[] = {GL_ACTIVE_TEXTURE,
                                         GL_CURRENT_PROGRAM,
                                         GL_VERTEX_ARRAY_BINDING,
                                         GL_ARRAY_BUFFER_BINDING,
                                         GL_TEXTURE_BUFFER,
                                         GL_PIXEL_UNPACK_BUFFER_BINDING,
                                         GL_PIXEL_PACK_BUFFER_BINDING,
                                         GL_UNIFORM_BUFFER_BINDING,
                                         GL_DRAW_FRAMEBUFFER_BINDING,
                                         GL_READ_FRAMEBUFFER_BINDING,
                                         GL_RENDERBUFFER_BINDING,
                                         GL_VIEWPORT,
                                         GL_SCISSOR_BOX,
                                         GL_DEPTH_RANGE,
                                         GL_COLOR_CLEAR_VALUE,
                                         GL_DEPTH_CLEAR_VALUE,
                                         GL_STENCIL_CLEAR_VALUE,
                                         GL_COLOR_WRITEMASK,
                                         GL_DEPTH_WRITEMASK,
                                         GL_DEPTH_FUNC,
                                         GL_BLEND_SRC_RGB,
                                         GL_BLEND_DST_RGB,
                                         GL_BLEND_SRC_ALPHA,
                                         GL_BLEND_DST_ALPHA,
                                         GL_BLEND_EQUATION_RGB,
                                         GL_BLEND_EQUATION_ALPHA,
                                         GL_BLEND_COLOR,
                                         GL_STENCIL_FUNC,
                                         GL_STENCIL_REF,
                                         GL_STENCIL_VALUE_MASK,
                                         GL_STENCIL_FAIL,
                                         GL_STENCIL_PASS_DEPTH_FAIL,
                                         GL_STENCIL_PASS_DEPTH_PASS,
                                         GL_STENCIL_WRITEMASK,
                                         GL_STENCIL_BACK_FUNC,
                                         GL_STENCIL_BACK_REF,
                                         GL_STENCIL_BACK_VALUE_MASK,
                                         GL_STENCIL_BACK_FAIL,
                                         GL_STENCIL_BACK_PASS_DEPTH_FAIL,
                                         GL_STENCIL_BACK_PASS_DEPTH_PASS,
                                         GL_STENCIL_BACK_WRITEMASK,
                                         GL_POLYGON_MODE,
                                         GL_POLYGON_OFFSET_FACTOR,
                                         GL_POLYGON_OFFSET_UNITS,
                                         GL_CULL_FACE_MODE,
                                         GL_FRONT_FACE,
                                         GL_LINE_WIDTH,
                                         GL_POINT_SIZE,
                                         GL_LOGIC_OP_MODE,
                                         GL_UNPACK_ALIGNMENT,
                                         GL_UNPACK_ROW_LENGTH,
                                         GL_UNPACK_SKIP_ROWS,
                                         GL_UNPACK_SKIP_PIXELS,
                                         GL_PACK_ALIGNMENT,
                                         GL_PACK_ROW_LENGTH,
                                         GL_DRAW_BUFFER,
                                         GL_READ_BUFFER,
                                         GL_BLEND,
                                         GL_CULL_FACE,
                                         GL_DEPTH_TEST,
                                         GL_STENCIL_TEST,
                                         GL_SCISSOR_TEST,
                                         GL_POLYGON_OFFSET_FILL,
                                         GL_POLYGON_OFFSET_LINE,
                                         GL_COLOR_LOGIC_OP,
                                         GL_DITHER,
                                         GL_MULTISAMPLE,
                                         GL_FRAMEBUFFER_SRGB,
                                         GL_PRIMITIVE_RESTART,
                                         GL_RASTERIZER_DISCARD,
                                         GL_DEPTH_CLAMP,
                                         GL_PROGRAM_POINT_SIZE,
                                         GL_SAMPLE_ALPHA_TO_COVERAGE};

/// All the state a context has that drawing could change, by its OpenGL number. Texture units
/// count on from their own number.
inline auto ReadAllState() -> std::map<std::string, std::array<GLdouble, 4>>
{
    std::map<std::string, std::array<GLdouble, 4>> state;
    const auto read = [&](GLenum name, const std::string& where) {
        glGetDoublev(name, state[where + std::to_string(name)].data());
    };
    for (const GLenum name : kStateNames)
        read(name, "");

    GLint active = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    for (GLenum unit = 0; unit < 16; ++unit)
    {
        glActiveTexture(GL_TEXTURE0 + unit);
        for (const GLenum name :
             {GL_TEXTURE_BINDING_2D, GL_TEXTURE_BINDING_BUFFER, GL_TEXTURE_BINDING_RECTANGLE,
              GL_TEXTURE_BINDING_3D, GL_TEXTURE_BINDING_2D_ARRAY, GL_SAMPLER_BINDING})
            read(name, "unit " + std::to_string(unit) + ": ");
    }
    glActiveTexture(static_cast<GLenum>(active));
    return state;
}

/// Someone else's drawing, stopped halfway: nothing's as in a new context, and most of it would
/// spoil or hide a drawing that didn't mind. Put back when it goes.
class Mess
{
public:
    Mess()
    {
        glGenTextures(2, m_textures.data());
        glGenBuffers(3, m_buffers.data());
        glGenSamplers(1, &m_sampler);
        glGenVertexArrays(1, &m_vertexArray);
        glGenFramebuffers(2, m_frames.data());
        glGenRenderbuffers(1, &m_renderbuffer);
        BindThem();
        SetTests();
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(3.0f, 5.0f);
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glViewport(3, 4, 5, 6);
        glClearColor(0.1f, 0.2f, 0.3f, 0.4f);
        glClearDepth(0.25);
        glClearStencil(9);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 8);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 7);
        glPixelStorei(GL_UNPACK_SKIP_ROWS, 2);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, 1);
    }

    ~Mess()
    {
        glDeleteTextures(2, m_textures.data());
        glDeleteBuffers(3, m_buffers.data());
        glDeleteSamplers(1, &m_sampler);
        glDeleteVertexArrays(1, &m_vertexArray);
        glDeleteFramebuffers(2, m_frames.data());
        glDeleteRenderbuffers(1, &m_renderbuffer);
        glActiveTexture(GL_TEXTURE0);
        for (const GLenum which : {GL_BLEND, GL_CULL_FACE, GL_DEPTH_TEST, GL_STENCIL_TEST,
                                   GL_SCISSOR_TEST, GL_POLYGON_OFFSET_FILL})
            glDisable(which);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glStencilMask(~0U);
        glStencilFunc(GL_ALWAYS, 0, ~0U);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        glBlendFunc(GL_ONE, GL_ZERO);
        glBlendEquation(GL_FUNC_ADD);
        glDepthFunc(GL_LESS);
        glPolygonOffset(0.0f, 0.0f);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClearDepth(1.0);
        glClearStencil(0);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    }
    Mess(const Mess&) = delete;
    auto operator=(const Mess&) -> Mess& = delete;

private:
    void BindThem() const
    {
        for (GLuint unit = 0; unit < 4; ++unit)
        {
            glActiveTexture(GL_TEXTURE0 + unit);
            glBindTexture(GL_TEXTURE_2D, m_textures[0]);
            glBindTexture(GL_TEXTURE_BUFFER, m_textures[1]);
            glBindSampler(unit, m_sampler);
        }
        glBindBuffer(GL_ARRAY_BUFFER, m_buffers[0]);
        glBindBuffer(GL_TEXTURE_BUFFER, m_buffers[1]);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, m_buffers[2]);
        glBindVertexArray(m_vertexArray);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_frames[0]);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, m_frames[1]);
        glBindRenderbuffer(GL_RENDERBUFFER, m_renderbuffer);
    }

    static void SetTests()
    {
        for (const GLenum which :
             {GL_BLEND, GL_CULL_FACE, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_SCISSOR_TEST})
            glEnable(which);
        glScissor(1, 2, 3, 4);
        glBlendFuncSeparate(GL_ZERO, GL_DST_COLOR, GL_DST_ALPHA, GL_ZERO);
        glBlendEquationSeparate(GL_FUNC_SUBTRACT, GL_MAX);
        glDepthFunc(GL_GREATER);
        glDepthMask(GL_FALSE);
        glColorMask(GL_FALSE, GL_TRUE, GL_FALSE, GL_TRUE);
        glStencilFuncSeparate(GL_FRONT, GL_EQUAL, 3, 0x0f);
        glStencilFuncSeparate(GL_BACK, GL_LESS, 4, 0x3f);
        glStencilOpSeparate(GL_FRONT, GL_INCR, GL_DECR, GL_INVERT);
        glStencilOpSeparate(GL_BACK, GL_ZERO, GL_REPLACE, GL_INCR);
        glStencilMaskSeparate(GL_FRONT, 0x11);
        glStencilMaskSeparate(GL_BACK, 0x22);
    }

    std::array<GLuint, 2> m_textures{};
    std::array<GLuint, 3> m_buffers{};
    std::array<GLuint, 2> m_frames{};
    GLuint m_sampler{0}, m_vertexArray{0}, m_renderbuffer{0};
};

/// How many OpenGL objects of every kind there are, whoever made them.
inline auto CountObjects() -> int
{
    constexpr GLuint kPastTheLast = 20000;
    int count = 0;
    for (GLuint name = 1; name < kPastTheLast; ++name)
        for (const auto isOne : {glIsTexture, glIsBuffer, glIsVertexArray, glIsFramebuffer,
                                 glIsRenderbuffer, glIsSampler, glIsProgram, glIsShader})
            count += isOne(name) == GL_TRUE ? 1 : 0;
    return count;
}

} // namespace gv::test
