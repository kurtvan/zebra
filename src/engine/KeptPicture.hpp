// What a Feedback node keeps: the picture wired into it on the last frame, to draw this one with.
// VideoChain draws both; a hosted scene holds one for each of its Feedback nodes (IsfNodeBuffers).
#pragma once

#include "engine/TargetStack.hpp"

#include <array>

namespace gv::engine {

/// Two textures that take turns: this frame is drawn with the last one's picture while its own is
/// drawn into the other, so everything that reads it in one frame sees the same picture. 16-bit
/// floats, so a picture that fades a little each time gets to black. Created, used and destroyed on
/// one thread with its context current.
class KeptPicture
{
public:
    KeptPicture() = default;
    ~KeptPicture();

    KeptPicture(const KeptPicture&) = delete;
    auto operator=(const KeptPicture&) -> KeptPicture& = delete;

    /// The last frame's picture. 0: there's none yet.
    [[nodiscard]] auto LastFrame() const -> GLuint
    {
        return m_hasPicture ? m_sides[m_last].target.texture : 0;
    }

    /// Where to draw this frame's: all of it, at `width` x `height`. What it holds is left over.
    auto ThisFrame(int width, int height) -> RenderTarget;

    /// After the frame: what was drawn into ThisFrame is the last frame's from now on. Nothing
    /// drawn: the last picture stays.
    void EndFrame();

    /// Starts empty again.
    void Clear();

private:
    struct Side {
        RenderTarget target;
        int width{0};
        int height{0};
    };

    std::array<Side, 2> m_sides;
    size_t m_last{0};         //!< The side with the last frame's.
    bool m_hasPicture{false}; //!< That side holds one.
    bool m_isDrawn{false};    //!< This frame's was asked for.
};

} // namespace gv::engine
