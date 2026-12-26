#pragma once

// Reading back where a Particles node's dots are, for the tests that move them on the GPU.

#include "scene3d/ParticleSystem.hpp"

#include <vector>

namespace gv::test {

/// `system`'s particles, oldest first, as the GPU holds them.
inline auto ReadBack(const scene3d::ParticleSystem& system) -> std::vector<scene3d::Particle>
{
    std::vector<scene3d::Particle> particles;
    glBindBuffer(GL_ARRAY_BUFFER, system.Buffer());

    for (const scene3d::SlotRun& run : system.Runs())
    {
        std::vector<scene3d::Particle> part(static_cast<size_t>(run.count));
        glGetBufferSubData(GL_ARRAY_BUFFER, run.first * GLintptr{sizeof(scene3d::Particle)},
                           static_cast<GLsizeiptr>(part.size() * sizeof(scene3d::Particle)),
                           part.data());
        particles.insert(particles.end(), part.begin(), part.end());
    }

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return particles;
}

} // namespace gv::test
