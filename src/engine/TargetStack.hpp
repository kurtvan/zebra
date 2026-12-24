// Render targets borrowed for a moment and given back in stack order. VideoChain draws the paths
// into an ISF shader's other image inputs into them before the shader runs.
#pragma once

#include <OpenGL/gl3.h>

#include <cstddef>
#include <vector>

namespace gv::engine {

/// A texture and the framebuffer that draws into it.
struct RenderTarget {
    GLuint texture{0};
    GLuint fbo{0};
};

/// Gives `texture` `width` x `height` RGBA8 storage, smooth and clamped at its edges.
void SizeTexture(GLuint texture, int width, int height);
/// Gives `target`'s texture `width` x `height` RGBA8 storage, attached to its framebuffer.
void SizeTarget(const RenderTarget& target, int width, int height);

/// RGBA8 targets taken one at a time and given back together: what's taken while drawing one
/// shader's inputs is given back once it has drawn. Created, used and destroyed on one thread with
/// its context current.
class TargetStack
{
public:
    TargetStack() = default;
    ~TargetStack();

    TargetStack(const TargetStack&) = delete;
    auto operator=(const TargetStack&) -> TargetStack& = delete;

    /// A target of `width` x `height` that isn't taken, made or resized when needed. What it holds
    /// is left over from its last use.
    auto Take(int width, int height) -> RenderTarget;

    /// How many are taken: give it to GiveBackTo to give back every one taken after now.
    [[nodiscard]] auto Taken() const -> size_t { return m_taken; }
    void GiveBackTo(size_t taken) { m_taken = taken; }

private:
    struct SizedTarget {
        RenderTarget target;
        int width{0};
        int height{0};
    };

    std::vector<SizedTarget> m_targets;
    size_t m_taken{0};
};

} // namespace gv::engine
