#pragma once

// OpenGL objects that are deleted with whatever holds them. Zebra counts the live ones through
// GlObjects.hpp, all but renderbuffers and samplers, which it has no count for.

#include "common/metrics/GlObjects.hpp"

#include <OpenGL/gl3.h>

namespace gv::graphview {

/// The name of one object, which is made and deleted with this. The context it was made in has to
/// be current both times.
template<void (*Make)(GLsizei, GLuint*), void (*Delete)(GLsizei, const GLuint*)>
class Owned
{
public:
    Owned()
    {
        Make(1, &m_name);
    }
    ~Owned()
    {
        Delete(1, &m_name);
    }
    Owned(const Owned&) = delete;
    auto operator=(const Owned&) -> Owned& = delete;

    operator GLuint() const
    {
        return m_name;
    }

private:
    GLuint m_name{0};
};

using OwnedBuffer = Owned<gl::GenBuffers, gl::DeleteBuffers>;
using OwnedFramebuffer = Owned<gl::GenFramebuffers, gl::DeleteFramebuffers>;
using OwnedRenderbuffer = Owned<glGenRenderbuffers, glDeleteRenderbuffers>;
using OwnedSampler = Owned<glGenSamplers, glDeleteSamplers>;
using OwnedTexture = Owned<gl::GenTextures, gl::DeleteTextures>;
using OwnedVertexArray = Owned<gl::GenVertexArrays, gl::DeleteVertexArrays>;

} // namespace gv::graphview
