// Opening and closing the output window without the editor ever waiting for its thread.

#include "app/LiveOutput.hpp"

#include "common/log.hpp"

#include <utility>

namespace gv::app {

namespace {

constexpr const char* kLogCategory = "output";

} // namespace

auto LiveOutput::Open(const Display& display) -> bool
{
    Close();
    auto window = OutputWindow::Open(display.id, m_hidden);

    if (!window)
    {
        GV_LOG_WARN(kLogCategory, "%s couldn't be covered", display.name.c_str());
        return false;
    }

    GV_LOG_INFO(kLogCategory, "open on %s, %dx%d", display.name.c_str(), window->WidthInPixels(),
                window->HeightInPixels());

    m_presenter = std::make_unique<OutputPresenter>(std::move(window), display.id, m_pace);
    m_display = display.id;
    return true;
}

void LiveOutput::Close()
{
    if (!m_presenter)
        return;

    m_presenter->Stop();
    m_stopping.push_back(std::move(m_presenter));
    m_display.reset();
    GV_LOG_INFO(kLogCategory, "closed");
}

void LiveOutput::Show(const engine::FinishedFrame& frame)
{
    std::erase_if(m_stopping, [](const auto& presenter) { return presenter->HasStopped(); });

    if (m_presenter)
        m_presenter->Show(frame);
}

void LiveOutput::Shutdown()
{
    Close();
    m_stopping.clear();
}

} // namespace gv::app
