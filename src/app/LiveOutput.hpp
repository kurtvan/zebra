#pragma once

// The output window, open or closed: it covers one display and shows the audience each frame the
// engine finishes, on a thread of its own (OutputPresenter.hpp).

#include "app/OutputControl.hpp"
#include "app/OutputPresenter.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace gv::app {

/// Main thread only, with the editor's GL context current.
class LiveOutput final : public OutputSurface
{
public:
    /// `hidden` (smoke runs) never puts the window on screen.
    LiveOutput(OutputPace pace, bool hidden)
        : m_pace(pace)
        , m_hidden(hidden)
    {
    }

    auto Open(const Display& display) -> bool override;

    /// Takes the window off the screen. Never waits for its thread, which may be waiting for a
    /// display that's gone.
    void Close() override;

    auto LostDisplay() const -> bool override
    {
        return m_presenter && m_presenter->LostDisplay();
    }

    auto IsOpen() const -> bool
    {
        return m_presenter != nullptr;
    }

    /// The display it covers; none while it's closed.
    auto CoveredDisplay() const -> std::optional<std::uint32_t>
    {
        return m_display;
    }

    /// Hands over the frame the engine just finished, if the window is open.
    void Show(const engine::FinishedFrame& frame);

    /// Closes the window and waits for its threads, before the GL context goes.
    void Shutdown();

private:
    OutputPace m_pace;
    bool m_hidden;
    std::unique_ptr<OutputPresenter> m_presenter;
    std::optional<std::uint32_t> m_display;
    std::vector<std::unique_ptr<OutputPresenter>> m_stopping; //!< Closed; their threads ending.
};

} // namespace gv::app
