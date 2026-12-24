// Shader programs that cover the whole target with one triangle, needing no vertex buffer.
#pragma once

#include <OpenGL/gl3.h>

namespace gv::engine {

/// Compiles and links `fragmentSource` behind a vertex shader that covers the target: `in vec2 vUv` runs
/// from 0,0 at the bottom left to 1,1. Draw 3 vertices of GL_TRIANGLES with an empty vertex array. What
/// goes wrong is logged. The caller deletes it.
auto LinkFullScreenShader(const char* fragmentSource) -> GLuint;

} // namespace gv::engine
