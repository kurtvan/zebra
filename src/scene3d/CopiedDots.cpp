// Reading some of a copy of a Particles node's dots back (CopiedDots.hpp).

#include "scene3d/CopiedDots.hpp"

#include "scene3d/ParticleGl.hpp"

#include <algorithm>

namespace gv::scene3d {

namespace {

/// Dots read at once. Neighbours started together, so one stretch alone would be one puff.
constexpr int kStretch = 256;

} // namespace

auto ReadSomeDots(const CopiedDots& dots, int most) -> std::vector<Particle>
{
    std::vector<Particle> read;
    const int stretches = std::max(1, most / kStretch);
    const int apart = std::max(kStretch, (dots.count + stretches - 1) / stretches);

    glBindBuffer(GL_COPY_READ_BUFFER, dots.buffer);
    for (int first = 0; first < dots.count; first += apart)
    {
        const int count = std::min(kStretch, dots.count - first);
        const size_t before = read.size();
        read.resize(before + static_cast<size_t>(count));
        glGetBufferSubData(GL_COPY_READ_BUFFER, static_cast<GLintptr>(first) * kParticleBytes,
                           static_cast<GLsizeiptr>(count) * kParticleBytes, &read[before]);
    }
    glBindBuffer(GL_COPY_READ_BUFFER, 0);

    std::erase_if(read, [](const Particle& dot) { return dot.age >= dot.life; });
    return read;
}

} // namespace gv::scene3d
