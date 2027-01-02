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

/// What a picture's colours and alpha are kept as.
enum class TexelFormat
{
    Bytes,      //!< 8 bits each, 0..1.
    HalfFloats, //!< 16-bit floats, for a Feedback's loop: bytes would stop a fade short of black.
};

/// Gives `texture` `width` x `height` storage, smooth and clamped at its edges.
void SizeTexture(GLuint texture, int width, int height, TexelFormat format = TexelFormat::Bytes);
/// Gives `target`'s texture `width` x `height` storage, attached to its framebuffer.
void SizeTarget(const RenderTarget& target,
                int width,
                int height,
                TexelFormat format = TexelFormat::Bytes);

/// Targets of one format, taken one at a time and given back together: what's taken while drawing one
/// shader's inputs is given back once it has drawn. Created, used and destroyed on one thread with
/// its context current.
class TargetStack
{
public:
    explicit TargetStack(TexelFormat format = TexelFormat::Bytes)
        : m_format(format)
    {
    }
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

    TexelFormat m_format;
    std::vector<SizedTarget> m_targets;
    size_t m_taken{0};
};

} // namespace gv::engine
