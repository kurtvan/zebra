#pragma once

// How a field moves a Particles node's dots: the GLSL that turns the field's slope where a dot is
// into a push, downhill or swirling. Pure (no GL). ParticleSystem compiles it.

#include "field/FieldCompiler.hpp"

#include <string>

namespace gv::scene3d {

/// The steepest slope that pushes any harder: past it, a field pushes this many times the Push
/// amount, so a cliff in one can't throw dots out of the scene.
constexpr float kSteepestPush = 10.0f;

/// The uniform array holding the settings of the field.
constexpr const char* kPushFieldUniforms = "gvPush_u";

/// GLSL for a vertex shader, after its #version. It depends only on how the field is wired, never
/// on a setting's number, so it can key a cache of compiled shaders. It defines:
/// - `vec3 gvPushAt(vec3 position)`: what the field does to a dot there. Downhill, a force: what it
///   adds to its speed each second. Swirling, a current: the speed it carries it along at. Both are
///   in the node's own space, where its dots are kept.
/// - `uniform mat4 uFieldPlace`: from that space to the scene, where the field is read.
/// - `uniform mat3 uFieldBack`: a direction back from the scene to that space.
/// - `uniform float uFieldAmount` (0: the field isn't read) and `uniform bool uFieldSwirls`.
auto PushGlsl(const field::FieldProgram& program) -> std::string;

} // namespace gv::scene3d
