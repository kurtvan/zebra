// The three textures the output window's frames travel in: at most one is being shown, one is
// waiting for the GPU, and one is free to copy the next frame into.

#include "engine/FinishedFrames.hpp"

#include "common/Profiler.hpp"
#include "common/metrics/GlObjects.hpp"

#include <algorithm>
#include <utility>

namespace gv::engine {

namespace {

void DeleteFence(GLsync& fence)
{
    if (fence != nullptr)
        gl::DeleteSync(fence);

    fence = nullptr;
}

/// Makes `texture` an empty picture of this size.
void ResizeTexture(GLuint texture, int width, int height)
{
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

} // namespace

void FinishedFrames::Publish(const FinishedFrame& frame)
{
    GV_ZONE("Output: hand the frame over");
    const bool nothingToShow = frame.texture == 0 || frame.width <= 0 || frame.height <= 0;
    if (nothingToShow)
        return;

    const int claimed = ClaimFreeSlot();
    CopyInto(m_slots[static_cast<size_t>(claimed)], frame);

    {
        std::lock_guard lock(m_mutex);
        m_published = claimed;
    }

    m_newFrame.notify_one();
}

/// A slot the shower isn't using: an empty one if there is one, else the frame published last,
/// which it never took and now never will.
auto FinishedFrames::ClaimFreeSlot() -> int
{
    std::lock_guard lock(m_mutex);

    for (int slot = 0; slot < static_cast<int>(m_slots.size()); ++slot)
    {
        const bool used = slot == m_shown || slot == m_taking || slot == m_published;
        if (!used)
            return slot;
    }

    return std::exchange(m_published, -1);
}

void FinishedFrames::CopyInto(Slot& slot, const FinishedFrame& frame)
{
    if (slot.read != nullptr)
        glWaitSync(slot.read, 0, GL_TIMEOUT_IGNORED);

    DeleteFence(slot.read);
    DeleteFence(slot.drawn);

    if (m_readFbo == 0)
    {
        gl::GenFramebuffers(1, &m_readFbo);
        gl::GenFramebuffers(1, &m_drawFbo);
    }

    GLuint texture = slot.frame.texture;
    if (texture == 0)
        gl::GenTextures(1, &texture);

    const bool sameSize = slot.frame.width == frame.width && slot.frame.height == frame.height;
    if (!sameSize)
        ResizeTexture(texture, frame.width, frame.height);

    slot.frame = {texture, frame.width, frame.height, frame.tick};

    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_readFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, frame.texture,
                           0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_drawFbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glBlitFramebuffer(0, 0, frame.width, frame.height, 0, 0, frame.width, frame.height,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    slot.drawn = gl::FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();
}

auto FinishedFrames::Take(std::chrono::nanoseconds patience) -> std::optional<FinishedFrame>
{
    const auto until = std::chrono::steady_clock::now() + patience;
    const bool hasFrame = m_taking >= 0 || ClaimPublished(until);

    if (!hasFrame)
        return std::nullopt;

    const Slot& slot = m_slots[static_cast<size_t>(m_taking)];
    const std::chrono::nanoseconds left = until - std::chrono::steady_clock::now();
    const auto waitNs = static_cast<GLuint64>(std::max<long long>(left.count(), 0));
    const GLenum waited = glClientWaitSync(slot.drawn, 0, waitNs);
    const bool finished = waited == GL_ALREADY_SIGNALED || waited == GL_CONDITION_SATISFIED;

    if (!finished)
        return std::nullopt;

    std::lock_guard lock(m_mutex);
    m_shown = std::exchange(m_taking, -1);
    return slot.frame;
}

auto FinishedFrames::ClaimPublished(std::chrono::steady_clock::time_point until) -> bool
{
    std::unique_lock lock(m_mutex);
    const bool published = m_newFrame.wait_until(lock, until, [this] { return m_published >= 0; });

    if (!published)
        return false;

    m_taking = std::exchange(m_published, -1);
    return true;
}

void FinishedFrames::FenceTaken()
{
    if (m_shown < 0)
        return;

    Slot& slot = m_slots[static_cast<size_t>(m_shown)];
    DeleteFence(slot.read);
    slot.read = gl::FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
}

void FinishedFrames::DeleteTextures()
{
    for (Slot& slot : m_slots)
    {
        DeleteFence(slot.drawn);
        DeleteFence(slot.read);

        if (slot.frame.texture != 0)
            gl::DeleteTextures(1, &slot.frame.texture);

        slot = {};
    }

    if (m_readFbo != 0)
    {
        gl::DeleteFramebuffers(1, &m_readFbo);
        gl::DeleteFramebuffers(1, &m_drawFbo);
    }

    m_readFbo = m_drawFbo = 0;
    m_published = m_taking = m_shown = -1;
}

} // namespace gv::engine
