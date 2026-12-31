#pragma once

// A Particles node's dots as they were in one live frame, in a buffer of their own: what the
// canvas's previews draw, so nothing moves the show's dots but the show. engine::ParticleCopies
// makes them.

#include "scene3d/ParticleLedger.hpp"

#include <OpenGL/gl3.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace gv::scene3d {

struct CopiedDots {
    GLuint buffer{0}; //!< Of `count` Particles, some of which may have died.
    int count{0};
};
/// Its buffer is written to again only once nobody has this any more.
using DotsCopy = std::shared_ptr<const CopiedDots>;
using DotsByNode = std::map<std::string, DotsCopy>; //!< By Particles node.

/// At most about `most` of `dots`, from all over them, without the dead. For once the GPU has
/// finished the copy: it doesn't wait then. Needs a context.
auto ReadSomeDots(const CopiedDots& dots, int most) -> std::vector<Particle>;

} // namespace gv::scene3d
