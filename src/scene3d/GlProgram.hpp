#pragma once

// Compiling and linking a shader program, and the full-screen triangle most of them draw. Used by the
// Camera's passes and the engine's field pictures, on a lane's thread.

#include <OpenGL/gl3.h>

#include <string>

namespace gv::scene3d {

/// A vertex shader for glDrawArrays(GL_TRIANGLES, 0, 3) with no attributes: one triangle over the whole
/// picture, `vUv` 0..1 from the bottom left.
auto FullScreenVertexGlsl() -> const char*;

/// Links the two shaders; 0 with `error` set (the compiler's or linker's words) if it fails.
auto LinkProgram(const char* vertex, const std::string& fragment, std::string& error) -> GLuint;

} // namespace gv::scene3d
