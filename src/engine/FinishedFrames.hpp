#pragma once

// Hands finished frames from the thread that makes them to one that shows them (the output
// window's). Neither waits for the other: the maker always has a texture free to copy into, and
// the shower takes the newest frame whose drawing the GPU has finished.

#include <OpenGL/gl3.h>

#include <array>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>

namespace gv::engine {

/// A frame taken to be shown. Its texture stays untouched until the next one is taken.
struct FinishedFrame {
    GLuint texture{0};
    int width{0};
    int height{0};
    long long tick{-1}; //!< The engine tick it shows; -1: nothing is live.
};

/// Three textures shared by two threads, each with its own GL context in one share group.
class FinishedFrames
{
public:
    /// Copies `texture` (its drawing already fenced in this context) and offers the copy to the
    /// other thread, in place of a frame it hasn't taken yet. The maker's thread only.
    void Publish(const FinishedFrame& frame);

    /// The newest frame published since the last one taken. Waits up to `patience` for one to be
    /// published and for the GPU to finish it; a frame that isn't finished in time is what the
    /// next call returns. The shower's thread only.
    auto Take(std::chrono::nanoseconds patience) -> std::optional<FinishedFrame>;

    /// Call after drawing the frame taken and before the swap (which flushes the fence), so its
    /// texture isn't copied over while the GPU still reads it. The shower's thread only.
    void FenceTaken();

    /// Deletes the textures. Once the shower has stopped, on the maker's context.
    void DeleteTextures();

private:
    struct Slot {
        FinishedFrame frame;
        GLsync drawn{nullptr}; //!< Signalled when the GPU has finished the copy into it.
        GLsync read{nullptr};  //!< Signalled when the GPU has finished showing it.
    };

    auto ClaimFreeSlot() -> int;
    void CopyInto(Slot& slot, const FinishedFrame& frame);
    auto ClaimPublished(std::chrono::steady_clock::time_point until) -> bool;

    std::mutex m_mutex;
    std::condition_variable m_newFrame;
    std::array<Slot, 3> m_slots;
    int m_published{-1}; //!< Published and not taken yet; -1: none.
    int m_taking{-1};    //!< Taken, but the GPU hadn't finished it yet.
    int m_shown{-1};     //!< The last frame Take returned.
    GLuint m_readFbo{0}; //!< The maker's, for copying.
    GLuint m_drawFbo{0};
};

} // namespace gv::engine
