#pragma once

// The refreshes of the display a window is on, from a Core Video display link, with a timeout on
// every wait. WindowSwap uses it in place of SDL's vsync, which waits with no timeout.

#include <cstdint>
#include <memory>
#include <optional>

struct SDL_Window;

namespace gv::app {

/// One refresh of the display, as its display link reported it. Times on the profiler's clock.
struct Refresh {
    std::uint64_t count{0};     //!< Refreshes since the link started.
    std::uint64_t arrivedNs{0}; //!< When the link told us.
    std::uint64_t showsAtNs{0}; //!< When a frame swapped now reaches the screen (its output time).
};

/// Counts the refreshes of one display and lets one thread wait for the next one.
class DisplayRefresh
{
public:
    DisplayRefresh();
    ~DisplayRefresh();
    DisplayRefresh(const DisplayRefresh&) = delete;
    auto operator=(const DisplayRefresh&) -> DisplayRefresh& = delete;

    /// Follows the display `window` is on now (the main display while it's hidden).
    void FollowDisplayOf(SDL_Window* window);

    /// Follows the display with this Core Graphics id.
    void FollowDisplay(std::uint32_t display);

    /// Stops the display link and starts a new one on the same display.
    void Restart();

    /// Waits for the display's next refresh, or returns at once with one that came since the
    /// last wait if it came less than `inTimeForSeconds` ago (ShowOnPassedRefresh). None if no
    /// refresh came within `timeoutSeconds`.
    auto WaitForRefresh(double timeoutSeconds, double inTimeForSeconds) -> std::optional<Refresh>;

    /// The newest refresh so far. Never waits.
    auto LatestRefresh() const -> Refresh;

    /// True if the display refreshed since the last call or wait. Never waits.
    auto TakeRefreshed() -> bool;

    struct Link; //!< The display link and its refresh count, shared with Core Video's thread.

private:
    std::unique_ptr<Link> m_link;
};

} // namespace gv::app
