#pragma once

// Draws the canvas's node previews on a thread and GL context of its own (sharing textures with the
// editor), as the thumbnail service draws Library tiles, so neither the editor nor the live lanes
// ever wait for one. What to draw and when comes from the canvas (PreviewSchedule); this only
// draws, and measures what it cost.

#include "common/GpuTimer.hpp"
#include "thumbnails/FieldPreviewShaders.hpp"

#include <SDL.h>

#include <OpenGL/gl3.h>

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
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

    /// `key`'s newest finished picture. A picture is published only once the GPU has drawn it, so
    /// the editor never waits for a preview.
    auto Get(const std::string& key) const -> PreviewPicture;
    /// How long each preview drawn since the last call took, in ms of GPU time (timer queries,
    /// read on the renderer's thread once the GPU has drawn it).
    auto TakeCosts() -> std::vector<std::pair<std::string, double>>;

private:
    /// A preview's two pictures: the editor shows the front one while the other is drawn.
    struct Slot {
        std::array<GLuint, 2> textures{};
        std::array<GLuint, 2> fbos{};
        int front{-1}; //!< -1 until first drawn.
    };
    struct Drawn {
        std::string key;
        std::string error;
        double gpuMs{-1.0}; //!< Its GPU time once its timer query's result is in; -1 if none.
    };

    void Run();
    /// Waits for jobs (or a deferred one's turn); false once it's time to stop.
    auto WaitForWork(std::vector<FieldPreviewJob>& jobs, std::vector<std::string>& keep) -> bool;
    /// The jobs to draw now. One needing a new shader waits (in m_deferred) while another was
    /// compiled less than kCompileGap ago: a compile is slow and holds up every context sharing
    /// with it, the editor's included.
    auto TakeDrawable(std::vector<FieldPreviewJob> jobs) -> std::vector<FieldPreviewJob>;
    /// Draws `jobs` into their slots' back pictures, waits for the GPU, then publishes them.
    void DrawBatch(const std::vector<FieldPreviewJob>& jobs);
    /// Draws one job into its slot's back picture, timing it on the GPU as drawing `index`.
    auto DrawJob(const FieldPreviewJob& job, size_t index) -> Drawn;
    /// Waits (on this thread) until the GPU has drawn the batch, then reads each one's GPU time.
    void WaitForBatch(std::vector<Drawn>& drawn);
    void Publish(const std::vector<Drawn>& drawn);
    auto SlotFor(const std::string& key) -> Slot&;
    void FreeUnkept(const std::vector<std::string>& keep);
    void FreeRetiredTextures();
    static void DeleteSlot(const Slot& slot);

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

    // Worker thread only.
    std::unique_ptr<FieldPreviewShaders> m_fieldShaders; //!< Made and destroyed on the thread.
    profiler::GpuTimer m_gpu{"GPU: node previews"};      //!< Times each drawing.
    std::uint64_t m_batch{0};      //!< Counts batches, so a late timer result isn't misread.
    std::vector<double> m_batchMs; //!< The batch being waited for: each drawing's GPU ms.
    std::map<std::string, Slot> m_slots;
    std::map<std::string, FieldPreviewJob> m_deferred; //!< Waiting for their shader's compile.
    std::chrono::steady_clock::time_point m_lastCompile{};
    std::vector<std::pair<std::chrono::steady_clock::time_point, Slot>> m_retired;
};

} // namespace gv::thumbnails
