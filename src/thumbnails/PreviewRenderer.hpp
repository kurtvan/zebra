#pragma once

// Draws the canvas's node previews on a thread and GL context of its own (sharing textures with the
// editor), as the thumbnail service draws Library tiles, so neither the editor nor the live lanes
// ever wait for one. What to draw and when comes from the canvas (PreviewSchedule); this only
// draws, and measures what it cost.

#include "thumbnails/FieldPreviewShaders.hpp"

#include <SDL.h>

#include <OpenGL/gl3.h>

#include <chrono>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace gv::thumbnails {

/// A node preview's picture, kPreviewWidth x kPreviewHeight, bottom-up.
struct PreviewPicture {
    GLuint texture{0}; //!< 0 until it's first drawn.
    std::string error; //!< Why it can't be drawn, in the compiler's words; empty if it can.
};

/// The node previews' renderer.
class PreviewRenderer
{
public:
    PreviewRenderer() = default;
    ~PreviewRenderer();
    PreviewRenderer(const PreviewRenderer&) = delete;
    auto operator=(const PreviewRenderer&) -> PreviewRenderer& = delete;

    /// Starts the thread with a context sharing with the current GL context. Call on the main
    /// thread.
    auto Start() -> bool;
    void Stop();

    /// Draws these soon. A newer job for a key replaces one that's still waiting.
    void Draw(std::vector<FieldPreviewJob> jobs);
    /// Keeps these previews' pictures; the others are freed (once the editor can't still be drawing
    /// them).
    void Keep(std::vector<std::string> keys);

    auto Get(const std::string& key) const -> PreviewPicture;
    /// Fence after the newest drawings; the editor waits on it (GPU-side) before drawing previews.
    auto LatestFence() const -> GLsync;
    /// How long each preview drawn since the last call took, in ms (GPU time, measured by waiting
    /// for it).
    auto TakeCosts() -> std::vector<std::pair<std::string, double>>;

private:
    struct Slot {
        GLuint texture{0};
        GLuint fbo{0};
    };

    void Run();
    /// Waits for jobs; false once it's time to stop.
    auto WaitForWork(std::vector<FieldPreviewJob>& jobs, std::vector<std::string>& keep) -> bool;
    void DrawJob(const FieldPreviewJob& job);
    auto SlotFor(const std::string& key) -> Slot&;
    void FreeUnkept(const std::vector<std::string>& keep);
    void FreeRetiredTextures();
    void PublishFence();

    SDL_Window* m_window{nullptr};
    SDL_GLContext m_context{nullptr};
    std::thread m_thread;

    // Shared with the main thread.
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_quit{false};
    std::map<std::string, FieldPreviewJob> m_pending;
    std::vector<std::string> m_keep;
    bool m_keepChanged{false};
    std::map<std::string, PreviewPicture> m_published;
    std::vector<std::pair<std::string, double>> m_costs;
    GLsync m_latestFence{nullptr};

    // Worker thread only.
    std::unique_ptr<FieldPreviewShaders> m_fieldShaders; //!< Made and destroyed on the thread.
    std::map<std::string, Slot> m_slots;
    std::vector<std::pair<std::chrono::steady_clock::time_point, Slot>> m_retired;
    std::vector<GLsync> m_oldFences;
};

} // namespace gv::thumbnails
