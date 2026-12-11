#pragma once

// The refreshes of the display a window is on, from a Core Video display link, with a timeout on
// every wait. WindowSwap uses it in place of SDL's vsync, which waits with no timeout.

#include <memory>

struct SDL_Window;

namespace gv::app {

/// Counts the refreshes of one display and lets the main thread wait for the next one.
class DisplayRefresh
{
public:
    DisplayRefresh();
    ~DisplayRefresh();
    DisplayRefresh(const DisplayRefresh&) = delete;
    auto operator=(const DisplayRefresh&) -> DisplayRefresh& = delete;

    /// Follows the display `window` is on now (the main display while it's hidden).
    void FollowDisplayOf(SDL_Window* window);

    /// Stops the display link and starts a new one on the same display.
    void Restart();

    /// Waits for the display's next refresh. False if none came within `timeoutSeconds`.
    auto WaitForRefresh(double timeoutSeconds) -> bool;

    /// True if the display refreshed since the last call or wait. Never waits.
    auto TakeRefreshed() -> bool;

    struct Link; //!< The display link and its refresh count, shared with Core Video's thread.

private:
    std::unique_ptr<Link> m_link;
};

} // namespace gv::app
