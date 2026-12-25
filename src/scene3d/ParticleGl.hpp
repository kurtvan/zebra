#pragma once

// GL pieces shared by moving particles (ParticleSystem) and drawing them (ParticlesPass).

#include "scene3d/ParticleLedger.hpp"

#include <OpenGL/gl3.h>

#include <span>
#include <string>

namespace gv::scene3d {

constexpr GLsizei kParticleBytes = sizeof(Particle);
static_assert(kParticleBytes == 8 * sizeof(float)); // as the shaders read it: two vec4s

/// Compiles and links a particle shader, logging the compiler's words under `name` if it fails.
/// `kept`: the vertex shader's outputs to keep in a buffer; with those, there's no fragment
/// shader.
auto LinkParticleProgram(const char* name,
                         const std::string& vertex,
                         const std::string& fragment,
                         std::span<const char* const> kept = {}) -> GLuint;

/// The bound vertex array reads its attributes 0 and 1 from `buffer`'s Particles, from slot
/// `first` on: position and age, velocity and life.
void ReadParticlesFrom(GLuint buffer, int first = 0);

} // namespace gv::scene3d
