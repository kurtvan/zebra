#pragma once

// Export Scene for Web's fallback clip: renders one scene to fallback.mp4 (model/WebFallback.hpp)
// through the same offline render as File > Render Video… (VideoRenderJob), hearing a steady
// 120 BPM beat as the web player does before any sound. It renders on a thread and GL context of
// its own, so the visuals and the editor keep going meanwhile.

#include "app/VideoRenderJob.hpp"
#include "model/WebFallback.hpp"

#include <SDL.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

namespace gv::app {

class WebFallbackRender
{
public:
    /// Starts rendering scene `sceneId` of `show` to `file` as `clip` says, with the editor's GL
    /// context current (the render's context shares with it). Loads the scene first, so it holds
    /// the frame for that long. Null with `error` set if it can't start.
    static auto Start(const std::filesystem::path& file,
                      const model::FallbackClipSettings& clip,
                      const model::Performance& show,
                      const std::string& sceneId,
                      std::string& error) -> std::unique_ptr<WebFallbackRender>;

    ~WebFallbackRender();

    WebFallbackRender(const WebFallbackRender&) = delete;
    auto operator=(const WebFallbackRender&) -> WebFallbackRender& = delete;

    /// True once every frame is written, or the render failed.
    auto IsDone() const -> bool
    {
        return m_done;
    }

    /// Once done: why the clip wasn't saved, or empty if it was. Call on the main thread, which
    /// owns the render's windows.
    auto Finish() -> std::string;

private:
    WebFallbackRender() = default;

    /// The render's own hidden window and GL context, sharing with the current one.
    auto CreateContext(std::string& error) -> bool;
    /// The thread's work: every frame, then the file closed.
    void RenderAllFrames();
    /// Destroys the render (its windows, so on the main thread) in its own context.
    void DestroyRender();

    SDL_Window* m_window{nullptr};
    SDL_GLContext m_context{nullptr};
    std::unique_ptr<VideoRenderJob> m_job;
    std::thread m_thread;
    std::atomic<bool> m_done{false};
    std::atomic<bool> m_cancel{false}; //!< Set by the main thread to stop the render early.
};

} // namespace gv::app
