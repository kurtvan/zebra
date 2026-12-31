#pragma once

// The live dots of Particles nodes, copied for the canvas's previews: the app asks for some, the
// live lane copies them on the GPU after the frame it's drawn, and the app gets each copy once
// it's finished. So a preview shows the show's own dots, and nothing moves them but the show.
// NodePictures has one.

#include "scene3d/CopiedDots.hpp"

#include <OpenGL/gl3.h>

#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace gv::scene3d {
class ParticleSystem;
}

namespace gv::engine {

/// Everything here may be called from any thread; what needs a GL context sharing with the lanes'
/// says so.
class ParticleCopies
{
public:
    /// The nodes asked for of a scene, and the show they're of.
    struct Asked {
        std::uint64_t show{0};
        std::set<std::string> nodes;
    };

    // The app's side.

    /// Asks for the dots of these nodes of `scene`, from its next live frame. Forgets other
    /// scenes'.
    void Ask(const std::string& scene, const std::vector<std::string>& nodes);
    /// Takes in the copies the GPU has finished, without waiting for the others. Needs a context.
    void TakeFinished();
    /// The last copy of `node`'s; null: there's none.
    [[nodiscard]] auto Get(const std::string& scene, const std::string& node) const
        -> scene3d::DotsCopy;
    /// Forgets every copy and ask: another show, whose scenes may have the same ids.
    void StartNewShow();
    /// Frees every buffer, once nobody has a copy and no lane draws any more. Needs a context.
    void DeleteBuffers();

    // A lane's side.

    /// The nodes asked for of `scene`, which this frame answers.
    auto TakeAsks(const std::string& scene) -> Asked;
    /// `system`'s dots as they are now, copied on the GPU. Needs a context.
    auto Copy(const scene3d::ParticleSystem& system) -> scene3d::DotsCopy;
    /// Hands over a frame's copies (null: that node has no dots), there to be had once `fence`
    /// (taken over) is signalled.
    void
    Publish(const std::string& scene, std::uint64_t show, scene3d::DotsByNode copies, GLsync fence);

private:
    /// Buffers nobody has a copy in. Copies keep it, so one may outlive this.
    struct Spares {
        std::mutex mutex;
        std::vector<GLuint> buffers;
    };
    struct Batch {
        std::string scene;
        scene3d::DotsByNode copies;
        GLsync fence{nullptr};
    };

    auto TakeBuffer() -> GLuint;

    std::shared_ptr<Spares> m_spares = std::make_shared<Spares>();
    mutable std::mutex m_mutex;
    std::uint64_t m_show{0};
    std::string m_scene; //!< The one last asked of: every ask and copy here is of it.
    std::set<std::string> m_asked;
    std::deque<Batch> m_unfinished; //!< Oldest first.
    scene3d::DotsByNode m_copies;
};

} // namespace gv::engine
