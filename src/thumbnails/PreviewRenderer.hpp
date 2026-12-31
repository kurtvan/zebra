#pragma once

// Draws the canvas's node previews on a thread and GL context of its own (sharing textures with the
// editor), as the thumbnail service draws Library tiles, so neither the editor nor the live lanes
// ever wait for one. What to draw and when comes from the canvas (PreviewSchedule); this only
// draws, and measures what it cost.

#include "common/GpuTimer.hpp"
#include "thumbnails/FieldPreviewShaders.hpp"
#include "thumbnails/ObjectPreviewPainter.hpp"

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
#include <variant>
#include <vector>

namespace gv::thumbnails {

/// A node preview's picture, bottom-up: a field's or an object's size.
struct PreviewPicture {
    GLuint texture{0}; //!< 0 until it's first drawn.
    std::string error; //!< Why it can't be drawn, in the compiler's words; empty if it can.
    std::string words; //!< Why there's nothing to draw; empty if there is.
};

/// One preview to draw, of any kind.
using PreviewJob = std::variant<FieldPreviewJob, ObjectPreviewJob>;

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
    void Draw(std::vector<PreviewJob> jobs);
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
        int width{0};  //!< Of its pictures.
        int front{-1}; //!< -1 until first drawn.
    };
    struct Drawn {
        std::string key;
        std::string error;
        double gpuMs{-1.0}; //!< Its GPU time once its timer query's result is in; -1 if none.
    };

    void Run();
    /// Waits for jobs (or a deferred one's turn); false once it's time to stop.
    auto WaitForWork(std::vector<PreviewJob>& jobs, std::vector<std::string>& keep) -> bool;
    /// The jobs to draw now. One needing a new shader waits (in m_deferred) while another was
    /// compiled less than kCompileGap ago: a compile is slow and holds up every context sharing
    /// with it, the editor's included.
    auto TakeDrawable(std::vector<PreviewJob> jobs) -> std::vector<PreviewJob>;
    /// Whether the shaders `job` needs have been compiled.
    [[nodiscard]] auto IsCompiled(const PreviewJob& job) const -> bool;
    void Compile(const PreviewJob& job);
    /// Draws `jobs` into their slots' back pictures, waits for the GPU, then publishes them.
    void DrawBatch(const std::vector<PreviewJob>& jobs);
    /// Draws one job into its slot's back picture, timing it on the GPU as drawing `index`.
    auto DrawJob(const PreviewJob& job, size_t index) -> Drawn;
    /// Draws `job` over all of `fbo`. Returns why it can't be, or "".
    auto DrawInto(const PreviewJob& job, GLuint fbo) -> std::string;
    /// Waits (on this thread) until the GPU has drawn the batch, then reads each one's GPU time.
    void WaitForBatch(std::vector<Drawn>& drawn);
    void Publish(const std::vector<Drawn>& drawn);
    /// `key`'s slot, its pictures of this size. One of another size (its node now shows another
    /// kind of preview) is let go.
    auto SlotFor(const std::string& key, int width, int height) -> Slot&;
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
    std::map<std::string, PreviewJob> m_pending;
    std::vector<std::string> m_keep;
    bool m_keepChanged{false};
    std::map<std::string, PreviewPicture> m_published;
    std::vector<std::pair<std::string, double>> m_costs;

    // Worker thread only.
    std::unique_ptr<FieldPreviewShaders> m_fieldShaders; //!< Made and destroyed on the thread,
    std::unique_ptr<ObjectPreviewPainter> m_objects;     //!< and so is this.
    profiler::GpuTimer m_gpu{"GPU: node previews"};      //!< Times each drawing.
    std::uint64_t m_batch{0};      //!< Counts batches, so a late timer result isn't misread.
    std::vector<double> m_batchMs; //!< The batch being waited for: each drawing's GPU ms.
    std::map<std::string, Slot> m_slots;
    std::map<std::string, PreviewJob> m_deferred; //!< Waiting for their shader's compile.
    std::chrono::steady_clock::time_point m_lastCompile{};
    std::vector<std::pair<std::chrono::steady_clock::time_point, Slot>> m_retired;
};

} // namespace gv::thumbnails
